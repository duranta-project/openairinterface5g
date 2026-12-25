/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "PHY/NR_REFSIG/nr_refsig.h"
#include "SCHED_NR_UE/defs.h"
#include "nr_phy_common_csi_rs.h"
#include "radio/COMMON/common_lib.h"

openair0_config_t openair0_cfg_g[MAX_CARDS];
static int measurement_count;
static int indication_count;
static int correction_count;
static int last_cfo;
static fapi_nr_l1_measurements_t last_measurement;

void nr_fill_rx_indication(fapi_nr_rx_indication_t *rx_ind,
                           uint8_t pdu_type,
                           PHY_VARS_NR_UE *ue,
                           int cw_idx,
                           int harq_pid,
                           NR_UE_DLSCH_t *dlsch,
                           const UE_nr_rxtx_proc_t *proc,
                           void *typeSpecific)
{
  DevAssert(pdu_type == FAPI_NR_MEAS_IND);
  measurement_count++;
  last_measurement = *(const fapi_nr_l1_measurements_t *)typeSpecific;
  rx_ind->number_pdus = 1;
}

static int receive_indication(nr_downlink_indication_t *indication)
{
  DevAssert(indication->rx_ind->number_pdus == 1);
  indication_count++;
  return 0;
}

void trs_freq_correction(PHY_VARS_NR_UE *ue, int cfo)
{
  correction_count++;
  last_cfo = cfo;
}

typedef struct {
  const char *name;
  uint16_t start_rb;
  uint16_t nr_of_rbs;
  uint8_t row;
  uint8_t density;
  uint8_t measurements;
  bool tracking;
  bool expected_success;
  bool use_csi_im;
} csi_rs_test_case_t;

static int check_resource(const csi_rs_test_case_t *test)
{
  enum { carrier_n_rb = 64, fft_size = 1024, symbols_per_slot = 14, samples_per_slot = symbols_per_slot * fft_size };
  PHY_VARS_NR_UE *ue = calloc(1, sizeof(*ue));
  DevAssert(ue != NULL);
  nr_ue_if_module_t interface = {.dl_indication = receive_indication};
  ue->if_inst = &interface;
  ue->frame_parms.nb_antennas_rx = 1;
  ue->frame_parms.N_RB_DL = carrier_n_rb;
  ue->frame_parms.ofdm_symbol_size = fft_size;
  ue->frame_parms.symbols_per_slot = symbols_per_slot;
  ue->frame_parms.samples_per_slot_wCP = samples_per_slot;
  ue->frame_parms.samples_per_frame = 10 * samples_per_slot;

  ue->measurements.n0_power_avg = 12500;
  nr_csi_info_t csi_info = {
      .csi_im_meas_computed = test->use_csi_im,
      .interference_plus_noise_power = 17,
  };
  ue->nr_csi_info = &csi_info;
  c16_t rxdataF[1][samples_per_slot];
  for (int i = 0; i < samples_per_slot; i++)
    rxdataF[0][i] = (c16_t){100, (i & 1) ? 50 : -50};
  c16_t trs_estimates[1][1][fft_size];
  memset(trs_estimates, 0x5a, sizeof(trs_estimates));
  c16_t original_estimates[1][1][fft_size];
  memcpy(original_estimates, trs_estimates, sizeof(trs_estimates));

  fapi_nr_dl_config_csirs_pdu_rel15_t pdu = {
      .start_rb = test->start_rb,
      .nr_of_rbs = test->nr_of_rbs,
      .csi_type = test->tracking ? 0 : 1,
      .row = test->row,
      .freq_domain = 1,
      .symb_l0 = 4,
      .freq_density = test->density,
      .power_control_offset = 8,
      .power_control_offset_ss = 1,
      .measurement_bitmap = test->measurements,
      .ri_restriction = 1,
  };
  if (test->tracking && test->expected_success) {
    c16_t *ports[] = {rxdataF[0]};
    for (int l = 4; l <= 8; l += 4) {
      const csi_mapping_parms_t mapping = get_csi_mapping_parms(1, 1, l, 0);
      nr_generate_csi_rs(&ue->frame_parms, &mapping, AMP, 0, 3, pdu.start_rb, pdu.nr_of_rbs, 0, 1, 0, ports, 0);
    }
    // A quarter turn on the second symbol makes the CFO sign observable in either resource order.
    for (int k = 8 * fft_size; k < 9 * fft_size; ++k)
      rxdataF[0][k] = (c16_t){-rxdataF[0][k].i, rxdataF[0][k].r};
  }
  const UE_nr_rxtx_proc_t proc = {0};
  measurement_count = 0;
  indication_count = 0;
  correction_count = 0;
  memset(&last_measurement, 0xff, sizeof(last_measurement));
  nr_ue_trs_state_t trs = {0};
  const bool measured = nr_ue_csi_rs_procedures(ue, &proc, rxdataF, &pdu, trs_estimates, &trs);
  const int expected_reports = test->expected_success && !test->tracking;
  const int reports = indication_count;
  bool failed = measured != test->expected_success || measurement_count != expected_reports || reports != expected_reports;
  failed |= correction_count != 0;
  if (expected_reports) {
    // 12500 in Q30, normalized by a 1024-point FFT, is about -49.4 dBm at zero RX gain.
    failed |= last_measurement.meas_type != NFAPI_NR_CSI_MEAS || last_measurement.rsrp_dBm < -50 || last_measurement.rsrp_dBm > -48;
    // One row-2 RE leaves no noise samples. SSB power matches the signal (0 dB), CSI-IM power is much lower.
    if (test->row == 2 && test->nr_of_rbs == 1 && (test->measurements & (1 << 4)))
      failed |= last_measurement.cqi != (test->use_csi_im ? 15 : 3);
  }
  if (!test->expected_success)
    failed |= memcmp(trs_estimates, original_estimates, sizeof(trs_estimates)) != 0;
  else if (test->tracking)
    failed |= memcmp(trs_estimates, original_estimates, sizeof(trs_estimates)) == 0;

  if (test->tracking) {
    fapi_nr_dl_config_csirs_pdu_rel15_t second = pdu;
    second.nr_of_rbs = 20;
    second.row = 1;
    second.freq_density = 3;
    second.symb_l0 = 8;
    second.last_trs_slot = true;
    // A valid second resource cannot compensate for a failed first estimate.
    failed |= nr_ue_csi_rs_procedures(ue, &proc, rxdataF, &second, trs_estimates, &trs) != test->expected_success;
    failed |= correction_count != test->expected_success || measurement_count != 0 || indication_count != 0;

    if (test->expected_success) {
      const int forward_cfo = last_cfo;
      // A preceding non-tracking CSI-RS must not change the first TRS estimate.
      correction_count = 0;
      fapi_nr_dl_config_csirs_pdu_rel15_t regular = pdu;
      regular.csi_type = 1;
      regular.measurement_bitmap = 1;
      regular.symb_l0 = 2;
      nr_ue_trs_state_t mixed = {0};
      failed |= !nr_ue_csi_rs_procedures(ue, &proc, rxdataF, &regular, original_estimates, &mixed);
      failed |= !nr_ue_csi_rs_procedures(ue, &proc, rxdataF, &pdu, original_estimates, &mixed);
      failed |= memcmp(trs_estimates, original_estimates, sizeof(trs_estimates)) != 0;
      failed |= measurement_count != 1 || indication_count != 1 || correction_count != 0;

      // Reversing the resource order must preserve the sign of the frequency correction.
      nr_ue_trs_state_t reversed = {0};
      failed |= !nr_ue_csi_rs_procedures(ue, &proc, rxdataF, &second, trs_estimates, &reversed);
      failed |= correction_count != 0;
      failed |= !nr_ue_csi_rs_procedures(ue, &proc, rxdataF, &pdu, trs_estimates, &reversed);
      failed |= correction_count != 1 || forward_cfo <= 0 || last_cfo != forward_cfo;

      correction_count = 0;
      nr_ue_trs_state_t duplicate = {0};
      failed |= !nr_ue_csi_rs_procedures(ue, &proc, rxdataF, &pdu, trs_estimates, &duplicate);
      failed |= nr_ue_csi_rs_procedures(ue, &proc, rxdataF, &pdu, trs_estimates, &duplicate);
      failed |= correction_count != 0;
    }
  }
  printf("%s: %s, measured=%d, reports=%d, CQI=%d\n",
         failed ? "FAIL" : "PASS", test->name, measured, reports, reports ? last_measurement.cqi : -1);
  free(ue);
  return failed;
}

