/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/*!
 * \brief UE measurements routines
 */

#include "executables/softmodem-common.h"
#include "executables/nr-uesoftmodem.h"
#include "PHY/nr_phy_common/inc/nr_phy_common.h"
#include "nr/nr_common.h"
#include "executables/nr-softmodem-common.h"
#include "PHY/defs_nr_UE.h"
#include "PHY/INIT/nr_phy_init.h"
#include "common/utils/LOG/log.h"
#include "PHY/sse_intrin.h"
#include "SCHED_NR_UE/defs.h"
#include "PHY/NR_REFSIG/sss_nr.h"
#include "PHY/NR_REFSIG/pss_nr.h"
#include "PHY/NR_REFSIG/ss_pbch_nr.h"
#include "PHY/MODULATION/modulation_UE.h"
#include "PHY/NR_REFSIG/nr_refsig.h"
#include "PHY/NR_UE_TRANSPORT/nr_transport_proto_ue.h"
#include "PHY/NR_UE_ESTIMATION/nr_estimation.h"

#define NR_UE_MEAS_PERIOD_MS 200
#define K1 ((long long int) 512)
#define K2 ((long long int) (1024-K1))
// the noise is measured on 16 REs per antenna at each SSB and changes slowly: longer average than for the signal
#define K1_N0 ((long long int)768)
#define K2_N0 ((long long int)(1024 - K1_N0))

//#define DEBUG_MEAS_RRC
//#define DEBUG_MEAS_UE
//#define DEBUG_RANK_EST

void nr_ue_measurements(PHY_VARS_NR_UE *ue,
                        const UE_nr_rxtx_proc_t *proc,
                        int number_rbs,
                        uint16_t l,
                        uint32_t pdsch_est_size,
                        int32_t dl_ch_estimates[][pdsch_est_size])
{
  int slot = proc->nr_slot_rx;
  int aarx, aatx, gNB_id = 0;
  NR_DL_FRAME_PARMS *frame_parms = &ue->frame_parms;
  int ch_offset = frame_parms->ofdm_symbol_size * l;
  ue->measurements.nb_antennas_rx = frame_parms->nb_antennas_rx;

  allocCast3D(rx_spatial_power,
              int,
              ue->measurements.rx_spatial_power,
              NUMBER_OF_CONNECTED_gNB_MAX,
              cmax(frame_parms->nb_antenna_ports_gNB, 1),
              cmax(frame_parms->nb_antennas_rx, 1),
              false);
  allocCast3D(rx_spatial_power_dB,
              short,
              ue->measurements.rx_spatial_power_dB,
              NUMBER_OF_CONNECTED_gNB_MAX,
              cmax(frame_parms->nb_antenna_ports_gNB, 1),
              cmax(frame_parms->nb_antennas_rx, 1),
              false);

  // signal measurements
  for (gNB_id = 0; gNB_id < ue->n_connected_gNB; gNB_id++) {
    ue->measurements.rx_power_tot[gNB_id] = 0;
    for (aarx = 0; aarx < frame_parms->nb_antennas_rx; aarx++) {
      int rx_power = 0;
      for (aatx = 0; aatx < frame_parms->nb_antenna_ports_gNB; aatx++) {
        const int z = signal_energy_nodc((c16_t*)&dl_ch_estimates[gNB_id][ch_offset], number_rbs * NR_NB_SC_PER_RB);
        rx_spatial_power[gNB_id][aatx][aarx] = z;
        if (rx_spatial_power[gNB_id][aatx][aarx] < 0)
          rx_spatial_power[gNB_id][aatx][aarx] = 0;
        rx_spatial_power_dB[gNB_id][aatx][aarx] = dB_fixed(rx_spatial_power[gNB_id][aatx][aarx]);
        rx_power += rx_spatial_power[gNB_id][aatx][aarx];
      }
      ue->measurements.rx_power_tot[gNB_id] += rx_power;
    }
    ue->measurements.rx_power_tot_dB[gNB_id] =  dB_fixed(ue->measurements.rx_power_tot[gNB_id]);
  }

  // filter to remove jitter
  if (ue->init_averaging == 0) {

    for (gNB_id = 0; gNB_id < ue->n_connected_gNB; gNB_id++)
      ue->measurements.rx_power_avg[gNB_id] = (int)((K1 * ue->measurements.rx_power_avg[gNB_id] + K2 * ue->measurements.rx_power_tot[gNB_id]) >> 10);

  } else {

    for (gNB_id = 0; gNB_id < ue->n_connected_gNB; gNB_id++)
      ue->measurements.rx_power_avg[gNB_id] = ue->measurements.rx_power_tot[gNB_id];

    ue->init_averaging = 0;

  }

  for (gNB_id = 0; gNB_id < ue->n_connected_gNB; gNB_id++) {

    ue->measurements.rx_power_avg_dB[gNB_id] = dB_fixed( ue->measurements.rx_power_avg[gNB_id]);
    ue->measurements.wideband_cqi_tot[gNB_id] = ue->measurements.rx_power_tot_dB[gNB_id] - ue->measurements.n0_power_tot_dB;
    ue->measurements.wideband_cqi_avg[gNB_id] = ue->measurements.rx_power_avg_dB[gNB_id] - ue->measurements.n0_power_avg_dB;
    ue->measurements.rx_rssi_dBm[gNB_id] =
        ue->measurements.rx_power_avg_dB[gNB_id] + 30 - SQ15_SQUARED_NORM_FACTOR_DB
        - ((int)openair0_cfg_g[ue->rf_map.card].rx_gain[0] - (int)openair0_cfg_g[ue->rf_map.card].rx_gain_offset[0])
        - dB_fixed(ue->frame_parms.ofdm_symbol_size);

    LOG_D(PHY, "[gNB %d] Slot %d, RSSI %d dB (%d dBm/RE), WBandCQI %d dB, rxPwrAvg %d, n0PwrAvg %d\n",
      gNB_id,
      slot,
      ue->measurements.rx_power_avg_dB[gNB_id],
      ue->measurements.rx_rssi_dBm[gNB_id],
      ue->measurements.wideband_cqi_avg[gNB_id],
      ue->measurements.rx_power_avg[gNB_id],
      ue->measurements.n0_power_tot);
  }
}

// This function calculates:
// - SS reference signal received digital power in dB/RE
uint32_t nr_ue_calculate_ssb_rsrp(const NR_DL_FRAME_PARMS *fp,
                                  const c16_t rxdataF[][fp->ofdm_symbol_size],
                                  int ssb_start_subcarrier)
{
  const int k_start = 56;
  const int k_end = 183;
  uint64_t rsrp = 0;

  for (int aarx = 0; aarx < fp->nb_antennas_rx; aarx++) {
    const c16_t *rxF_sss = rxdataF[aarx] + ssb_start_subcarrier;
    for (int k = k_start; k < k_end; k++)
      rsrp += squaredMod(rxF_sss[k]);
  }

  rsrp /= fp->nb_antennas_rx * (k_end - k_start);
  LOG_D(PHY, "RSRP/nb_re: %ld\n", rsrp);
  return rsrp;
}

