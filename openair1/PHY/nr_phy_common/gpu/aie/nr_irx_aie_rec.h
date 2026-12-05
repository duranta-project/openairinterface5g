/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 *
 * Chunk record of the AIE inner-RX module, shared by the tile kernel (nr_irx_aie_kernel.cc), the IRON design
 * (nr_irx_aie.py: the same sizes) and the host (nr_irx_aie.cpp). In int32 words: RX [nb_rx][T] (c16) and the control row
 * of T words: header, RE map (uint16, T / 2 words), scrambling words. The host writes the control row in the RX staging,
 * after the antennas' rows, so the RX stream carries it. The channel window [nb_layers][nb_rx][W] comes on the core's
 * other input channel. The kernel writes the chunk's LLRs [n][Qm nb_layers] (single-layer 64QAM: [n][8], the last pair of
 * each RE a filler the host's output DMA overwrites) into an output element of T * 8 int16.
 */

#ifndef NR_IRX_AIE_REC_H
#define NR_IRX_AIE_REC_H

#include <stdint.h>

#define NR_IRX_AIE_T(nrx) ((nrx) <= 4 ? 256 : 128) // REs per chunk
#define NR_IRX_AIE_W(nrx) (NR_IRX_AIE_T(nrx) + 32) // channel window of a chunk
#define NR_IRX_AIE_HDR 16
#define NR_IRX_AIE_OFF_HDR(nrx) ((nrx) * NR_IRX_AIE_T(nrx)) // the control row
#define NR_IRX_AIE_OFF_MAP NR_IRX_AIE_HDR // from the header
#define NR_IRX_AIE_HDR_EXTRA 13 // word of nr_irx_aie_hdr_t.extra
#define NR_IRX_AIE_REC(nrx) (((nrx) + 1) * NR_IRX_AIE_T(nrx))
#define NR_IRX_AIE_CH(nrx, nl) ((nl) * (nrx) * NR_IRX_AIE_W(nrx)) // channel window [nl][nrx][W] (c16)
#define NR_IRX_AIE_OUT(nrx) (NR_IRX_AIE_T(nrx) * 8) // int16 per chunk

enum {
  NR_IRX_AIE_CONTIG = 1,
  NR_IRX_AIE_SCR = 2,
  NR_IRX_AIE_STEP2 = 4,
  NR_IRX_AIE_2L = 8, // a 2-layer chunk (the combined design runs both receivers)
};

typedef struct {
  int32_t n; // REs of the chunk (up to T, or T / 2 on symbols whose channel spans two windows); 0: a filler chunk
  int32_t i0; // symbol RE of its first RE
  uint32_t length; // REs of the symbol (the scalar tail of nr_compute_llr)
  int32_t flags; // NR_IRX_AIE_CONTIG: the window holds the channel of RE i at i (no map); NR_IRX_AIE_STEP2: at 2 i (DMRS
                 // symbol of type 1); NR_IRX_AIE_SCR: descramble
  int32_t ch_base; // otherwise: allocation RE of the window's first channel estimate (RE i's at map[i] - ch_base)
  int32_t scr_shift; // bit of the chunk's first LLR in its first scrambling word
  int32_t qm, sh, nb_rx;
  int16_t cpe_r, cpe_i;
  int32_t scr_off; // words from the header to the scrambling words (after the map of the chunk's REs)
  int32_t sym, out; // host only: the chunk's batch symbol and output element
  int32_t extra; // the first chunk of a unit: the chunks after it that share its channel window (nr_irx_aie.py)
  int32_t pad[2];
} nr_irx_aie_hdr_t;

#ifdef NRX // tile kernel
#define NRX_T NR_IRX_AIE_T(NRX)
#define NRX_W NR_IRX_AIE_W(NRX)
#endif

#endif
