/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#ifndef NR_MAC_RRC_TYPES_H_
#define NR_MAC_RRC_TYPES_H_

#include <stdint.h>

#define NUMBER_OF_NEIGHBORING_CELLS_MAX 8

typedef struct nr_neighbor_cell_info {
  int16_t Nid_cell; // Physical Cell ID
  uint32_t ssb_freq; // SSB frequency (ARFCN)
  uint8_t active; // 1 = active, 0 = inactive
} nr_neighbor_cell_info_t;

typedef enum {
  NR_MAC_RA_START_SETUP,
  NR_MAC_RA_START_T300,
  NR_MAC_RA_START_REESTABLISHMENT,
} nr_mac_ra_start_cause_t;

#endif /* NR_MAC_RRC_TYPES_H_ */