// Send SSB RSRP measurement to MAC
static void send_ssb_rsrp_meas(PHY_VARS_NR_UE *ue,
                               const UE_nr_rxtx_proc_t *proc,
                               uint16_t Nid_cell,
                               int rsrp_dBm,
                               int ssb_index,
                               float sinr_dB)
{
  if (!ue->if_inst || !ue->if_inst->dl_indication)
    return;

  fapi_nr_l1_measurements_t l1_measurements = {
      .gNB_index = proc->gNB_id,
      .meas_type = NFAPI_NR_SS_MEAS,
      .Nid_cell = Nid_cell,
      .is_neighboring_cell = false,
      .rsrp_dBm = rsrp_dBm,
      .ssb_index = ssb_index,
      .sinr_dB = sinr_dB,
  };

  fapi_nr_rx_indication_t rx_ind;
  rx_ind.number_pdus = 0;
  nr_fill_rx_indication(&rx_ind, FAPI_NR_MEAS_IND, ue, 0, 0, NULL, proc, &l1_measurements);
  nr_downlink_indication_t dl_indication = (nr_downlink_indication_t){.gNB_index = proc->gNB_id,
                                                                      .module_id = ue->Mod_id,
                                                                      .cc_id = ue->CC_id,
                                                                      .hfn = proc->hfn_rx,
                                                                      .frame = proc->frame_rx,
                                                                      .slot = proc->nr_slot_rx,
                                                                      .rx_ind = &rx_ind};
  ue->if_inst->dl_indication(&dl_indication);
}

// The slot thread selects current results. The worker sends them to RRC.
static void queue_neighbor_report(PHY_NR_MEASUREMENTS *m, int pci, int rsrp)
{
  for (int i = 0; i < m->reports.count; i++) {
    if (m->reports.entry[i].pci == pci) {
      m->reports.entry[i].rsrp = rsrp;
      return;
    }
  }
  const int i = m->reports.count++;
  DevAssert(i < sizeofArray(m->reports.entry));
  m->reports.entry[i].pci = pci;
  m->reports.entry[i].rsrp = rsrp;
}

static void publish_neighbor_reports(PHY_VARS_NR_UE *ue)
{
  PHY_NR_MEASUREMENTS *m = &ue->measurements;
  if (ue->if_inst && ue->if_inst->meas_ind) {
    for (int i = 0; i < m->reports.count; i++)
      ue->if_inst->meas_ind(ue->Mod_id, m->reports.gnb_id, m->reports.entry[i].pci, false, true, m->reports.entry[i].rsrp);
  }
  m->reports.count = 0;
}

static void report_neighbor_cells(void *arg)
{
  PHY_VARS_NR_UE *ue = arg;
  publish_neighbor_reports(ue);
  ue->measurements.meas_request_pending = false;
}

// This function implements:
// - SS reference signal received power (SS-RSRP) as per clause 5.1.1 of 3GPP TS 38.215 version 16.3.0 Release 16
// - no Layer 3 filtering implemented (no filterCoefficient provided from RRC)
// Todo:
// - Layer 3 filtering according to clause 5.5.3.2 of 3GPP TS 38.331 version 16.2.0 Release 16
// Measurement units:
// - RSRP:    W (dBW)
// - RX Gain  dB
void nr_ue_ssb_rsrp_measurements(PHY_VARS_NR_UE *ue,
                                 int ssb_index,
                                 const UE_nr_rxtx_proc_t *proc,
                                 const c16_t rxdataF[ue->frame_parms.nb_antennas_rx][ue->frame_parms.ofdm_symbol_size])
{
  const NR_DL_FRAME_PARMS *fp = &ue->frame_parms;

  uint32_t rsrp_avg = nr_ue_calculate_ssb_rsrp(fp, rxdataF, fp->ssb_start_subcarrier);
  float rsrp_db_per_re = 10 * log10(rsrp_avg);

  openair0_config_t *cfg = &openair0_cfg_g[ue->rf_map.card];

  if (rsrp_avg == 0)
    ue->measurements.ssb_rsrp_dBm[ssb_index] = -200; // lower than any value to be reported per Table 10.1.6.1-1 of 38.133
  else
    ue->measurements.ssb_rsrp_dBm[ssb_index] = rsrp_db_per_re + 30 - SQ15_SQUARED_NORM_FACTOR_DB
                                               - ((int)cfg->rx_gain[0] - (int)cfg->rx_gain_offset[0])
                                               - dB_fixed(fp->ofdm_symbol_size);

  // to obtain non-integer dB value with a resoluion of 0.5dB
  uint32_t signal_pwr = rsrp_avg > ue->measurements.n0_power_avg ? rsrp_avg - ue->measurements.n0_power_avg : 0;
  int SNRtimes10 = dB_fixed_x10(signal_pwr) - dB_fixed_x10(ue->measurements.n0_power_avg);
  ue->measurements.ssb_sinr_dB[ssb_index] = SNRtimes10 / 10.0;

  LOG_D(PHY,
        "[UE %d] ssb %d SS-RSRP: %d dBm/RE (%f dB/RE), SS-SINR: %f dB\n",
        ue->Mod_id,
        ssb_index,
        ue->measurements.ssb_rsrp_dBm[ssb_index],
        rsrp_db_per_re,
        ue->measurements.ssb_sinr_dB[ssb_index]);

  // Send SS measurements to MAC
  send_ssb_rsrp_meas(ue,
                     proc,
                     ue->frame_parms.Nid_cell,
                     ue->measurements.ssb_rsrp_dBm[ssb_index],
                     ssb_index,
                     ue->measurements.ssb_sinr_dB[ssb_index]);
}

static void reset_neighboring_cell_info(fapi_nr_neighboring_cell_t *neighbor_cell,
                                        neighboring_cell_info_t *neighboring_cell_info,
                                        uint32_t samples_per_slot_wCP)
{
  neighboring_cell_info->pss_search_start = 0;
  neighboring_cell_info->pss_search_length = samples_per_slot_wCP;
  neighboring_cell_info->ssb_slot = -1;
  neighboring_cell_info->valid_meas = false;
  neighboring_cell_info->consec_fail = 0;
  neighbor_cell->is_candidate = false;
  if (!neighbor_cell->Nid_cell_was_configured)
    neighbor_cell->Nid_cell = -1;
}

// Scale the tracking window with the sample rate. The PSS peak must stand
// above the average over the tested positions, not just its own main lobe.
static void track_neighbor(const NR_DL_FRAME_PARMS *fp, neighboring_cell_info_t *info, int peak, int slot)
{
  const int margin = max(16, fp->ofdm_symbol_size / 16);
  info->pss_search_start = max(0, peak - margin);
  info->pss_search_length = fp->ofdm_symbol_size + 2 * margin;
  info->ssb_slot = slot;
}