int main(int argc, char **argv)
{
  const csi_rs_test_case_t tests[] = {
      {"20-RB RSRP", 0, 20, 2, 2, 1, false, true, false},
      {"20-RB channel estimation", 0, 20, 2, 2, 26, false, true, false},
      {"21-RB effective bandwidth", 0, 21, 2, 2, 1, false, true, false},
      {"20-RB nonzero start", 12, 20, 2, 2, 1, false, true, false},
      {"20-RB even density", 0, 20, 2, 0, 1, false, true, false},
      {"20-RB odd density", 0, 20, 2, 1, 1, false, true, false},
      {"21-RB even density channel estimation", 0, 21, 2, 0, 26, false, true, false},
      {"21-RB odd density channel estimation", 0, 21, 2, 1, 26, false, true, false},
      {"52-RB baseline", 0, 52, 2, 2, 1, false, true, false},
      {"one RB with three samples", 0, 1, 1, 3, 1, false, true, false},
      {"empty resource", 0, 0, 2, 2, 1, false, false, false},
      {"one RB with no CSI-RS samples", 0, 1, 2, 1, 1, false, false, false},
      {"one-RB RSRP without noise samples", 0, 1, 2, 2, 1, false, true, false},
      {"one-RB RI/CQI with SSB fallback", 0, 1, 2, 2, 18, false, true, false},
      {"one-RB RI/CQI with CSI-IM noise", 0, 1, 2, 2, 18, false, true, true},
      {"one-RB PMI with SSB fallback", 0, 1, 2, 2, 26, false, true, false},
      {"one-RB PMI with CSI-IM noise", 0, 1, 2, 2, 26, false, true, true},
      {"one-RB even density PMI with CSI-IM noise", 0, 1, 2, 0, 26, false, true, true},
      {"20-RB first tracking estimate", 0, 20, 1, 3, 0, true, true, false},
      {"failed first tracking estimate", 0, 0, 1, 3, 0, true, false, false},
      {"multiport resource marked as tracking", 0, 20, 3, 2, 0, true, false, false},
  };
  if (argc > 2) {
    fprintf(stderr, "Usage: %s [test name]\n", argv[0]);
    return EXIT_FAILURE;
  }
  logInit();
  nr_generate_modulation_table();
  int failures = 0;
  int selected = 0;
  for (size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); i++) {
    if (argc == 2 && strcmp(argv[1], tests[i].name) != 0)
      continue;
    selected++;
    failures += check_resource(&tests[i]);
  }
  logTerm();
  if (selected == 0) {
    fprintf(stderr, "Unknown test: %s\n", argv[1]);
    return EXIT_FAILURE;
  }
  return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
