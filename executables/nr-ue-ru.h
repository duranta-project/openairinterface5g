/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#ifndef NR_UE_RU_H
#define NR_UE_RU_H

#include "PHY/defs_nr_UE.h"
#include "radio/COMMON/common_lib.h"

void nrue_set_cell_params(configmodule_interface_t *cfg);
int nrue_get_band(const PHY_VARS_NR_UE *UE);
int nrue_get_ru_count(void);
nrUE_RU_params_t *nrue_get_ru(int ru_id);
void nrue_set_ru_params(configmodule_interface_t *cfg);

void nrue_init_openair0(void);

void nrue_ru_start(void);
void nrue_ru_stop(void);
void nrue_ru_end(void);
void nrue_ru_set_freq(PHY_VARS_NR_UE *UE, uint64_t ul_carrier, uint64_t dl_carrier, int freq_offset);
/// TX power calibration of the radio device of the UE: the rfsim can set it while running
const openair0_tx_power_t *nrue_ru_tx_power(const PHY_VARS_NR_UE *UE);
void nrue_ru_get_freq(const PHY_VARS_NR_UE *UE, uint64_t *ul_carrier, uint64_t *dl_carrier, int channel);
int nrue_ru_adjust_rx_gain(PHY_VARS_NR_UE *UE, int gain_change);
int nrue_ru_read(PHY_VARS_NR_UE *UE, openair0_timestamp_t *ptimestamp, void **buff, int nsamps, int num_antennas);
/* the next nsamps RX samples of this UE, without copy: *samples point into the ring shared by the UEs of the RU (or into
   own_buf, filled by the device, with one UE per RU), valid until nrue_ru_release(). Consumed as nrue_ru_read() for the
   order of the reads */
int nrue_ru_acquire(PHY_VARS_NR_UE *UE, openair0_timestamp_t *ptimestamp, c16_t **samples, int nsamps, c16_t **own_buf);
void nrue_ru_release(PHY_VARS_NR_UE *UE);
int nrue_ru_write(PHY_VARS_NR_UE *UE, openair0_timestamp_t timestamp, void **buff, int nsamps, int num_antennas, int flags);
int nrue_ru_write_reorder(PHY_VARS_NR_UE *UE, openair0_timestamp_t timestamp, void **txp, int nsamps, int nbAnt, int flags);
/* the same, adding only the samples of [add_from, add_to[ (timestamps), the others of the write being silence */
int nrue_ru_write_reorder_range(PHY_VARS_NR_UE *UE,
                                openair0_timestamp_t timestamp,
                                void **txp,
                                int nsamps,
                                int nbAnt,
                                int flags,
                                openair0_timestamp_t add_from,
                                openair0_timestamp_t add_to);
void nrue_ru_write_reorder_clear_context(PHY_VARS_NR_UE *UE);

#endif