static bool search_neighboring_cell(UE_nr_rxtx_proc_t *proc,
                                    NR_DL_FRAME_PARMS *frame_parms,
                                    fapi_nr_neighboring_cell_t *nr_neighboring_cell,
                                    neighboring_cell_info_t *neighboring_cell_info,
                                    c16_t **rxdata,
                                    uint32_t rxdata_size,
                                    c16_t rxdataF[][frame_parms->nb_antennas_rx][frame_parms->ofdm_symbol_size],
                                    c16_t pssTime[][frame_parms->ofdm_symbol_size],
                                    const uint16_t *exclude_nid_cells,
                                    int num_exclude_nid_cells)
{
  nr_ssb_search_params_t search_params = {
      .dl_CarrierFreq = frame_parms->dl_CarrierFreq,
      .sampling_rate = frame_parms->samples_per_subframe * 1000,
      .slots_per_frame = frame_parms->slots_per_frame,
      .slots_per_subframe = frame_parms->slots_per_subframe,
      .numerology_index = frame_parms->numerology_index,
      .ofdm_symbol_size = frame_parms->ofdm_symbol_size,
      .ofdm_offset_divisor = frame_parms->ofdm_offset_divisor,
      .nb_antennas_rx = frame_parms->nb_antennas_rx,
      .symbols_per_slot = frame_parms->symbols_per_slot,
      .N_RB_DL = frame_parms->N_RB_DL,
      .rxdata_size = rxdata_size,
      .rxdata = rxdata,
      .nb_prefix_samples = frame_parms->nb_prefix_samples,
      .nb_prefix_samples0 = frame_parms->nb_prefix_samples0,
      .ssb_start_subcarrier = frame_parms->ssb_start_subcarrier,
      .subcarrier_spacing = frame_parms->subcarrier_spacing,
      .samples_per_slot_wCP = frame_parms->samples_per_slot_wCP,
      .target_nid_cell = -1, // Blind search
      .exclude_nid_cells = exclude_nid_cells,
      .num_exclude_nid_cells = num_exclude_nid_cells,
      .apply_freq_offset = false,
      .fo_flag = false,
      .rxdataF = rxdataF,
      .pssTime = pssTime,
  };

  bool cell_detected = false;
  if (nr_search_ssb_common(&search_params)) {
    int pbch_initial_symbol = 1;
    const int N_L = (frame_parms->Lmax == 4) ? 4 : 8;
    const int N_hf = (frame_parms->Lmax == 4) ? 2 : 1;
    double metric = 0;
    // loops over possible pbch dmrs cases to retrieve best estimated i_ssb (and n_hf for Lmax=4) for multiple ssb detection
    for (int hf = 0; hf < N_hf; hf++) {
      for (int l = 0; l < N_L; l++) {
        // computing correlation between received DMRS symbols and transmitted sequence for current i_ssb and n_hf
        cd_t cumul = {0};
        for (int i = pbch_initial_symbol; i < pbch_initial_symbol + 3; i++) {
          c32_t meas = nr_pbch_dmrs_correlation(frame_parms,
                                                i,
                                                i - pbch_initial_symbol,
                                                search_params.sss_res.nid_cell,
                                                search_params.ssb_start_subcarrier,
                                                nr_gold_pbch(frame_parms->Lmax, search_params.sss_res.nid_cell, hf, l),
                                                rxdataF[i]);
          csum(cumul, cumul, meas);
        }
        double tmp = squaredMod(cumul);
        if (metric < tmp) {
          metric = tmp;
        }
      }
    }
    cell_detected = metric > NR_PBCH_DMRS_METRIC_FLOOR ? true : false;
  }

  if (cell_detected) {
    nr_neighboring_cell->Nid_cell = search_params.sss_res.nid_cell;
    nr_neighboring_cell->is_candidate = true;
    LOG_D(NR_PHY,
          "Found neighbor cell PCI=%d (pss peak pos =%d, pss_peak=%d dB, pss_avg=%d dB)\n",
          search_params.sss_res.nid_cell,
          search_params.pss_res.pos,
          search_params.pss_res.peak,
          search_params.pss_res.avg);

    // Update search window
    track_neighbor(frame_parms, neighboring_cell_info, search_params.pss_res.pos, proc->nr_slot_rx);
  }

  return cell_detected;
}

static bool validate_known_pci(NR_DL_FRAME_PARMS *frame_parms,
                               fapi_nr_neighboring_cell_t *nr_neighboring_cell,
                               neighboring_cell_info_t *neighboring_cell_info,
                               c16_t **rxdata,
                               c16_t rxdataF[][frame_parms->nb_antennas_rx][frame_parms->ofdm_symbol_size],
                               c16_t pssTime[][frame_parms->ofdm_symbol_size],
                               int slot,
                               int size)
{
  int known_pci = nr_neighboring_cell->Nid_cell;

  const int start = neighboring_cell_info->pss_search_start;
  const int length = min(neighboring_cell_info->pss_search_length, size - start);
  if (length <= frame_parms->ofdm_symbol_size)
    return false;
  c16_t *rx[frame_parms->nb_antennas_rx];
  for (int i = 0; i < frame_parms->nb_antennas_rx; i++)
    rx[i] = rxdata[i] + neighboring_cell_info->pss_search_start;

  pss_search_t p_pss = (pss_search_t){.rxdata = rx,
                                      .nb_antennas_rx = frame_parms->nb_antennas_rx,
                                      .rxdata_length = length,
                                      .ofdm_symbol_size = frame_parms->ofdm_symbol_size,
                                      .nb_prefix_samples = 0,
                                      .subcarrier_spacing = frame_parms->subcarrier_spacing,
                                      .fo_flag = false,
                                      .target_Nid_cell = known_pci,
                                      .pssTime = (c16_t *)pssTime};
  nr_pss_info_t pss_info = pss_search_time_nr(&p_pss);
  pss_detection_result_t pss_res = pss_info.pss_elem_info[0];

  if (!pss_res.success) {
    LOG_D(NR_PHY,
          "PSS validation failed for PCI=%d (slot=%d, search window: start=%d, length=%d, peak=%d dB, avg=%d dB), consec_fail=%d\n",
          known_pci,
          slot,
          neighboring_cell_info->pss_search_start,
          length,
          pss_res.peak,
          pss_res.avg,
          neighboring_cell_info->consec_fail);
    return false;
  }

  int ssb_time_offset = neighboring_cell_info->pss_search_start + pss_res.pos - frame_parms->nb_prefix_samples;
  if (ssb_time_offset < 0 || ssb_time_offset + 3 * (frame_parms->ofdm_symbol_size + frame_parms->nb_prefix_samples) > size)
    return false;

  __attribute__((aligned(32))) c16_t rxdataF_tmp[frame_parms->nb_antennas_rx][frame_parms->samples_per_slot_wCP];
  uint8_t sss_symbol = SSS_SYMBOL_NB - PSS_SYMBOL_NB;
  nr_slot_fep(NULL, frame_parms, 0, 0, 0, rxdataF_tmp, link_type_dl, ssb_time_offset, (c16_t **)rxdata);
  nr_slot_fep(NULL, frame_parms, 0, 0, sss_symbol, rxdataF_tmp, link_type_dl, ssb_time_offset, (c16_t **)rxdata);
  /* TODO: Once symbol based PDSCH proc is implemented, nr_slot_fep() will use
  the new rxdataF buffer format so the following memcpy can be removed. */
  for (int aarx = 0; aarx < frame_parms->nb_antennas_rx; aarx++) {
    memcpy(rxdataF[0][aarx], &rxdataF_tmp[aarx][0], sizeof(c16_t) * frame_parms->ofdm_symbol_size);
    memcpy(rxdataF[sss_symbol][aarx],
           &rxdataF_tmp[aarx][sss_symbol * frame_parms->ofdm_symbol_size],
           sizeof(c16_t) * frame_parms->ofdm_symbol_size);
  }

  nr_sss_params_t params = {.nb_antennas_rx = frame_parms->nb_antennas_rx,
                            .ofdm_symbol_size = frame_parms->ofdm_symbol_size,
                            .ssb_start_subcarrier = frame_parms->ssb_start_subcarrier};
  // A mean power that rounds to zero has no finite level in dBm.
  const uint32_t power = nr_sss_rsrp(&params, known_pci, rxdataF);
  if (!power)
    return false;
  neighboring_cell_info->ssb_rsrp = power;

  nr_neighboring_cell->is_candidate = false;
  neighboring_cell_info->consec_fail = 0;
  neighboring_cell_info->valid_meas = true;
  if (neighboring_cell_info->assisted)
    LOG_D(NR_PHY,
          "SIB19 measured PCI %d, PSS at sample %d of a %d-sample search\n",
          known_pci,
          pss_res.pos,
          length - frame_parms->ofdm_symbol_size);
  else
    track_neighbor(frame_parms, neighboring_cell_info, ssb_time_offset + frame_parms->nb_prefix_samples, slot);

  return true;
}

