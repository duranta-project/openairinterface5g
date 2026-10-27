/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "oru_beamforming.h"
#include "openair1/PHY/TOOLS/tools_defs.h"
#include "common/utils/nr/nr_common.h"
#include "log.h"
#include <stdbool.h>
#include <string.h>

static void combine_passthrough(c16_t **txDataF,
                                int nb_tx,
                                int n_sc,
                                const dl_iq_stream_t *streams,
                                int num_streams,
                                c16_t rotation)
{
  for (int aatx = 0; aatx < nb_tx; aatx++) {
    memset(txDataF[aatx], 0, n_sc * sizeof(c16_t));
  }

  // Direct overwrite, assume no overalpping streams on the same tx antenna.
  for (int i = 0; i < num_streams; i++) {
    const dl_iq_stream_t *stream = &streams[i];
    if (stream->ant_id >= (unsigned)nb_tx) {
      continue;
    }
    c16_t *dst = &txDataF[stream->ant_id][stream->start_prb * NR_NB_SC_PER_RB];
    const c16_t *src = (const c16_t *)stream->iq;
    rotate_cpx_vector(src, rotation, dst, stream->num_prb * NR_NB_SC_PER_RB, 15);
  }
}

// Weights of the run of PRBs from prb to the next bundle boundary of set, at most to end: the bundle's dynamic weights
// (bfw), else the codebook row of the bundle's beamId or, outside the bundles, of beam_id. Returns the run end. Sets *n
// to the count of weights in w, at most nb_ant, or to 0 when the bundle's weights were overwritten (the run gets nothing).
// Logs an out-of-range beamId while *warned is false, and sets it.
static int weight_run(const oru_codebook_t *cb,
                      int stream,
                      int nb_ant,
                      int beam_id,
                      const oru_bfw_source_t *bfw,
                      const oru_bfw_set_t *set,
                      int prb,
                      int end,
                      c16_t *w,
                      int *n,
                      bool *warned)
{
  int run_end = end;
  if (bfw != NULL && set != NULL && set->num_bundles > 0) {
    if (prb < set->first_prb) {
      run_end = set->first_prb;
    } else {
      const int b = oru_bfw_bundle(set, prb);
      if (b < set->num_bundles) {
        run_end = set->first_prb + (b + 1) * set->bundle_prbs;
        uint16_t bundle_beam;
        const int num_w = bfw->get(bfw->ctx, set, b, &bundle_beam, w);
        if (num_w != 0) {
          *n = num_w < 0 ? 0 : min(num_w, nb_ant);
          return min(run_end, end);
        }
        beam_id = bundle_beam;
      }
    }
  }
  if (beam_id >= cb->nb_beams) {
    if (!*warned)
      LOG_W(PHY, "beam_id %d out of range (nb_beams=%d), falling back to beam 0\n", beam_id, cb->nb_beams);
    *warned = true;
    beam_id = 0;
  }
  for (int a = 0; a < nb_ant; a++)
    w[a] = cb->w[beam_id][a][stream];
  *n = nb_ant;
  return min(run_end, end);
}

static void combine_codebook(c16_t **txDataF,
                             int nb_tx,
                             int n_sc,
                             const dl_iq_stream_t *streams,
                             int num_streams,
                             const oru_codebook_t *cb,
                             const oru_bfw_source_t *bfw,
                             c16_t rotation)
{
  for (int aatx = 0; aatx < nb_tx; aatx++) {
    memset(txDataF[aatx], 0, n_sc * sizeof(c16_t));
  }

  for (int i = 0; i < num_streams; i++) {
    const dl_iq_stream_t *stream = &streams[i];
    if (stream->ant_id >= cb->nb_fh_streams) {
      LOG_W(PHY, "DL stream ant_id %d exceeds nb_fh_streams %d, dropping\n", stream->ant_id, cb->nb_fh_streams);
      continue;
    }
    const int end = stream->start_prb + stream->num_prb;
    bool warned = false; // once per stream, not per bundle
    for (int prb = stream->start_prb; prb < end;) {
      c16_t w[ORU_MAX_BF_WEIGHTS];
      int n;
      const int run_end = weight_run(cb, stream->ant_id, nb_tx, stream->beam_id, bfw, &stream->bfw, prb, end, w, &n, &warned);
      const c16_t *src = (const c16_t *)stream->iq + (prb - stream->start_prb) * NR_NB_SC_PER_RB;
      const int n_re = (run_end - prb) * NR_NB_SC_PER_RB;
      const int re_off = prb * NR_NB_SC_PER_RB;
      for (int txru = 0; txru < n; txru++) {
        // Fold rotation into the weight once, instead of a separate rotate pass afterward. Fused
        // multiply+saturating-accumulate straight into txDataF - no scratch buffer, one pass. The fold
        // saturates too: weights are arbitrary int16 from config or the DU, so w * rotation can exceed Q1.15.
        c16_t w_rot = c16mulShiftSat(w[txru], rotation, 15);
        rotate_add_cpx_vector(src, w_rot, &txDataF[txru][re_off], n_re, 15);
      }
      prb = run_end;
    }
  }
}

