/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#pragma once

#include "oru_packet_processor.h"
#include "common/platform_types.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ORU_CODEBOOK_MAX_BEAMS 64
#define ORU_CODEBOOK_MAX_NB_TX 64 // TXRUs: up to a 64T64R mMIMO RU
#define ORU_CODEBOOK_MAX_STREAMS 16 // fronthaul streams: 16 DL layers for cuBB mMIMO

typedef struct {
  int nb_fh_streams;
  int nb_beams;
  c16_t w[ORU_CODEBOOK_MAX_BEAMS][ORU_CODEBOOK_MAX_NB_TX][ORU_CODEBOOK_MAX_STREAMS];
} oru_codebook_t;

// One DL symbol's streams, resolved once: the stream checks, the beam lookup and the per-symbol phase rotation are
// done by dl_resolve(), so dl_apply() is a pure per-antenna-range function that several threads can run on disjoint
// antenna ranges of the same symbol with the same weights.
typedef struct {
  const c16_t *src; // num_prb * NR_NB_SC_PER_RB samples
  int re_off;
  int n_re;
  int ant_id; // passthrough: the physical antenna
} dl_resolved_stream_t;

typedef struct {
  bool passthrough;
  c16_t rotation; // passthrough only: the codebook folds it into w
  int num_streams;
  dl_resolved_stream_t s[MAX_DL_FRAGMENTS_PER_SYMBOL];
  c16_t w[MAX_DL_FRAGMENTS_PER_SYMBOL][ORU_CODEBOOK_MAX_NB_TX]; // codebook only: weight of each TX antenna, rotation folded
} dl_resolved_t;

// Turns read_dl_iq_streams()'s raw PRB runs into the streams that dl_apply() writes. Digital beamforming only: no
// beam_id/GPIO output, since a beam here is a weight, not an antenna state.
//
// Passthrough (cb->nb_fh_streams <= 0): ant_id is the physical antenna; streams are placed directly, one stream per PRB
// range (no accumulation needed there). Codebook (cb->nb_fh_streams > 0): ant_id is a logical fronthaul stream index,
// weighted per PRB run by cb->w[beam][txru][ant_id] and summed onto each physical antenna. Streams with an invalid
// ant_id are dropped and an unknown beam falls back to beam 0, each logged here once per symbol.
//
// rotation (per-symbol phase compensation, Q1.15) is folded into the weight/each sample: callers must not rotate
// txDataF again afterward.
void dl_resolve(dl_resolved_t *r,
                int nb_tx,
                const dl_iq_stream_t *streams,
                int num_streams,
                const oru_codebook_t *cb,
                c16_t rotation);

// Antennas [*a0, *a1) of chunk of num_chunks: contiguous ranges that cover [0, nb_tx), sizes differ by at most one
// (empty if num_chunks > nb_tx)
static inline void dl_chunk_antennas(int nb_tx, int chunk, int num_chunks, int *a0, int *a1)
{
  *a0 = chunk * nb_tx / num_chunks;
  *a1 = (chunk + 1) * nb_tx / num_chunks;
}

// Writes physical antennas [a0, a1) of the symbol resolved in r: zeroes txDataF[a0..a1) (n_sc samples each) and
// writes nothing else.
void dl_apply(c16_t **txDataF, int a0, int a1, int n_sc, const dl_resolved_t *r);

// UL Rx beamforming: combine per-antenna FFT output into one beam stream over bins [k0, k0 + nk),
// out[k] = sum_a w[beam][a][stream] * fft_data[a][k]. The codebook holds transmit weights: DL beam w
// reaches a UE with channel h when w is proportional to conj(h), and the UL channel is the same h, so
// the matched receive combiner for the same beam is w itself. Bins outside the range are left untouched.
void combine_ul_beam_fd(const c16_t *const rxdataF[],
                        int nb_rx,
                        int k0,
                        int nk,
                        const oru_codebook_t *cb,
                        int beam_id,
                        int stream_id,
                        c16_t *out);

// combine_ul_beam_fd() over just the PRBs [start_prb, start_prb + num_prb) of an nbins-wide band, with out and
// fft_data in the fftshifted layout of the band (contiguous RE c at index c). The range is clamped to the band;
// other entries are left untouched.
void combine_ul_beam_prbs(const c16_t *const fft_data[],
                          int nb_rx,
                          int nbins,
                          int start_prb,
                          int num_prb,
                          const oru_codebook_t *cb,
                          int beam_id,
                          int stream_id,
                          c16_t *out);

#ifdef __cplusplus
}
#endif