static void handle_blind_search(fapi_nr_neighboring_cell_t *nr_neighboring_cell, uint32_t ssb_freq)
{
  bool found = false;
  for (int n = 0; n < NUMBER_OF_NEIGHBORING_CELLS_MAX; n++) {
    fapi_nr_neighboring_cell_t *cell = &nr_neighboring_cell[n];
    if (found && cell->active == 1 && cell->ssb_freq == ssb_freq && cell->Nid_cell == (uint16_t)-1) {
      cell->active = 0;
      cell->ssb_freq = 0;
    }
    if (cell->active == 1 && cell->ssb_freq == ssb_freq && cell->Nid_cell == (uint16_t)-1) {
      found = true;
    }
  }

  if (found)
    return;

  for (int n = 0; n < NUMBER_OF_NEIGHBORING_CELLS_MAX; n++) {
    fapi_nr_neighboring_cell_t *cell = &nr_neighboring_cell[n];
    if (cell->active == 0) {
      cell->active = true;
      cell->ssb_freq = ssb_freq;
      cell->Nid_cell = -1;
      cell->Nid_cell_was_configured = false;
      return;
    }
  }
}

static int64_t measurement_slot(const UE_nr_rxtx_proc_t *proc, const NR_DL_FRAME_PARMS *fp)
{
  return ((int64_t)proc->hfn_rx * MAX_FRAME_NUMBER + proc->frame_rx) * fp->slots_per_frame + proc->nr_slot_rx;
}

static void search_new_neighboring_cell(UE_nr_rxtx_proc_t *proc, PHY_VARS_NR_UE *ue, c16_t **rxdata, uint32_t rxdata_size)
{
  // Generate PSS time-domain sequences once for all neighbor cells
  NR_DL_FRAME_PARMS *frame_parms = &ue->frame_parms;
  __attribute__((aligned(32))) c16_t pssTime[NUMBER_PSS_SEQUENCE][frame_parms->ofdm_symbol_size];
  for (int nid2_idx = 0; nid2_idx < NUMBER_PSS_SEQUENCE; nid2_idx++) {
    generate_pss_nr_time(frame_parms->ofdm_symbol_size,
                         frame_parms->first_carrier_offset,
                         nid2_idx,
                         frame_parms->ssb_start_subcarrier,
                         pssTime[nid2_idx]);
  }

  // Build list of already discovered PCIs (serving cell + neighbor cells) for exclusion during blind search
  uint16_t exclude_nid_cells[NUMBER_OF_NEIGHBORING_CELLS_MAX + 1];
  exclude_nid_cells[0] = frame_parms->Nid_cell;
  int num_exclude_nid_cells = 1;
  for (int i = 0; i < NUMBER_OF_NEIGHBORING_CELLS_MAX; i++) {
    fapi_nr_neighboring_cell_t *cell = &ue->nrUE_config.meas_config.nr_neighboring_cell[i];
    if (cell->active && cell->Nid_cell != (uint16_t)-1 && cell->Nid_cell != frame_parms->Nid_cell) {
      exclude_nid_cells[num_exclude_nid_cells++] = cell->Nid_cell;
    }
  }

  const uint32_t rxdataF_sz = frame_parms->ofdm_symbol_size;
  __attribute__((aligned(32))) c16_t rxdataF[NR_N_SYMBOLS_SSB][frame_parms->nb_antennas_rx][rxdataF_sz];

  for (int cell_idx = 0; cell_idx < NUMBER_OF_NEIGHBORING_CELLS_MAX; cell_idx++) {
    fapi_nr_neighboring_cell_t *neighbor_cell = &ue->nrUE_config.meas_config.nr_neighboring_cell[cell_idx];
    if (neighbor_cell->active == 0 || neighbor_cell->Nid_cell != (uint16_t)-1) {
      continue;
    }

    neighboring_cell_info_t *neighboring_cell_info = &ue->measurements.neighboring_cell_info[cell_idx];

    bool neighbor_found = search_neighboring_cell(proc,
                                                  frame_parms,
                                                  neighbor_cell,
                                                  neighboring_cell_info,
                                                  rxdata,
                                                  rxdata_size,
                                                  rxdataF,
                                                  pssTime,
                                                  exclude_nid_cells,
                                                  num_exclude_nid_cells);
    if (neighbor_found) {
      // Confirm on the same SSB phase. The same slot in the next frame may have no SSB.
      neighboring_cell_info->next_meas_slot = measurement_slot(proc, frame_parms);
      // Add it to the exclusion list so that the same cell is not found again during the loop.
      exclude_nid_cells[num_exclude_nid_cells++] = neighbor_cell->Nid_cell;
      // The same frequency may contain other Nid_cells. Since no Nid_cell has been configured,
      // we have to continue searching for other Nid_cells.
      handle_blind_search(ue->nrUE_config.meas_config.nr_neighboring_cell, neighbor_cell->ssb_freq);
    }
  }
}