void combine_dl_streams(c16_t **txDataF,
                        int nb_tx,
                        int n_sc,
                        const dl_iq_stream_t *streams,
                        int num_streams,
                        const oru_codebook_t *cb,
                        const oru_bfw_source_t *bfw,
                        c16_t rotation)
{
  if (cb->nb_fh_streams <= 0) {
    combine_passthrough(txDataF, nb_tx, n_sc, streams, num_streams, rotation);
  } else {
    combine_codebook(txDataF, nb_tx, n_sc, streams, num_streams, cb, bfw, rotation);
  }
}

// UL combine of PRBs [prb0, prb1) of stream_id into out: PRB p is at bin p * 12 - bin0, and only bins [k_lo, k_hi) are
// written. Each run of PRBs uses its weight_run() weights: out[k] = sum_a w[a] * fft_data[a][k]. A dropped stream or a
// run without weights gets zeros.
static void combine_ul_runs(const c16_t *const fft_data[],
                            int nb_rx,
                            int k_lo,
                            int k_hi,
                            int bin0,
                            int prb0,
                            int prb1,
                            const oru_codebook_t *cb,
                            int beam_id,
                            int stream_id,
                            const oru_bfw_source_t *bfw,
                            const oru_bfw_set_t *set,
                            c16_t *out)
{
  const bool drop = stream_id >= cb->nb_fh_streams;
  if (drop)
    LOG_W(PHY, "UL stream %d exceeds nb_fh_streams %d, dropping\n", stream_id, cb->nb_fh_streams);
  const int nb_ant = min(nb_rx, ORU_CODEBOOK_MAX_NB_TX); // nr-oru asserts nb_rx <= ORU_CODEBOOK_MAX_NB_TX
  bool warned = false; // once per call, not per bundle
  for (int prb = prb0; prb < prb1;) {
    c16_t w[ORU_MAX_BF_WEIGHTS];
    int n = 0;
    const int run_end = drop ? prb1 : weight_run(cb, stream_id, nb_ant, beam_id, bfw, set, prb, prb1, w, &n, &warned);
    const int k0 = max(prb * NR_NB_SC_PER_RB - bin0, k_lo);
    const int k1 = min(run_end * NR_NB_SC_PER_RB - bin0, k_hi);
    if (k1 > k0) {
      memset(&out[k0], 0, (k1 - k0) * sizeof(c16_t));
      // Same per-bin saturating multiply-accumulate as the DL codebook path, with the same weight:
      // see the header for why UL uses w, not conj(w).
      for (int a = 0; a < n; a++)
        rotate_add_cpx_vector(&fft_data[a][k0], w[a], &out[k0], k1 - k0, 15);
    }
    prb = run_end;
  }
}

void combine_ul_beam_fd(const c16_t *const fft_data[],
                        int nb_rx,
                        int k0,
                        int nk,
                        const oru_codebook_t *cb,
                        int beam_id,
                        int stream_id,
                        c16_t *out)
{
  // No dynamic weights: one run over the PRBs that cover the bins
  const int prb1 = (k0 + nk + NR_NB_SC_PER_RB - 1) / NR_NB_SC_PER_RB;
  combine_ul_runs(fft_data, nb_rx, k0, k0 + nk, 0, 0, prb1, cb, beam_id, stream_id, NULL, NULL, out);
}

void combine_ul_beam_prbs(const c16_t *const fft_data[],
                          int nb_rx,
                          int nbins,
                          int start_prb,
                          int num_prb,
                          const oru_codebook_t *cb,
                          int beam_id,
                          int stream_id,
                          const oru_bfw_source_t *bfw,
                          const oru_bfw_set_t *set,
                          c16_t *out)
{
  const int end = min(start_prb + num_prb, nbins / NR_NB_SC_PER_RB);
  combine_ul_runs(fft_data, nb_rx, 0, nbins, 0, start_prb, end, cb, beam_id, stream_id, bfw, set, out);
}

void combine_ul_prach_beam(const c16_t *const rxdataF[],
                           int nb_rx,
                           int nk,
                           int re_offset,
                           int start_prb,
                           const oru_codebook_t *cb,
                           int beam_id,
                           int stream_id,
                           const oru_bfw_source_t *bfw,
                           const oru_bfw_set_t *set,
                           c16_t *out)
{
  const int end = start_prb + (re_offset + nk + NR_NB_SC_PER_RB - 1) / NR_NB_SC_PER_RB;
  const int bin0 = start_prb * NR_NB_SC_PER_RB + re_offset;
  combine_ul_runs(rxdataF, nb_rx, 0, nk, bin0, start_prb, end, cb, beam_id, stream_id, bfw, set, out);
}
