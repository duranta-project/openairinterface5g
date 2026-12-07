/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/*
 * C side of the nrUE neighbor search tests: SSBs of several cells generated with the gNB TX functions, and a UE that
 * runs them through the neighbor search and measurement tasks of nr_ue_measurements.c. The PHY headers cannot be
 * included from C++.
 */

#ifndef TEST_NR_NEIGHBOR_SEARCH_ENV_H
#define TEST_NR_NEIGHBOR_SEARCH_ENV_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define NEIGHBOR_TEST_SERVING_PCI 0
/// Value of neighbor_test_reported_rsrp() for a PCI without a measurement report
#define NEIGHBOR_TEST_NO_REPORT INT32_MIN

typedef struct {
  int pci;
  int ssb_index; ///< case C: 0 and 1 in slot 0, 2 and 3 in slot 1
  double gain_dB;
  int delay; ///< samples
} neighbor_test_cell_t;

typedef struct neighbor_test_frame neighbor_test_frame_t;
typedef struct neighbor_test_ue neighbor_test_ue_t;

typedef struct {
  bool valid_meas;
  int ssb_slot;
  int consec_fail;
} neighbor_test_cell_state_t;

/// Loads the libraries and sets the frame parameters: band 78, 106 PRB, 30 kHz, 1 RX antenna, serving PCI 0
void neighbor_test_init(void);
/// Seeds the noise of neighbor_test_generate_frame()
void neighbor_test_seed(unsigned seed);
int neighbor_test_slots_per_frame(void);
int neighbor_test_meas_period_ms(void);

/// One received frame with the SSBs of cells, at 20 dB SNR referred to the first cell
neighbor_test_frame_t *neighbor_test_generate_frame(const neighbor_test_cell_t *cells, int num_cells);
void neighbor_test_free_frame(neighbor_test_frame_t *frame);

/// UE camped on the serving PCI, without neighbors
neighbor_test_ue_t *neighbor_test_new_ue(void);
void neighbor_test_free_ue(neighbor_test_ue_t *ue);
/// Neighbor entry idx of the measConfig on the serving SSB frequency; pci -1 for a blind search entry
void neighbor_test_add_neighbor(neighbor_test_ue_t *ue, int idx, int pci);
/// Sets the state of neighbor entry idx as after a measurement in slot ssb_slot (-1 for none) at last_meas_slot
void neighbor_test_set_measured(neighbor_test_ue_t *ue, int idx, int ssb_slot, int last_meas_slot);
neighbor_test_cell_state_t neighbor_test_cell_state(const neighbor_test_ue_t *ue, int idx);

/// nr_ue_search_new_neighboring_cell() on slot of frame
void neighbor_test_blind_search(neighbor_test_ue_t *ue, const neighbor_test_frame_t *frame, int frame_rx, int slot);
/// PCIs found by the blind search, as a bitmap (PCIs above 62 on bit 63)
uint64_t neighbor_test_found_pcis(const neighbor_test_ue_t *ue);

/// nr_ue_meas_neighboring_cell() on slot of frame; clears the measurement reports first
void neighbor_test_measure(neighbor_test_ue_t *ue, const neighbor_test_frame_t *frame, int frame_rx, int slot);
/// RSRP reported to RRC for pci by the last neighbor_test_measure(), or NEIGHBOR_TEST_NO_REPORT
int neighbor_test_reported_rsrp(int pci);

bool neighbor_test_meas_due(const neighbor_test_ue_t *ue, int idx, int frame, int slot);

#ifdef __cplusplus
}
#endif

#endif