// SIB19 assists an already configured intra-frequency measurement. There is no
// unambiguous satellite to follow without the PCI or with two matching entries.
static const nr_ntn_neigh_cell_t *find_ntn_neighbor(const PHY_VARS_NR_UE *ue, int pci, int arfcn, int64_t now_ms)
{
  const fapi_nr_ntn_config_t *serving = &ue->nrUE_config.ntn_config;
  const nr_ntn_neigh_config_t *list = &ue->ntn_neigh;
  if (!serving->is_ntn || !serving->has_ephemeris || serving->is_targetcell || list->serving_pci != ue->frame_parms.Nid_cell)
    return NULL;

  const nr_ntn_neigh_cell_t *match = NULL;
  for (int i = 0; i < list->num_cells; ++i) {
    const nr_ntn_neigh_cell_t *cell = &list->cell[i];
    if (cell->pci != pci || (cell->arfcn != -1 && cell->arfcn != arfcn))
      continue;
    if (match)
      return NULL;
    match = cell;
  }
  return match && now_ms < match->valid_until ? match : NULL;
}

typedef struct {
  int start; // relative to the beginning of this slot, can be negative
  int size;
  int radius;
  double freq;
} neighbor_window_t;

// For synchronized cells, use the same SSB occasion at the reference point.
// The difference in one-way delay shifts it at the receiver, even across a frame.
static bool get_ntn_window(const PHY_VARS_NR_UE *ue,
                           const UE_nr_rxtx_proc_t *proc,
                           const nr_ntn_neigh_cell_t *cell,
                           int64_t now,
                           int period_ms,
                           int ssb_symbol,
                           neighbor_window_t *window)
{
  const NR_DL_FRAME_PARMS *fp = &ue->frame_parms;
  int64_t ms = now / fp->slots_per_subframe;
  double t0, f0, t1, f1;
  nr_ntn_dl_prediction(&ue->nrUE_config.ntn_config, ue->position, ms, fp->dl_CarrierFreq, &t0, &f0);
  nr_ntn_dl_prediction(&cell->ntn, ue->position, ms, fp->dl_CarrierFreq, &t1, &f1);
  const double delay_samples = (t1 - t0) * fp->samples_per_subframe;
  const double freq = window->freq + f1 - f0;
  if (!(fabs(delay_samples) <= INT32_MAX) || !isfinite(freq))
    return false;
  const int slot = proc->nr_slot_rx;
  const int ssb_slot = ssb_symbol / fp->symbols_per_slot;
  const int sym = ssb_symbol % fp->symbols_per_slot;
  const int fft = fp->ofdm_symbol_size;
  const int cp = fp->nb_prefix_samples;
  const int64_t period = (int64_t)period_ms * fp->samples_per_subframe;
  const int64_t pss = get_samples_slot_timestamp(fp, ssb_slot) + get_samples_symbol_timestamp(fp, ssb_slot, sym)
                      + get_samples_symbol_duration(fp, ssb_slot, sym, 1) - fft + llround(delay_samples);
  const int64_t origin = (int64_t)proc->frame_rx * fp->samples_per_frame + get_samples_slot_timestamp(fp, slot);

  // Search +/- 10 us about the prediction, in whole PSS steps. Include the
  // prefix before the first possible peak and the SSS after the last one.
  const int radius = ((fp->samples_per_subframe + 100 * PSS_STEP - 1) / (100 * PSS_STEP)) * PSS_STEP;
  const int size = (2 * radius + 3 * (fft + cp) + 7) & ~7;
  const int available = get_samples_per_slot(slot, fp) - (slot == fp->slots_per_frame - 1 ? ue->rx_frame_shift : 0);
  const int64_t last = origin + available - size + cp + radius;
  const int age = ((last - pss) % period + period) % period;
  const int start = available - size - age;
  if (start + size <= -cp || (start < 0 && now == ue->rx_first_slot))
    return false;

  *window = (neighbor_window_t){.start = start, .size = size, .radius = radius, .freq = freq};
  LOG_D(NR_PHY,
        "SIB19 neighbor PCI %d at %d.%d: delay difference %.6f ms, Doppler difference %.2f Hz, correction %.2f Hz\n",
        cell->pci,
        proc->frame_rx,
        slot,
        t1 - t0,
        f1 - f0,
        freq);
  return true;
}

static nr_meas_task_args_t *create_meas_task_args(const UE_nr_rxtx_proc_t *proc,
                                                  PHY_VARS_NR_UE *ue,
                                                  unsigned int mask,
                                                  neighbor_window_t window)
{
  NR_DL_FRAME_PARMS *fp = &ue->frame_parms;
  // Keep the headroom for nr_slot_fep() when the ordinary search ends at the slot boundary.
  const int size =
      window.size ? window.size : fp->samples_per_slot_wCP + NR_N_SYMBOLS_SSB * (fp->ofdm_symbol_size + fp->nb_prefix_samples);
  nr_meas_task_args_t *args = malloc_or_fail(sizeof(*args) + fp->nb_antennas_rx * size * sizeof(c16_t));
  *args = (nr_meas_task_args_t){.proc = *proc,
                                .ue = ue,
                                .nb_ant = fp->nb_antennas_rx,
                                .rxdata_size = size,
                                .cell_mask = mask,
                                .frequency_offset = window.freq,
                                .search_radius = window.radius};
  const int slot = proc->nr_slot_rx;
  const int start = (int)get_samples_slot_timestamp(fp, slot) + window.start;
  const int end = fp->samples_per_frame - (slot == 0 || slot == fp->slots_per_frame - 1 ? ue->rx_frame_shift : 0);
  const int pos = start < 0 ? end + start : start;
  // UE_thread() has read the current slot and the first symbol of the next one.
  // Leave the rest of the ordinary search buffer zero instead of using stale IQ.
  const int next_slot = (slot + 1) % fp->slots_per_frame;
  const int extra = get_samples_symbol_duration(fp, next_slot, 0, 1);
  const int ready = get_samples_slot_timestamp(fp, slot) + get_samples_per_slot(slot, fp) + extra;
  const int first = min(size, (start < 0 ? end : min(end, ready)) - pos);
  const int second = start < 0 ? size - first : next_slot == 0 ? min(size - first, extra) : 0;
  for (int i = 0; i < fp->nb_antennas_rx; i++) {
    c16_t *dst = args->rxdata_ant + i * size;
    memcpy(dst, ue->common_vars.rxdata[i] + pos, first * sizeof(c16_t));
    memcpy(dst + first, ue->common_vars.rxdata[i], second * sizeof(c16_t));
    memset(dst + first + second, 0, (size - first - second) * sizeof(c16_t));
  }
  return args;
}

