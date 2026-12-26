/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#ifndef __NR_CHANNEL_COMPENSATION__H__
#define __NR_CHANNEL_COMPENSATION__H__

#include "platform_types.h"
#include <stdbool.h>

/**
 * @brief Matched filter of a single layer over a whole symbol, MRC over the Rx antennas.
 *
 * For what needs the equalized symbols themselves: DFT-s-OFDM (frequency equalization and IDFT before the LLRs), the
 * SCI-2 of the PSSCH, and the displays. The receivers run on nr_inner_rx(), which computes the same per tile.
 *
 * @param buffer_length REs per row, multiple of 8; all of them are processed
 * @param nb_rx_ant number of RX antennas
 * @param rxFext received symbols [nb_rx_ant][buffer_length]
 * @param chFext channel estimates of the layer [nb_rx_ant][buffer_length]
 * @param cpe common phase error applied to the channel (INT16_MAX, 0: none)
 * @param mod_order modulation order, for the magnitudes (2: none)
 * @param output_shift right shift of the products
 * @param rxComp matched-filter output [buffer_length]
 * @param maga,magb,magc channel energy times the QAM thresholds, as nr_compute_llr takes them [buffer_length]; written from
 * 16QAM, 64QAM and 256QAM on, else may be NULL
 */
void nr_mrc_1layer(uint32_t buffer_length,
                   int nb_rx_ant,
                   const c16_t rxFext[nb_rx_ant][buffer_length],
                   const c16_t chFext[nb_rx_ant][buffer_length],
                   c16_t cpe,
                   int mod_order,
                   int output_shift,
                   c16_t *rxComp,
                   c16_t *maga,
                   c16_t *magb,
                   c16_t *magc);

/**
 * @brief Receiver of one CP-OFDM symbol, from the extracted REs to the LLRs, shared by the UE (PDSCH) and the gNB (PUSCH).
 *
 * 1 layer: matched filter and max-log LLRs. 2 layers: matched filter, Gram matrix and L-best detector, in FP16 for
 * 64/256QAM on the CPUs that have it. 3 and 4 layers: nr_compute_deflated_llr(). The matched filter is computed with the
 * LLRs in tiles that stay in L1; it is not available to the caller, see nr_mrc_1layer().
 *
 * @param length number of REs
 * @param buffer_length REs per row of rxFext and chFext, multiple of 16
 * @param nb_rx_ant number of RX antennas
 * @param nb_layer number of layers, 1 to 4
 * @param mod_orders modulation order per layer; they may differ (MU-MIMO) with lbest = NR_LBEST_L1 and llr_cw = NULL only
 * @param rxFext received symbols [nb_rx_ant][buffer_length]
 * @param chFext channel estimates [nb_layer][nb_rx_ant][buffer_length]
 * @param cpe common phase error applied to the channel (INT16_MAX, 0: none)
 * @param output_shift log2_maxh
 * @param lbest detector above 1 layer, NR_LBEST_*
 * @param lambda nr_2layer_seed_lambda()
 * @param llr per-layer LLRs, written in groups of 16 REs; with llr_cw, scratch above 2 layers and unused below
 * @param scramble descrambling sequence of llr_cw, +1 or -1 per LLR, or NULL
 * @param llr_cw codeword LLRs (layers demapped and descrambled), or NULL to get them per layer
 */
void nr_inner_rx(uint32_t length,
                 uint32_t buffer_length,
                 int nb_rx_ant,
                 int nb_layer,
                 const uint8_t mod_orders[nb_layer],
                 c16_t rxFext[nb_rx_ant][buffer_length],
                 c16_t chFext[nb_layer][nb_rx_ant][buffer_length],
                 c16_t cpe,
                 int output_shift,
                 int lbest,
                 float lambda,
                 int16_t **llr,
                 const int16_t *scramble,
                 int16_t *llr_cw);

#endif /* __NR_CHANNEL_COMPENSATION__H__ */
