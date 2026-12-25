/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "oru_beamforming.h"
#include "openair1/PHY/TOOLS/tools_defs.h"
#include "common/utils/nr/nr_common.h"
#include "log.h"
#include <string.h>

void dl_resolve(dl_resolved_t *r,
                int nb_tx,
                const dl_iq_stream_t *streams,
                int num_streams,
                const oru_codebook_t *cb,
                c16_t rotation)
{
  r->passthrough = cb->nb_fh_streams <= 0;
  r->rotation = rotation;
  r->num_streams = 0;
  for (int i = 0; i < num_streams; i++) {
    const dl_iq_stream_t *stream = &streams[i];
    dl_resolved_stream_t *o = &r->s[r->num_streams];
    if (!r->passthrough) {
      if (stream->ant_id >= cb->nb_fh_streams) {
        LOG_W(PHY, "DL stream ant_id %d exceeds nb_fh_streams %d, dropping\n", stream->ant_id, cb->nb_fh_streams);
        continue;
      }
      int bidx = stream->beam_id;
      if (bidx >= cb->nb_beams) {
        LOG_W(PHY, "beam_id %u out of range (nb_beams=%d), falling back to beam 0\n", stream->beam_id, cb->nb_beams);
        bidx = 0;
      }
      // Fold rotation into the weight once, instead of a separate rotate pass afterward. The fold saturates:
      // weights are arbitrary int16 from config, so w * rotation can exceed Q1.15.
      for (int txru = 0; txru < nb_tx; txru++)
        r->w[r->num_streams][txru] = c16mulShiftSat(cb->w[bidx][txru][stream->ant_id], rotation, 15);
    }
    o->src = (const c16_t *)stream->iq;
    o->re_off = stream->start_prb * NR_NB_SC_PER_RB;
    o->n_re = stream->num_prb * NR_NB_SC_PER_RB;
    o->ant_id = stream->ant_id;
    r->num_streams++;
  }
}

void dl_apply(c16_t **txDataF, int a0, int a1, int n_sc, const dl_resolved_t *r)
{
  for (int aatx = a0; aatx < a1; aatx++) {
    memset(txDataF[aatx], 0, n_sc * sizeof(c16_t));
  }

  for (int i = 0; i < r->num_streams; i++) {
    const dl_resolved_stream_t *s = &r->s[i];
    if (r->passthrough) {
      // Direct overwrite, assume no overlapping streams on the same tx antenna.
      if (s->ant_id < a0 || s->ant_id >= a1)
        continue;
      rotate_cpx_vector(s->src, r->rotation, &txDataF[s->ant_id][s->re_off], s->n_re, 15);
    } else {
      // Fused multiply + saturating accumulate straight into txDataF: no scratch buffer, one pass.
      for (int txru = a0; txru < a1; txru++)
        rotate_add_cpx_vector(s->src, r->w[i][txru], &txDataF[txru][s->re_off], s->n_re, 15);
    }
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