// Return the working list to the slot thread only after the worker has released it.
// A configuration received in the meantime must not inherit another cell's RSRP.
static void finish_neighbor_measurements(PHY_VARS_NR_UE *ue, const UE_nr_rxtx_proc_t *proc, uint32_t arfcn, int64_t ms)
{
  PHY_NR_MEASUREMENTS *m = &ue->measurements;
  m->reports.gnb_id = proc->gNB_id;
  for (int i = 0; i < NUMBER_OF_NEIGHBORING_CELLS_MAX; ++i) {
    fapi_nr_neighboring_cell_t *old = &ue->nrUE_config.meas_config.nr_neighboring_cell[i];
    neighboring_cell_info_t *info = &m->neighboring_cell_info[i];
    if (m->replace_cells) {
      const fapi_nr_neighboring_cell_t *cell = &m->new_cells.nr_neighboring_cell[i];
      if (!cell->active || old->Nid_cell != cell->Nid_cell || old->ssb_freq != cell->ssb_freq) {
        if (info->valid_meas)
          queue_neighbor_report(m, old->Nid_cell, INT_MAX);
        *info = (neighboring_cell_info_t){0};
        m->result[i].ready = false;
      }
    }
    if (m->result[i].ready) {
      if (!info->assisted || m->result[i].rsrp == INT_MAX
          || (!m->discard_measurements && find_ntn_neighbor(ue, m->result[i].pci, arfcn, ms)))
        queue_neighbor_report(m, m->result[i].pci, m->result[i].rsrp);
      m->result[i].ready = false;
    }
  }
  if (m->replace_cells) {
    ue->nrUE_config.meas_config = m->new_cells;
    m->replace_cells = false;
  }
  m->discard_measurements = false;
}

void nr_ue_schedule_neighbor_measurements(PHY_VARS_NR_UE *ue, const UE_nr_rxtx_proc_t *proc, uint32_t arfcn)
{
  PHY_NR_MEASUREMENTS *m = &ue->measurements;
  if (ue->synch_request.received_synch_request || m->meas_request_pending || m->search_new_cells_pending)
    return;

  NR_DL_FRAME_PARMS *fp = &ue->frame_parms;
  const int slot = proc->nr_slot_rx;
  const int64_t now = measurement_slot(proc, fp);
  const int64_t ms = now / fp->slots_per_subframe;
  const int period_ms = 5 << (ue->received_config_request ? ue->nrUE_config.ssb_table.ssb_period : 2);
  const int period_slots = period_ms * fp->slots_per_subframe;
  const int ssb_symbol = nr_get_ssb_start_symbol(fp, fp->ssb_index);
  const int ssb_slot = ssb_symbol / fp->symbols_per_slot;

  finish_neighbor_measurements(ue, proc, arfcn, ms);
  const int count = NUMBER_OF_NEIGHBORING_CELLS_MAX;
  unsigned int mask = 0;
  int selected = -1;
  bool blind = false;
  // With continuous compensation rxdata still contains the serving frequency
  // error. A retuned radio has already removed it. Correct only the private copy.
  neighbor_window_t window = {.freq = ue->cont_fo_comp ? ue->freq_offset + ue->dl_Doppler_shift : 0};
  neighbor_window_t assisted_window = window;
  bool prefer_ordinary = false;
  // Give the ordinary batch one turn alongside each assisted neighbour.
  for (int n = 0; n <= count; ++n) {
    const int i = (m->next_cell + n) % (count + 1);
    if (i == count) {
      prefer_ordinary = selected < 0;
      continue;
    }
    const fapi_nr_neighboring_cell_t *cell = &ue->nrUE_config.meas_config.nr_neighboring_cell[i];
    if (!cell->active || (cell->ssb_freq && cell->ssb_freq != arfcn) || cell->Nid_cell == fp->Nid_cell)
      continue;
    if (cell->Nid_cell == (uint16_t)-1) {
      blind = true;
      continue;
    }

    neighboring_cell_info_t *info = &m->neighboring_cell_info[i];
    const nr_ntn_neigh_cell_t *sat = cell->Nid_cell_was_configured ? find_ntn_neighbor(ue, cell->Nid_cell, arfcn, ms) : NULL;
    if (info->assisted != (sat != NULL)) {
      if (info->valid_meas)
        queue_neighbor_report(m, cell->Nid_cell, INT_MAX);
      *info = (neighboring_cell_info_t){.assisted = sat != NULL};
    }

    if (now < info->next_meas_slot)
      continue;
    if (sat) {
      if (selected < 0 && get_ntn_window(ue, proc, sat, now, period_ms, ssb_symbol, &assisted_window))
        selected = i;
    } else if (info->valid_meas || cell->is_candidate) {
      if ((now - info->next_meas_slot) % period_slots == 0)
        mask |= 1U << i;
    } else if (info->next_meas_slot || now % period_slots == ssb_slot % period_slots) {
      // Start on the serving SSB occasion. On a miss, advance through the DL slots
      // instead of sampling exactly the same empty slot every 200 ms.
      mask |= 1U << i;
    }
  }

  if (!ue->disable_blind_search && blind && proc->frame_rx % 256 == 0) {
    if (slot == 0 && m->last_blind_slot == m->last_slot)
      m->last_blind_slot = -1;
    if (slot >= CIRCULAR_INC(m->last_blind_slot, 1, fp->slots_per_frame)) {
      m->search_new_cells_pending = true;
      m->last_blind_slot = slot;
      nr_meas_task_args_t *args = create_meas_task_args(proc, ue, 0, window);
      m->last_slot = slot;
      pushTpool(&get_nrUE_params()->Tpool, (task_t){.func = nr_ue_search_new_neighboring_cell, .args = args});
      return;
    }
  }
  if (selected >= 0 && (!mask || !prefer_ordinary)) {
    mask = 1U << selected;
    m->next_cell = selected + 1;
    window = assisted_window;
  } else if (mask) {
    m->next_cell = 0;
  }
  if (mask) {
    // Preserve the phase of the SSB when the measurement interval is not a multiple of its period.
    const int interval = NR_UE_MEAS_PERIOD_MS * fp->slots_per_subframe;
    for (int i = 0; i < count; ++i)
      if (mask & (1U << i))
        m->neighboring_cell_info[i].next_meas_slot = now + ((interval + period_slots - 1) / period_slots) * period_slots;
    m->meas_request_pending = true;
    nr_meas_task_args_t *args = create_meas_task_args(proc, ue, mask, window);
    pushTpool(&get_nrUE_params()->Tpool, (task_t){.func = nr_ue_meas_neighboring_cell, .args = args});
  } else if (m->reports.count) {
    m->meas_request_pending = true;
    pushTpool(&get_nrUE_params()->Tpool, (task_t){.func = report_neighbor_cells, .args = ue});
  }
  m->last_slot = slot;
}

