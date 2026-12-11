/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#ifndef NR_CP_SECTIONS_H
#define NR_CP_SECTIONS_H

#include <stdint.h>

#define NR_CP_NUM_SYMBOLS 14
// sections per slot and O-RU: as XRAN_MAX_SECTIONS_PER_SLOT, what xran sends per eAxC and slot
#define NR_CP_MAX_SECTIONS 32

/*! PRBs [start_prb, start_prb + num_prb) of the symbols in sym_mask on the eAxCs [first_ant, first_ant + num_ants) of
 * an O-RU: what one split 7.2 C-plane section describes */
typedef struct {
  uint8_t first_ant;
  uint8_t num_ants;
  uint16_t sym_mask; // bit s: symbol s of the slot
  uint16_t start_prb;
  uint16_t num_prb;
  uint16_t beam; // O-RAN beamId; 0: no beamforming
} cp_section_t;

#endif /* NR_CP_SECTIONS_H */
