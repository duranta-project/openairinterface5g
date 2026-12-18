/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "oru_beamforming.h"
#include "openair1/PHY/TOOLS/tools_defs.h"
#include "common/utils/nr/nr_common.h"
#include "log.h"
#include <string.h>

static void
combine_passthrough(c16_t **txDataF, int a0, int a1, int n_sc, const dl_iq_stream_t *streams, int num_streams, c16_t rotation)
{
  for (int aatx = a0; aatx < a1; aatx++) {
    memset(txDataF[aatx], 0, n_sc * sizeof(c16_t));
  }

  // Direct overwrite, assume no overalpping streams on the same tx antenna.
  for (int i = 0; i < num_streams; i++) {
    const dl_iq_stream_t *stream = &streams[i];
    if (stream->ant_id < (unsigned)a0 || stream->ant_id >= (unsigned)a1) {
      continue;
    }
    c16_t *dst = &txDataF[stream->ant_id][stream->start_prb * NR_NB_SC_PER_RB];
    const c16_t *src = (const c16_t *)stream->iq;
    rotate_cpx_vector(src, rotation, dst, stream->num_prb * NR_NB_SC_PER_RB, 15);
  }
}

static void combine_codebook(c16_t **txDataF,
                             int a0,
                             int a1,
                             int n_sc,
                             const dl_iq_stream_t *streams,
                             int num_streams,
                             const oru_codebook_t *cb,
                             c16_t rotation)
{
  for (int aatx = a0; aatx < a1; aatx++) {
    memset(txDataF[aatx], 0, n_sc * sizeof(c16_t));
  }

  for (int i = 0; i < num_streams; i++) {
    const dl_iq_stream_t *stream = &streams[i];
    if (stream->ant_id >= cb->nb_fh_streams) {
      LOG_W(PHY, "DL stream ant_id %d exceeds nb_fh_streams %d, dropping\n", stream->ant_id, cb->nb_fh_streams);
      continue;
    }
    int bidx = stream->beam_id;
    if (bidx >= cb->nb_beams) {
      LOG_W(PHY, "beam_id %u out of range (nb_beams=%d), falling back to beam 0\n", stream->beam_id, cb->nb_beams);
      bidx = 0;
    }
    const c16_t *src = (const c16_t *)stream->iq;
    const int n_re = stream->num_prb * NR_NB_SC_PER_RB;
    const int re_off = stream->start_prb * NR_NB_SC_PER_RB;
    for (int txru = a0; txru < a1; txru++) {
      // Fold rotation into the weight once, instead of a separate rotate pass afterward. Fused
      // multiply+saturating-accumulate straight into txDataF - no scratch buffer, one pass. The fold
      // saturates too: weights are arbitrary int16 from config, so w * rotation can exceed Q1.15.
      c16_t w_rot = c16mulShiftSat(cb->w[bidx][txru][stream->ant_id], rotation, 15);
      rotate_add_cpx_vector(src, w_rot, &txDataF[txru][re_off], n_re, 15);
    }
  }
}

void combine_dl_streams_ants(c16_t **txDataF,
                             int a0,
                             int a1,
                             int n_sc,
                             const dl_iq_stream_t *streams,
                             int num_streams,
                             const oru_codebook_t *cb,
                             c16_t rotation)
{
  if (cb->nb_fh_streams <= 0) {
    combine_passthrough(txDataF, a0, a1, n_sc, streams, num_streams, rotation);
  } else {
    combine_codebook(txDataF, a0, a1, n_sc, streams, num_streams, cb, rotation);
  }
}

void combine_dl_streams(c16_t **txDataF,
                        int nb_tx,
                        int n_sc,
                        const dl_iq_stream_t *streams,
                        int num_streams,
                        const oru_codebook_t *cb,
                        c16_t rotation)
{
  combine_dl_streams_ants(txDataF, 0, nb_tx, n_sc, streams, num_streams, cb, rotation);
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
  if (stream_id >= cb->nb_fh_streams) {
    LOG_W(PHY, "UL stream %d exceeds nb_fh_streams %d, dropping\n", stream_id, cb->nb_fh_streams);
    memset(&out[k0], 0, nk * sizeof(c16_t));
    return;
  }
  int bidx = beam_id;
  if (bidx >= cb->nb_beams) {
    LOG_W(PHY, "beam_id %u out of range (nb_beams=%d), falling back to beam 0\n", beam_id, cb->nb_beams);
    bidx = 0;
  }
  memset(&out[k0], 0, nk * sizeof(c16_t));
  if (nb_rx > ORU_CODEBOOK_MAX_NB_TX) {
    LOG_W(PHY, "nb_rx %d exceeds codebook antenna dimension %d, combining first %d antennas\n",
          nb_rx, ORU_CODEBOOK_MAX_NB_TX, ORU_CODEBOOK_MAX_NB_TX);
  }
  const int nb_ant = nb_rx < ORU_CODEBOOK_MAX_NB_TX ? nb_rx : ORU_CODEBOOK_MAX_NB_TX;
  for (int a = 0; a < nb_ant; a++) {
    // Same per-bin saturating multiply-accumulate as the DL codebook path, with the same weight:
    // see the header for why UL uses w, not conj(w).
    rotate_add_cpx_vector(&fft_data[a][k0], cb->w[bidx][a][stream_id], &out[k0], nk, 15);
  }
}

void combine_ul_beam_prbs(const c16_t *const fft_data[],
                          int nb_rx,
                          int nbins,
                          int start_prb,
                          int num_prb,
                          const oru_codebook_t *cb,
                          int beam_id,
                          int stream_id,
                          c16_t *out)
{
  const int c0 = min(start_prb * NR_NB_SC_PER_RB, nbins);
  const int c1 = min((start_prb + num_prb) * NR_NB_SC_PER_RB, nbins);
  if (c1 > c0)
    combine_ul_beam_fd(fft_data, nb_rx, c0, c1 - c0, cb, beam_id, stream_id, out);
}
