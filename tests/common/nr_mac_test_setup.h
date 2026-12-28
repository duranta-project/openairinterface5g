/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/* Cell, MAC and test-UE setup shared by the in-process gNB MAC tests
 * (nr_dlbench, nr_schedsim). No PHY state is created here. */

#ifndef NR_MAC_TEST_SETUP_H
#define NR_MAC_TEST_SETUP_H

#include "LAYER2/NR_MAC_gNB/nr_mac_gNB.h"
#include "NR_ServingCellConfigCommon.h"
#include "openair2/LAYER2/nr_rlc/nr_rlc_configuration.h"

/* nr_mac_add_test_ue maps DRB 1 to logical channel ID 4. */
#define NR_MAC_TEST_DRB_ID 1
#define NR_MAC_TEST_DRB_LCID 4

typedef struct {
  gNB_MAC_INST *mac;
  nr_cell_sched_t *cell;
  NR_ServingCellConfigCommon_t *scc;
  nr_mac_config_t conf;
  nr_rlc_configuration_t rlc_config;
} nr_mac_test_cell_t;

/* Defaults for nr_mac_test_cell_t.conf and .rlc_config. Adjust them before
 * calling nr_mac_test_cell_init(). */
nr_mac_config_t nr_mac_test_default_mac_config(void);
nr_rlc_configuration_t nr_mac_test_default_rlc_config(void);

/* Build a TDD SCC for n_rb/mu, init the MAC and one cell with t->conf and
 * t->rlc_config, and send the PHY config request to phy_config_req. */
void nr_mac_test_cell_init(nr_mac_test_cell_t *t, int n_rb, int mu, void (*phy_config_req)(NR_PHY_Config_t *config));

/* Add connected test UE number `index` with DRB 1 in `drb_mode` (RLC entity
 * included), as RRC would after a reconfiguration. */
NR_UE_info_t *nr_mac_test_add_ue(nr_mac_test_cell_t *t, int index, rnti_t rnti, NR_RLC_Config_PR drb_mode);

/* Queue `bytes` of DL data on the UE's DRB 1. */
void nr_mac_test_dl_data_req(rnti_t rnti, int bytes);

#endif
