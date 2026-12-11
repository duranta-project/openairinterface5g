/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#ifndef _ORAN_ISOLATE_H_
#define _ORAN_ISOLATE_H_

#include <stdio.h>

#include <pthread.h>
#include <stdint.h>

#include "xran_fh_o_du.h"
#include "oran-init.h"
#include "openair1/PHY/TOOLS/tools_defs.h"
#include "openair1/PHY/defs_nr_common.h"
#include "openair1/PHY/NR_TRANSPORT/nr_transport_proto.h"
#include "radio/COMMON/nr_cp_sections.h"

void print_fhi_counters(struct xran_fh_init fh_init, struct xran_fh_config *fh_config);

/** @brief Reads PUSCH data of one antenna from its slot buffer dstcp into rxdataF_ant (the slot's position in rxdataF). */
void xran_fh_rx_read_slot_ant(const struct xran_ru_config *ru_conf,
                              const int fft_size,
                              struct xran_buffer_list *dstcp,
                              int32_t *rxdataF_ant);
/** @brief Reads PRACH data of one antenna from its slot buffer prachdstdecomp into prach_dst, skipping kbar int16 of the PRACH PRBs. */
void xran_fh_rx_prach_read_slot_ant(const struct xran_ru_config *ru_conf, const struct xran_prach_config *prach_conf, const int kbar, struct xran_buffer_list *prachdstdecomp, c16_t *prach_dst);
/** @brief Builds the C-plane PRB map buf of direction dir of one eAxC for a slot from its sections secs[0..num_secs[,
 * all on symbols of sym_mask (bit s: symbol s): one C-plane section per section and run of consecutive symbols carrying
 * the same sections (per section and symbol if one_symbol and the slot has several runs), with its beam ID, split into
 * elements that fit the MTU mtu; xran sends C-plane (and DL U-plane) only for these PRBs (PRB blanking, O-RAN CUS
 * §8.4.2.2), and nothing on symbols without sections. */
void xran_build_cp_eaxc(const uint8_t dir,
                        const uint16_t sym_mask,
                        const cp_section_t *const *secs,
                        const int num_secs,
                        const struct xran_fh_config *fh_cfg,
                        const uint32_t mtu,
                        const bool one_symbol,
                        struct xran_buffer_list *buf);
/** @brief Writes TX data (PDSCH) of one antenna into its slot buffers srccp (PRB map) and src (U-plane). */
void xran_fh_tx_send_slot_ant(const int fft_size, c16_t *txdataF_ant, struct xran_buffer_list *srccp, struct xran_buffer_list *src);

#endif /* _ORAN_ISOLATE_H_ */