static void do_neighboring_cell_measurements(nr_meas_task_args_t *args, c16_t **rxdata)
{
  PHY_VARS_NR_UE *ue = args->ue;
  const UE_nr_rxtx_proc_t *proc = &args->proc;
  PHY_NR_MEASUREMENTS *m = &ue->measurements;
  // Generate PSS time-domain sequences once for all neighbor cells
  NR_DL_FRAME_PARMS *frame_parms = &ue->frame_parms;
  __attribute__((aligned(32))) c16_t pssTime[NUMBER_PSS_SEQUENCE][frame_parms->ofdm_symbol_size];
  for (int nid2_idx = 0; nid2_idx < NUMBER_PSS_SEQUENCE; nid2_idx++) {
    generate_pss_nr_time(frame_parms->ofdm_symbol_size,
                         frame_parms->first_carrier_offset,
                         nid2_idx,
                         frame_parms->ssb_start_subcarrier,
                         pssTime[nid2_idx]);
  }

  const uint32_t rxdataF_sz = frame_parms->ofdm_symbol_size;
  __attribute__((aligned(32))) c16_t rxdataF[NR_N_SYMBOLS_SSB][frame_parms->nb_antennas_rx][rxdataF_sz];

  for (int cell_idx = 0; cell_idx < NUMBER_OF_NEIGHBORING_CELLS_MAX; cell_idx++) {
    if (!(args->cell_mask & (1U << cell_idx)))
      continue;
    fapi_nr_neighboring_cell_t *neighbor_cell = &ue->nrUE_config.meas_config.nr_neighboring_cell[cell_idx];
    neighboring_cell_info_t *neighboring_cell_info = &m->neighboring_cell_info[cell_idx];
    if (args->search_radius) {
      neighboring_cell_info->pss_search_start = frame_parms->nb_prefix_samples;
      neighboring_cell_info->pss_search_length = frame_parms->ofdm_symbol_size + 2 * args->search_radius;
    } else if (neighboring_cell_info->pss_search_length == 0) {
      neighboring_cell_info->pss_search_length = frame_parms->samples_per_slot_wCP + frame_parms->ofdm_symbol_size;
      neighboring_cell_info->ssb_slot = -1;
    }

    m->result[cell_idx].pci = neighbor_cell->Nid_cell;
    if (!validate_known_pci(frame_parms,
                            neighbor_cell,
                            neighboring_cell_info,
                            rxdata,
                            rxdataF,
                            pssTime,
                            proc->nr_slot_rx,
                            args->rxdata_size)) {
      LOG_D(NR_PHY, "Known PCI validation failed for PCI=%d at %d.%d\n", neighbor_cell->Nid_cell, proc->frame_rx, proc->nr_slot_rx);
      if (!neighboring_cell_info->valid_meas && !neighbor_cell->is_candidate && !args->search_radius)
        neighboring_cell_info->next_meas_slot++;
      // An unconfirmed blind-search candidate must also expire after repeated failures.
      if ((neighboring_cell_info->valid_meas || neighbor_cell->is_candidate)
          && ++neighboring_cell_info->consec_fail >= NEIGHBOR_CELL_MAX_CONSECUTIVE_FAILURES) {
        if (neighbor_cell->is_candidate) {
          LOG_D(NR_PHY, "Neighbor cell confirmation failed for candidate with PCI=%d\n", neighbor_cell->Nid_cell);
        } else {
          LOG_D(NR_PHY, "Max consecutive failures reached for PCI=%d, resetting to full search\n", neighbor_cell->Nid_cell);
          m->result[cell_idx].ready = true;
          m->result[cell_idx].rsrp = INT_MAX;
        }
        reset_neighboring_cell_info(neighbor_cell,
                                    neighboring_cell_info,
                                    frame_parms->samples_per_slot_wCP + frame_parms->ofdm_symbol_size);
      }
      continue;
    }

    neighboring_cell_info->ssb_rsrp_dBm =
        10 * log10(neighboring_cell_info->ssb_rsrp) + 30 - SQ15_SQUARED_NORM_FACTOR_DB
        - ((int)openair0_cfg_g[ue->rf_map.card].rx_gain[0] - (int)openair0_cfg_g[ue->rf_map.card].rx_gain_offset[0])
        - dB_fixed(ue->frame_parms.ofdm_symbol_size);

    m->result[cell_idx].ready = true;
    m->result[cell_idx].rsrp = neighboring_cell_info->ssb_rsrp_dBm;
  }
}

static void prepare_neighbor_samples(nr_meas_task_args_t *args, c16_t **rx)
{
  for (int i = 0; i < args->nb_ant; i++) {
    rx[i] = args->rxdata_ant + i * args->rxdata_size;
    if (args->frequency_offset != 0)
      nr_fo_compensation(args->frequency_offset, args->ue->frame_parms.samples_per_subframe, 0, rx[i], rx[i], args->rxdata_size);
  }
}

void nr_ue_meas_neighboring_cell(void *arg)
{
  nr_meas_task_args_t *args = arg;
  publish_neighbor_reports(args->ue);
  c16_t *rx[args->nb_ant];
  prepare_neighbor_samples(args, rx);
  do_neighboring_cell_measurements(args, rx);

  args->ue->measurements.meas_request_pending = false;
  free(args);
}

void nr_ue_search_new_neighboring_cell(void *arg)
{
  nr_meas_task_args_t *args = arg;
  publish_neighbor_reports(args->ue);
  c16_t *rx[args->nb_ant];
  prepare_neighbor_samples(args, rx);
  search_new_neighboring_cell(&args->proc, args->ue, rx, args->rxdata_size);

  args->ue->measurements.search_new_cells_pending = false;
  free(args);
}

