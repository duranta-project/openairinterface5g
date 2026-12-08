/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "nr_mac_test_setup.h"

#include <stdlib.h>
#include <string.h>

#include "LAYER2/NR_MAC_gNB/mac_proto.h"
#include "LAYER2/NR_MAC_gNB/nr_mac_cell.h"
#include "LAYER2/NR_MAC_gNB/nr_radio_config.h"
#include "NR_CellGroupConfig.h"
#include "NR_ReconfigurationWithSync.h"
#include "NR_RLC-BearerConfig.h"
#include "common/ran_context.h"
#include "common/utils/assertions.h"
#include "common/utils/oai_asn1.h"
#include "executables/softmodem-common.h"
#include "openair2/LAYER2/nr_rlc/nr_rlc_oai_api.h"

/* From openair1/SIMULATION/NR_PHY (SIMU), declared in nr_unitary_defs.h, which
 * also defines globals and cannot be included twice in one program. */
void prepare_scc(NR_ServingCellConfigCommon_t *scc);
void fill_scc_sim(NR_ServingCellConfigCommon_t *scc, uint64_t *ssb_bitmap, int N_RB_DL, int N_RB_UL, int mu_dl, int mu_ul);
void fix_scc(NR_ServingCellConfigCommon_t *scc, uint64_t ssbmap);

nr_mac_config_t nr_mac_test_default_mac_config(void)
{
  return (nr_mac_config_t){
      .pdsch_AntennaPorts = {.N1 = 1, .N2 = 1, .XP = 1},
      .pusch_AntennaPorts = 1,
      .min_k1 = 6,
      .min_k2 = 6,
      .do_CSIRS = 0,
      .do_SRS = 0,
      .num_dlharq = 16,
      .num_ulharq = 16,
      .max_num_rsrp = 1,
      .maxMIMO_layers = 1,
      .force_256qam_off = false,
      .timer_config.sr_ProhibitTimer = 0,
      .timer_config.sr_TransMax = 64,
      .timer_config.sr_ProhibitTimer_v1700 = 0,
      .timer_config.t300 = 400,
      .timer_config.t301 = 400,
      .timer_config.t304 = 2000,
      .timer_config.t310 = 2000,
      .timer_config.n310 = 10,
      .timer_config.t311 = 3000,
      .timer_config.n311 = 1,
      .timer_config.t319 = 400,
      .num_agg_level_candidates = {0, 4, 4, 2, 0},
      .beam_config.beams_per_period = 1,
  };
}

nr_rlc_configuration_t nr_mac_test_default_rlc_config(void)
{
  return (nr_rlc_configuration_t){
      .srb = {.t_poll_retransmit = 45,
              .t_reassembly = 35,
              .t_status_prohibit = 0,
              .poll_pdu = -1,
              .poll_byte = -1,
              .max_retx_threshold = 8,
              .sn_field_length = 12},
      /* t_status_prohibit = 0 (ms0): an AM DRB reports status every slot. */
      .drb_am = {.t_poll_retransmit = 45,
                 .t_reassembly = 15,
                 .t_status_prohibit = 0,
                 .poll_pdu = 64,
                 .poll_byte = 1024 * 500,
                 .max_retx_threshold = 32,
                 .sn_field_length = 18},
      .drb_um = {.t_reassembly = 15, .sn_field_length = 12},
  };
}

/* Common search spaces 1..3 as gnb_config.c adds them to the SCC: SIB1 in 0,
 * RA in 1, paging in 2, other SI in 3. */
static void add_common_search_spaces(NR_ServingCellConfigCommon_t *scc)
{
  NR_PDCCH_ConfigCommon_t *pcc = scc->downlinkConfigCommon->initialDownlinkBWP->pdcch_ConfigCommon->choice.setup;
  pcc->commonSearchSpaceList = calloc_or_fail(1, sizeof(*pcc->commonSearchSpaceList));
  const int candidates[NUM_PDCCH_AGG_LEVELS] = {[PDCCH_AGG_LEVEL4] = NR_SearchSpace__nrofCandidates__aggregationLevel4_n2};
  for (int id = 1; id <= 3; id++)
    asn1cSeqAdd(&pcc->commonSearchSpaceList->list, rrc_searchspace_config(true, id, 0, candidates));
  asn1cCallocOne(pcc->searchSpaceSIB1, 0);
  asn1cCallocOne(pcc->ra_SearchSpace, 1);
  asn1cCallocOne(pcc->pagingSearchSpace, 2);
  asn1cCallocOne(pcc->searchSpaceOtherSystemInformation, 3);
}

