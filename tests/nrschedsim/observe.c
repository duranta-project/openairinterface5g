/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "observe.h"

#include "LAYER2/NR_MAC_COMMON/nr_mac_common.h"
#include "LAYER2/NR_MAC_gNB/mac_proto.h"
#include "common/utils/assertions.h"

sim_la_state_t sim_observe_la(const NR_UE_info_t *UE)
{
  const NR_UE_sched_ctrl_t *sc = &UE->UE_sched_ctrl;
  return (sim_la_state_t){
      .dl_snr = olla_get_snrx10(&sc->dl_olla_stats) / 10.0f,
      .dl_delta = sc->dl_olla_stats.delta_olla,
      .ul_snr = olla_get_snrx10(&sc->ul_olla_stats) / 10.0f,
      .ul_delta = sc->ul_olla_stats.delta_olla,
      .ul_ph = sc->ph,
  };
}

void sim_start_la(NR_UE_info_t *UE, float snr_db)
{
  NR_UE_sched_ctrl_t *sc = &UE->UE_sched_ctrl;
  sc->dl_olla_stats = olla_init(10 * snr_db);
  sc->ul_olla_stats = olla_init(10 * snr_db);
}

int sim_observe_dl_feedback(const NR_UE_info_t *UE, sim_dl_harq_view_t *out, int max)
{
  const NR_UE_sched_ctrl_t *sc = &UE->UE_sched_ctrl;
  int n = 0;
  for (int pid = sc->feedback_dl_harq.head; pid >= 0; pid = sc->feedback_dl_harq.next[pid]) {
    AssertFatal(n < max, "more than %d DL HARQ processes waiting for feedback\n", max);
    const NR_UE_harq_t *h = &sc->harq_processes[pid];
    out[n++] = (sim_dl_harq_view_t){
        .pid = pid,
        .feedback_frame = h->feedback_frame,
        .feedback_slot = h->feedback_slot,
        .round = h->round,
        .mcs = h->sched_pdsch.mcs,
        .layers = h->sched_pdsch.nrOfLayers,
    };
  }
  return n;
}

int sim_observe_ul_tpc_db(const NR_UE_info_t *UE, int pid)
{
  static const int tpc_db[4] = {-1, 0, 1, 3};
  const int tpc = UE->UE_sched_ctrl.ul_harq_processes[pid].sched_pusch.tpc_pusch;
  AssertFatal(tpc >= 0 && tpc < 4, "TPC %d\n", tpc);
  return tpc_db[tpc];
}

int sim_observe_phr_period(const NR_UE_info_t *UE, int slots_per_frame)
{
  const NR_MAC_CellGroupConfig_t *mac = UE->CellGroup ? UE->CellGroup->mac_CellGroupConfig : NULL;
  if (!mac || !mac->phr_Config || mac->phr_Config->present != NR_SetupRelease_PHR_Config_PR_setup)
    return -1;
  /* TS 38.331 PHR-Config: sf10 .. sf1000, infinity */
  static const int sf[] = {10, 20, 50, 100, 200, 500, 1000, -1};
  const int t = sf[mac->phr_Config->choice.setup->phr_PeriodicTimer];
  return t < 0 ? -1 : t * slots_per_frame / 10;
}

int sim_observe_csi_reports(const NR_UE_info_t *UE, int frame, int slot, int slots_per_frame, sim_csi_report_view_t *out, int max)
{
  const NR_CSI_MeasConfig_t *meas = UE->sc_info.csi_MeasConfig;
  if (!meas || !meas->csi_ReportConfigToAddModList)
    return 0;
  int n = 0;
  for (int id = 0; id < meas->csi_ReportConfigToAddModList->list.count; id++) {
    const NR_CSI_ReportConfig_t *csirep = meas->csi_ReportConfigToAddModList->list.array[id];
    int period, offset;
    csi_period_offset(csirep, NULL, &period, &offset);
    if (!is_periodic_occasion(frame, slot, slots_per_frame, period, offset))
      continue;
    AssertFatal(n < max, "more than %d CSI reports in one slot\n", max);
    const nr_csi_report_t *r = &UE->csi_report_template[id];
    const CSI_Meas_bitlen_t *b = &r->csi_meas_bitlen;
    sim_csi_kind_t kind = SIM_CSI_OTHER;
    if (r->reportQuantity_type_r16 == NR_CSI_ReportConfig__ext2__reportQuantity_r16_PR_NOTHING) {
      switch (r->reportQuantity_type) {
        case NR_CSI_ReportConfig__reportQuantity_PR_ssb_Index_RSRP:
          kind = SIM_CSI_SSB_RSRP;
          break;
        case NR_CSI_ReportConfig__reportQuantity_PR_cri_RSRP:
          kind = SIM_CSI_CRI_RSRP;
          break;
        case NR_CSI_ReportConfig__reportQuantity_PR_cri_RI_CQI:
        case NR_CSI_ReportConfig__reportQuantity_PR_cri_RI_PMI_CQI:
        case NR_CSI_ReportConfig__reportQuantity_PR_cri_RI_LI_PMI_CQI:
          kind = SIM_CSI_CQI;
          break;
        default:
          break;
      }
    }
    out[n++] = (sim_csi_report_view_t){
        .kind = kind,
        .nb_ssbri_cri = r->CSI_report_bitlen.nb_ssbri_cri,
        .cri_ssbri_bitlen = r->CSI_report_bitlen.cri_ssbri_bitlen,
        .rsrp_bitlen = r->CSI_report_bitlen.rsrp_bitlen,
        .diff_rsrp_bitlen = r->CSI_report_bitlen.diff_rsrp_bitlen,
        .cqi_table = csirep->cqi_Table ? *csirep->cqi_Table : NR_CSI_ReportConfig__cqi_Table_table1,
        .ri_restriction = b->ri_restriction,
        .cri_bitlen = b->cri_bitlen,
        .ri_bitlen = b->ri_bitlen,
        .bitlen = nr_get_csi_bitlen((nr_csi_report_t *)r),
    };
    for (int k = 0; k < 8; k++) {
      out[n - 1].li_bitlen[k] = b->li_bitlen[k];
      out[n - 1].pmi_x1_bitlen[k] = b->pmi_x1_bitlen[k];
      out[n - 1].pmi_x2_bitlen[k] = b->pmi_x2_bitlen[k];
      out[n - 1].cqi_bitlen[k] = b->cqi_bitlen[k];
    }
  }
  return n;
}

void sim_observe_slot_symbols(const nr_cell_sched_t *cell, int slot, int *dl_symbols, int *ul_symbols)
{
  const frame_structure_t *fs = &cell->frame_structure;
  if (fs->frame_type == FDD) {
    *dl_symbols = NR_SYMBOLS_PER_SLOT;
    *ul_symbols = NR_SYMBOLS_PER_SLOT;
    return;
  }
  const tdd_bitmap_t *b = &fs->period_cfg.tdd_slot_bitmap[slot % fs->numb_slots_period];
  switch (b->slot_type) {
    case TDD_NR_DOWNLINK_SLOT:
      *dl_symbols = NR_SYMBOLS_PER_SLOT;
      *ul_symbols = 0;
      break;
    case TDD_NR_UPLINK_SLOT:
      *dl_symbols = 0;
      *ul_symbols = NR_SYMBOLS_PER_SLOT;
      break;
    default:
      *dl_symbols = b->num_dl_symbols;
      *ul_symbols = b->num_ul_symbols;
      break;
  }
}