// This function computes the received noise power
// Measurement units:
// - psd_awgn (AWGN power spectral density):     dBm/Hz
void nr_ue_rrc_measurements(PHY_VARS_NR_UE *ue,
                            const UE_nr_rxtx_proc_t *proc,
                            const c16_t rxdataF[ue->frame_parms.nb_antennas_rx][ue->frame_parms.ofdm_symbol_size])
{
  int slot = proc->nr_slot_rx;
  const int16_t *rxF_sss;
  const uint8_t k_left = 48;
  const uint8_t k_right = 183;
  const uint8_t k_length = 8;
  unsigned int ssb_offset = ue->frame_parms.ssb_start_subcarrier;
  double rx_gain = openair0_cfg_g[ue->rf_map.card].rx_gain[0];
  double rx_gain_offset = openair0_cfg_g[ue->rf_map.card].rx_gain_offset[0];

  ue->measurements.n0_power_tot = 0;

  LOG_D(PHY, "In %s doing measurements for ssb_offset %d \n", __FUNCTION__, ssb_offset);

  for (int aarx = 0; aarx < ue->frame_parms.nb_antennas_rx; aarx++) {
    uint32_t n0_power = 0;
    rxF_sss = (int16_t *)rxdataF[aarx];

    //-ve spectrum from SSS
    for (int k = k_left; k < k_left + k_length; k++) {
      int re = ssb_offset + k;

      #ifdef DEBUG_MEAS_RRC
      LOG_I(PHY, "In %s -rxF_sss %d %d\n", __FUNCTION__, rxF_sss[re*2], rxF_sss[re*2 + 1]);
      #endif

      n0_power += (((int32_t)rxF_sss[re * 2] * rxF_sss[re * 2]) + ((int32_t)rxF_sss[re * 2 + 1] * rxF_sss[re * 2 + 1]));
    }

    //+ve spectrum from SSS
    for (int k = k_right; k < k_right + k_length; k++) {
      int re = ssb_offset + k;

      #ifdef DEBUG_MEAS_RRC
      LOG_I(PHY, "In %s +rxF_sss %d %d\n", __FUNCTION__, rxF_sss[re*2], rxF_sss[re*2 + 1]);
      #endif

      n0_power += (((int32_t)rxF_sss[re * 2]*rxF_sss[re * 2]) + ((int32_t)rxF_sss[re * 2 + 1] * rxF_sss[re * 2 + 1]));
    }

    n0_power /= 2 * k_length;
    ue->measurements.n0_power_tot += n0_power;
  }

  ue->measurements.n0_power_tot_dB = dB_fixed(ue->measurements.n0_power_tot);
  // average the noise here, at each SSB where it is measured: averaged on PDSCH receptions only, it stayed stale for
  // the SSB SINR of a UE without DL data
  if (ue->measurements.n0_power_avg == 0)
    ue->measurements.n0_power_avg = ue->measurements.n0_power_tot;
  else
    ue->measurements.n0_power_avg = (int)((K1_N0 * ue->measurements.n0_power_avg + K2_N0 * ue->measurements.n0_power_tot + 512) >> 10);
  ue->measurements.n0_power_avg_dB = dB_fixed(ue->measurements.n0_power_avg);

  #ifdef DEBUG_MEAS_RRC
  const int psd_awgn = -174;
  const int scs = 15000 * (1 << ue->frame_parms.numerology_index);
  const int nf_usrp = ue->measurements.n0_power_tot_dB + 3 + 30 - ((int)rx_gain - (int)rx_gain_offset) - SQ15_SQUARED_NORM_FACTOR_DB - (psd_awgn + dB_fixed(scs) + dB_fixed(ue->frame_parms.ofdm_symbol_size));
  LOG_D(PHY, "In [%s][slot:%d] NF USRP %d dB\n", __FUNCTION__, slot, nf_usrp);
  #endif

  LOG_D(PHY,
        "In [%s][slot:%d] Noise Level %d (digital level %d dB, noise power spectral density %f dBm/RE)\n",
        __FUNCTION__,
        slot,
        ue->measurements.n0_power_tot,
        ue->measurements.n0_power_tot_dB,
        ue->measurements.n0_power_tot_dB + 30 - SQ15_SQUARED_NORM_FACTOR_DB - dB_fixed(ue->frame_parms.ofdm_symbol_size)
            - ((int)rx_gain - (int)rx_gain_offset));
}

// This function implements:
// - PSBCH RSRP calculations according to 38.215 section 5.1.22 Release 16
// - PSBCH DMRS used for calculations
// - TBD: SSS REs for calculation.
// Measurement units:
// - RSRP:    W (dBW)
// returns RXgain to be adjusted based on target rx power (50db) - received digital power in db/RE
int nr_sl_psbch_rsrp_measurements(PHY_VARS_NR_UE *ue,
                                  sl_nr_ue_phy_params_t *sl_phy_params,
                                  const NR_DL_FRAME_PARMS *fp,
                                  const int symbol,
                                  const c16_t rxdataF[][fp->ofdm_symbol_size],
                                  bool use_SSS)
{
  SL_NR_UE_PSBCH_t *psbch_rx = &sl_phy_params->psbch;
  uint8_t maxsym = (fp->Ncp) ? SL_NR_NUM_SYMBOLS_SSB_EXT_CP : SL_NR_NUM_SYMBOLS_SSB_NORMAL_CP;
  uint8_t numsym = (fp->Ncp) ? 8 : 10;
  uint32_t re_offset = fp->ssb_start_subcarrier;
  uint32_t rsrp = 0, num_re = 0;

  LOG_D(PHY, "PSBCH RSRP MEAS: numsym:%d, re_offset:%d\n", numsym, re_offset);

  for (int aarx = 0; aarx < fp->nb_antennas_rx; aarx++) {
    // Calculate PSBCH RSRP based from DMRS REs
    const struct complex16 *rxF = rxdataF[aarx];

    for (int re = 0; re < SL_NR_NUM_PSBCH_RE_IN_ONE_SYMBOL; re++) {
      if (re % 4 == 0) { // DMRS RE
        rsrp += c16amp2(rxF[re_offset + re]);
        num_re++;
      }
    }
  }

  if (use_SSS) {
    // TBD...
    // UE can decide between using only PSBCH DMRS or PSBCH DMRS and SSS for PSBCH RSRP computation.
    // If needed this can be implemented. Reference Spec 38.215
  }

  // Reset values
  if (symbol == 0) {
    psbch_rx->rsrp_dB_per_RE = 0;
    psbch_rx->rsrp_dBm_per_RE = 0;
    psbch_rx->rsrp_sum = 0;
    psbch_rx->rsrp_re_sum = 0;
  }
  // Sum uptill symbol
  psbch_rx->rsrp_sum += rsrp;
  psbch_rx->rsrp_re_sum += num_re;

  int adjust_rxgain = 0;
  // Average of all REs in slot
  if (symbol == maxsym - 1) {
    psbch_rx->rsrp_dB_per_RE = 10 * log10(psbch_rx->rsrp_sum / psbch_rx->rsrp_re_sum);
    psbch_rx->rsrp_dBm_per_RE =
        psbch_rx->rsrp_dB_per_RE + 30 - SQ15_SQUARED_NORM_FACTOR_DB
        - ((int)openair0_cfg_g[ue->rf_map.card].rx_gain[0] - (int)openair0_cfg_g[ue->rf_map.card].rx_gain_offset[0])
        - dB_fixed(fp->ofdm_symbol_size);
    adjust_rxgain = TARGET_RX_POWER - psbch_rx->rsrp_dB_per_RE;
    LOG_D(PHY,
          "PSBCH RSRP (DMRS REs): numREs:%d RSRP :%d dB/RE ,RSRP:%d dBm/RE, adjust_rxgain:%d dB\n",
          psbch_rx->rsrp_re_sum,
          psbch_rx->rsrp_dB_per_RE,
          psbch_rx->rsrp_dBm_per_RE,
          adjust_rxgain);
  }

  return adjust_rxgain;
}