void nr_mac_test_cell_init(nr_mac_test_cell_t *t, int n_rb, int mu, void (*phy_config_req)(NR_PHY_Config_t *config))
{
  NR_IF_Module_t *if_inst = NR_IF_Module_init(0);
  AssertFatal(if_inst != NULL, "Cannot register interface\n");
  if_inst->NR_PHY_config_req = phy_config_req;

  t->scc = calloc_or_fail(1, sizeof(*t->scc));
  prepare_scc(t->scc);
  uint64_t ssb_bitmap = 1;
  fill_scc_sim(t->scc, &ssb_bitmap, n_rb, n_rb, mu, mu);
  fix_scc(t->scc, ssb_bitmap);
  if (IS_SA_MODE(get_softmodem_params()))
    add_common_search_spaces(t->scc);

  RC.nb_nr_macrlc_inst = 1;
  t->mac = mac_top_init_gNB(ngran_gNB, &t->rlc_config);
  t->cell = nr_mac_cell_alloc(t->mac, t->scc);
  nr_mac_cell_config_scc(t->cell, t->scc, &t->conf);
  nr_mac_send_config_req(t->mac, &t->cell->config, nr_mac_get_cell_phy_id(t->mac, t->cell));
}

NR_UE_info_t *nr_mac_test_add_ue(nr_mac_test_cell_t *t, int index, rnti_t rnti, NR_RLC_Config_PR drb_mode)
{
  NR_feature_set_ids_t ids = {0};
  NR_CellGroupConfig_t *cg;
  if (IS_SA_MODE(get_softmodem_params())) {
    /* as the MAC builds it in SA: initial CellGroup, then the update of the
     * first RRCReconfiguration (no UE capabilities) */
    cg = get_initial_cellGroupConfig(index, false, t->scc, t->cell, &t->rlc_config, 0);
    AssertFatal(cg != NULL, "invalid radio configuration\n");
    update_cellGroupConfig(cg, index, NULL, &ids, t->cell, t->scc);
  } else {
    cg = get_default_secondaryCellGroup(t->scc, NULL, &ids, 0, 1, &t->conf, t->cell, index, 0);
    cg->spCellConfig->reconfigurationWithSync = get_reconfiguration_with_sync(rnti, index, t->cell, 0);
  }

  /* Add DRB 1 to the CellGroup so nr_mac_add_test_ue registers its LCID. */
  const int priority = 13;
  NR_RLC_BearerConfig_t *drb =
      get_DRB_RLC_BearerConfig(NR_MAC_TEST_DRB_LCID, NR_MAC_TEST_DRB_ID, drb_mode, priority, &t->rlc_config);
  if (!cg->rlc_BearerToAddModList)
    cg->rlc_BearerToAddModList = calloc_or_fail(1, sizeof(*cg->rlc_BearerToAddModList));
  asn1cSeqAdd(&cg->rlc_BearerToAddModList->list, drb);

  /* nr_mac_add_test_ue() asserts phy_test, but phy_test also changes how the
   * MAC schedules (preprocessors, RA, CSI handling). Enable it only for this
   * call so callers keep whatever mode they run the scheduler in. */
  softmodem_params_t *params = get_softmodem_params();
  const int phy_test = params->phy_test;
  params->phy_test = 1;
  bool ok = nr_mac_add_test_ue(t->mac, t->cell, rnti, cg);
  params->phy_test = phy_test;
  AssertFatal(ok, "Failed to add test UE %d (rnti=%04x)\n", index, rnti);

  NR_UE_info_t *UE = find_connected_nr_ue(&t->mac->UE_info, rnti);
  AssertFatal(UE != NULL, "UE %d not found in connected list\n", index);
  configure_UE_BWP(t->cell, t->scc, UE, false, NR_SearchSpace__searchSpaceType_PR_ue_Specific, -1, -1);

  /* nr_mac_add_test_ue registers the LCIDs but does not create the RLC entities. */
  const struct NR_CellGroupConfig__rlc_BearerToAddModList *l = cg->rlc_BearerToAddModList;
  for (int i = 0; i < l->list.count; i++) {
    const NR_RLC_BearerConfig_t *b = l->list.array[i];
    if (b->servedRadioBearer->present == NR_RLC_BearerConfig__servedRadioBearer_PR_srb_Identity)
      nr_rlc_add_srb(rnti, b->servedRadioBearer->choice.srb_Identity, b);
  }
  nr_rlc_add_drb(rnti, NR_MAC_TEST_DRB_ID, drb);
  return UE;
}

void nr_mac_test_dl_data_req(rnti_t rnti, int bytes)
{
  uint8_t *sdu = malloc_or_fail(bytes);
  memset(sdu, 0xAB, bytes);
  protocol_ctxt_t ctxt = {.rntiMaybeUEid = rnti, .enb_flag = 1, .module_id = 0};
  nr_rlc_data_req(&ctxt, 0 /* srb_flag: 0 = DRB */, NR_MAC_TEST_DRB_ID, 0, bytes, sdu);
  /* nr_rlc_data_req frees sdu */
}
