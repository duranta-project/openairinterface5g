/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 *
 * nr_schedsim: closed-loop functional test of the gNB MAC scheduler.
 *
 * Runs the real gNB MAC for a number of slots through its FAPI entry points
 * (nr_mac_handle_*), as an L1 or PNF would, against abstract UEs with a
 * channel and a decoding model (phy.c). Single thread, no wall clock, seeded
 * random numbers: runs are reproducible.
 */

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "LAYER2/NR_MAC_gNB/mac_proto.h"
#include "LAYER2/NR_MAC_gNB/mac_rrc_ul.h"
#include "common/config/config_load_configmodule.h"
#include "common/ran_context.h"
#include "common/utils/LOG/log.h"
#include "common/utils/nr/nr_common.h"
#include "e1ap_messages_types.h"
#include "executables/nr-uesoftmodem.h"
#include "executables/softmodem-common.h"
#include "invariants.h"
#include "metrics.h"
#include "observe.h"
#include "phy.h"
#include "results.h"
#include "scenarios.h"
#include "tests/common/nr_mac_test_setup.h"

/* Globals and functions the linked libraries need from an executable. */
RAN_CONTEXT_t RC;
int64_t uplink_frequency_offset[MAX_NUM_CCs][4];
uint64_t downlink_frequency[MAX_NUM_CCs][4];
THREAD_STRUCT thread_struct;
configmodule_interface_t *uniqCfg;
char *uecap_file;
/* gnb_config.c (prepare_scc()) references these L1 and nFAPI functions */
int l1_north_init_gNB(void)
{
  abort();
}
void stop_nr_nfapi_pnf(void)
{
  abort();
}
void stop_nr_nfapi_vnf(void)
{
  abort();
}
void e1_bearer_context_setup(const e1ap_bearer_setup_req_t *req)
{
  abort();
}
void e1_bearer_context_modif(const e1ap_bearer_mod_req_t *req)
{
  abort();
}
struct e1ap_bearer_mod_confirm_s;
void e1_bearer_context_mod_confirm(const struct e1ap_bearer_mod_confirm_s *conf)
{
  abort();
}
struct e1ap_bearer_release_cmd_s;
void e1_bearer_release_cmd(const struct e1ap_bearer_release_cmd_s *cmd)
{
  abort();
}

/* MAC to RRC (F1AP) messages. There is no RRC: a UE context release request
 * is recorded for the scenario checks, every other message is unexpected. */
static sim_result_t result;
static int rrc_unexpected;

static void rrc_unexpected_msg(const char *name)
{
  fprintf(stderr, "unexpected MAC to RRC message %s\n", name);
  rrc_unexpected++;
}

#define RRC_UNEXPECTED(name, type)      \
  static void rrc_##name(const type *m) \
  {                                     \
    (void)m;                            \
    rrc_unexpected_msg(#name);          \
  }
RRC_UNEXPECTED(f1_reset, f1ap_reset_t)
RRC_UNEXPECTED(f1_reset_acknowledge, f1ap_reset_ack_t)
RRC_UNEXPECTED(f1_setup_request, f1ap_setup_req_t)
RRC_UNEXPECTED(gnb_du_configuration_update, f1ap_gnb_du_configuration_update_t)
RRC_UNEXPECTED(ue_context_setup_response, f1ap_ue_context_setup_resp_t)
RRC_UNEXPECTED(ue_context_modification_response, f1ap_ue_context_mod_resp_t)
RRC_UNEXPECTED(ue_context_modification_required, f1ap_ue_context_modif_required_t)
RRC_UNEXPECTED(ue_context_release_complete, f1ap_ue_context_rel_cplt_t)
RRC_UNEXPECTED(trp_information_response, f1ap_trp_information_resp_t)
RRC_UNEXPECTED(trp_information_failure, f1ap_trp_information_failure_t)
RRC_UNEXPECTED(positioning_information_response, f1ap_positioning_information_resp_t)
RRC_UNEXPECTED(positioning_activation_response, f1ap_positioning_activation_resp_t)
RRC_UNEXPECTED(positioning_measurement_response, f1ap_positioning_measurement_resp_t)
RRC_UNEXPECTED(positioning_measurement_failure, f1ap_positioning_measurement_failure_t)

static void rrc_initial_ul_rrc_message_transfer(module_id_t mod, const f1ap_initial_ul_rrc_message_t *m)
{
  (void)mod;
  (void)m;
  rrc_unexpected_msg("initial_ul_rrc_message_transfer");
}

static void rrc_ue_context_release_request(const f1ap_ue_context_rel_req_t *m)
{
  (void)m;
  result.ue_context_release_requests++;
}

static const nr_mac_rrc_ul_if_t rrc_stubs = {
    .f1_reset = rrc_f1_reset,
    .f1_reset_acknowledge = rrc_f1_reset_acknowledge,
    .f1_setup_request = rrc_f1_setup_request,
    .gnb_du_configuration_update = rrc_gnb_du_configuration_update,
    .ue_context_setup_response = rrc_ue_context_setup_response,
    .ue_context_modification_response = rrc_ue_context_modification_response,
    .ue_context_modification_required = rrc_ue_context_modification_required,
    .ue_context_release_request = rrc_ue_context_release_request,
    .ue_context_release_complete = rrc_ue_context_release_complete,
    .initial_ul_rrc_message_transfer = rrc_initial_ul_rrc_message_transfer,
    .trp_information_response = rrc_trp_information_response,
    .trp_information_failure = rrc_trp_information_failure,
    .positioning_information_response = rrc_positioning_information_response,
    .positioning_activation_response = rrc_positioning_activation_response,
    .positioning_measurement_response = rrc_positioning_measurement_response,
    .positioning_measurement_failure = rrc_positioning_measurement_failure,
};

/* There is no PHY to configure. */
static void phy_config_req(NR_PHY_Config_t *config)
{
  DevAssert(config != NULL && config->cfg != NULL);
}

/* MACRLC parameter defaults of gnb_config.c, which this test does not run,
 * and one dedicated BWP over the carrier: nr_mac_add_test_ue() puts test UEs
 * on BWP 1. */
static void apply_gnb_defaults(nr_mac_config_t *conf, const sim_cell_cfg_t *cell, int n_rb, int mu)
{
  /* DL MIMO of the scenario: cross-polarized ports, Type I single panel */
  conf->pdsch_AntennaPorts = (nr_pdsch_AntennaPorts_t){.N1 = 1, .N2 = 1, .XP = cell->dl_ports > 0 ? cell->dl_ports : 1};
  conf->maxMIMO_layers = cell->max_layers > 0 ? cell->max_layers : 1;
  conf->num_additional_bwps = 1;
  conf->bwp_config[0] = (nr_bwp_config_t){.id = 1, .scs = mu, .location_and_bw = PRBalloc_to_locationandbandwidth(n_rb, 0)};
  conf->first_active_bwp = 1;
  /* CSI-RS and CQI reports, as in the CI gNB configurations */
  conf->do_CSIRS = 1;
  conf->pusch.target_snrx10 = SIM_PUSCH_TARGET_DB * 10;
  conf->pucch.target_snrx10 = 150;
  conf->pusch.failure_thres = 10;
  conf->pucch.failure_thres = 10;
  conf->ul_prbblack_SNR_threshold = 10;
}

static void apply_gnb_cell_defaults(nr_cell_sched_t *cell)
{
  cell->ulsch_max_frame_inactivity = 10;
  cell->min_grant_prb = 5;
  cell->dl_bler = (NR_bler_options_t){.target_bler = 0.1, .step_size = 0.2, .min_mcs = 0, .max_mcs = 28, .harq_round_max = 4};
  cell->ul_bler = (NR_bler_options_t){.target_bler = 0.1, .step_size = 0.2, .min_mcs = 0, .max_mcs = 28, .harq_round_max = 4};
}

/* Log lines of the run, counted after it. */
typedef struct {
  int mac_errors;
  int other_errors;
  int warnings;
  int harq_not_found;
} sim_log_counts_t;

/* Count errors and warnings in the log written from `offset` on. The log is
 * written with the "level" option, so a line reads "[COMP] L message". */
static sim_log_counts_t scan_log(FILE *log, long offset, bool echo_errors)
{
  sim_log_counts_t c = {0};
  fflush(log);
  fseek(log, offset, SEEK_SET);
  char line[4096];
  while (fgets(line, sizeof(line), log)) {
    const char *end = strchr(line, ']');
    if (line[0] != '[' || !end)
      continue;
    const char *lvl = end + 1;
    while (*lvl == ' ')
      lvl++;
    if (lvl[0] == 'W' && lvl[1] == ' ') {
      c.warnings++;
    } else if (lvl[0] == 'E' && lvl[1] == ' ') {
      const bool mac = strncmp(line, "[NR_MAC]", 8) == 0 || strncmp(line, "[MAC]", 5) == 0;
      c.mac_errors += mac;
      c.other_errors += !mac;
      if (echo_errors)
        fputs(line, stderr);
    }
    c.harq_not_found += strstr(line, "Could not find a HARQ process") != NULL;
  }
  return c;
}

static void deliver(NR_IF_Module_t *ifm, sim_ul_ind_t *ind)
{
  /* the order an L1 sends them: RACH, UCI, CRC, RX_data, SRS */
  if (ind->n_uci > 0) {
    nfapi_nr_uci_indication_t m = {.sfn = ind->frame, .slot = ind->slot, .num_ucis = ind->n_uci, .uci_list = ind->uci};
    ifm->nr_uci_indication(&m);
  }
  if (ind->n_crc > 0) {
    nfapi_nr_crc_indication_t m = {.sfn = ind->frame, .slot = ind->slot, .number_crcs = ind->n_crc, .crc_list = ind->crc};
    ifm->nr_crc_indication(&m);
  }
  if (ind->n_rx > 0) {
    nfapi_nr_rx_data_indication_t m = {.sfn = ind->frame, .slot = ind->slot, .number_of_pdus = ind->n_rx, .pdu_list = ind->rx};
    ifm->nr_rx_data_indication(&m);
  }
}

static void print_dir(const char *dir, const sim_dir_result_t *d, int slots)
{
  const sim_stats_t s = sim_stats(d, 0, slots, SIM_MCS_TOL);
  if (s.new_tbs == 0) {
    printf("    %s: no transport blocks\n", dir);
    return;
  }
  printf("    %s: %d TBs, first-round BLER %.3f, lost %d, MCS %d..%d, %.0f%% within %d of oracle, efficiency %.2f of oracle\n",
         dir,
         s.new_tbs,
         (double)s.first_fail / s.new_tbs,
         s.lost,
         s.min_mcs,
         s.max_mcs,
         100.0 * s.near_oracle / s.new_tbs,
         SIM_MCS_TOL,
         s.oracle_eff > 0 ? s.eff / s.oracle_eff : 0);
}

typedef struct {
  const char *scenario;
  const char *csv;
  const char *log;
  const char *metrics;
  int metrics_from; /* -1: the scenario's */
  int sl_ahead;
  int ul_proc;
  bool verbose;
} sim_options_t;

static int run(const sim_scenario_t *s, const sim_options_t *opt)
{
  FILE *log = opt->log ? fopen(opt->log, "w+") : tmpfile();
  AssertFatal(log != NULL, "cannot open log file\n");
  for (int c = 0; c < MAX_LOG_COMPONENTS; c++)
    g_log->log_component[c].stream = log;

  /* phy_test = 0: schedule as a real gNB (RA, CSI, DTX handling, preprocessors) */
  get_softmodem_params()->phy_test = 0;
  get_softmodem_params()->do_ra = 0;
  const int mu = 1;
  const int n_rb = 106;
  nr_mac_test_cell_t t = {.conf = nr_mac_test_default_mac_config(), .rlc_config = nr_mac_test_default_rlc_config()};
  apply_gnb_defaults(&t.conf, &s->cell, n_rb, mu);
  nr_mac_test_cell_init(&t, n_rb, mu, phy_config_req);
  apply_gnb_cell_defaults(t.cell);
  /* SIB1, as the DU configures it at startup */
  const plmn_id_t plmn = {.mcc = 1, .mnc = 1, .mnc_digit_length = 2};
  nr_mac_configure_sib1(t.cell, &plmn, 12345678, 1);
  t.mac->mac_rrc = rrc_stubs;
  for (int i = 0; i < s->num_ues; i++) {
    NR_UE_info_t *UE = nr_mac_test_add_ue(&t, i, 0x1234 + i, NR_RLC_Config_PR_um_Bi_Directional);
    sim_start_la(UE, sim_trace_at(&s->ue[i].ul_snr, 0));
  }

  FILE *csv = opt->csv ? fopen(opt->csv, "w") : NULL;
  AssertFatal(!opt->csv || csv, "cannot open %s\n", opt->csv);
  const int slots_per_frame = 10 << mu;
  sim_phy_t *phy = calloc_or_fail(1, sizeof(*phy));
  result.metrics_from = opt->metrics_from >= 0 ? opt->metrics_from : s->metrics_from;
  AssertFatal(result.metrics_from < s->slots, "metrics window starts after the run\n");
  sim_phy_init(phy, s, t.mac, t.cell, n_rb, slots_per_frame, t.cell->dl_bler.harq_round_max, &result, csv);

  /* Indications of UL slot m reach the MAC before it schedules slot
   * m + ul_proc + sl_ahead: the L1 decodes slot m during ul_proc slots while
   * the scheduler runs sl_ahead slots ahead of the air interface. */
  enum { RING = 64 };
  const int delay = opt->ul_proc + opt->sl_ahead;
  AssertFatal(delay >= 1 && delay < RING, "sl_ahead + ul_proc must be in 1..%d\n", RING - 1);
  sim_ul_ind_t *pending = calloc_or_fail(RING, sizeof(*pending));
  int due[RING];
  for (int i = 0; i < RING; i++)
    due[i] = -1;

  NR_Sched_Rsp_t *rsp = calloc_or_fail(1, sizeof(*rsp));
  NR_IF_Module_t *ifm = t.mac->if_inst;
  sim_invariants_t inv = {0};
  fflush(log);
  const long log_start = ftell(log);

  for (int n = 0; n < s->slots; n++) {
    const int k = n % RING;
    if (due[k] == n) {
      deliver(ifm, &pending[k]);
      sim_phy_free_ind(&pending[k]);
      due[k] = -1;
    }
    sim_phy_traffic(phy, n);
    const nfapi_nr_slot_indication_scf_t ind = {.sfn = (n / slots_per_frame) % 1024, .slot = n % slots_per_frame};
    ifm->nr_slot_indication(&ind, rsp);
    sim_check_invariants(rsp, &inv);
    const int d = (n + delay) % RING;
    AssertFatal(due[d] < 0, "indication ring overrun\n");
    sim_phy_slot(phy, n, rsp, &pending[d]);
    due[d] = n + delay;
  }
  for (int i = 0; i < RING; i++)
    sim_phy_free_ind(&pending[i]);
  free(pending);
  free(rsp);
  if (csv)
    fclose(csv);

  const sim_log_counts_t lc = scan_log(log, log_start, opt->verbose);
  fclose(log);

  printf("nr_schedsim %s: %s\n", s->name, s->description);
  for (int i = 0; i < s->num_ues; i++) {
    printf("  UE %04x\n", result.ue[i].rnti);
    print_dir("DL", &result.ue[i].dl, s->slots);
    print_dir("UL", &result.ue[i].ul, s->slots);
  }
  printf("  log: %d MAC errors, %d other errors, %d warnings\n", lc.mac_errors, lc.other_errors, lc.warnings);

  uint32_t fb_dl = 0, fb_ul = 0;
  for (int i = 0; i < s->num_ues; i++) {
    fb_dl |= (s->ue[i].dl_traffic.kind == SIM_TRAFFIC_FULL_BUFFER) << i;
    fb_ul |= (s->ue[i].ul_traffic.kind == SIM_TRAFFIC_FULL_BUFFER) << i;
  }
  sim_metrics_t *metrics = calloc_or_fail(1, sizeof(*metrics));
  sim_compute_metrics(&result, fb_dl, fb_ul, metrics);
  sim_print_metrics(metrics, stdout);
  if (opt->metrics) {
    FILE *f = fopen(opt->metrics, "w");
    AssertFatal(f != NULL, "cannot open %s\n", opt->metrics);
    sim_write_metrics_json(metrics, s->name, s->seed, f);
    fclose(f);
  }
  free(metrics);

  sim_report_t rep = {0};
  const sim_phy_errors_t *e = &phy->err;
  sim_check(&rep, "tx_data_matches_pdsch", e->tx_data_mismatch == 0, "%d mismatches", e->tx_data_mismatch);
  sim_check(&rep,
            "pdsch_matches_harq",
            e->pdsch_harq_mismatch + e->pdsch_sched_mismatch + e->dl_feedback_lost == 0,
            "%d unpaired, %d differing from sched_pdsch, %d reused before feedback",
            e->pdsch_harq_mismatch,
            e->pdsch_sched_mismatch,
            e->dl_feedback_lost);
  sim_check(&rep, "pucch_harq_bits", e->harq_bits_mismatch == 0, "%d PUCCHs", e->harq_bits_mismatch);
  sim_check(&rep, "pucch_csi_bits", e->csi_bits_mismatch == 0, "%d PUCCHs", e->csi_bits_mismatch);
  sim_check(&rep,
            "no_resource_overlap",
            inv.pdsch_overlap + inv.pusch_overlap + inv.cce_overlap + inv.pucch_overlap == 0,
            "PDSCH %d, PUSCH %d, CCE %d, PUCCH %d (MU-MIMO pairs: PDSCH %d, PUSCH %d)",
            inv.pdsch_overlap,
            inv.pusch_overlap,
            inv.cce_overlap,
            inv.pucch_overlap,
            inv.pdsch_mu_pairs,
            inv.pusch_mu_pairs);
  sim_check(&rep, "harq_process_found", lc.harq_not_found == 0, "%d \"Could not find a HARQ process\"", lc.harq_not_found);
  sim_check(&rep, "no_mac_errors", lc.mac_errors == 0, "%d MAC error log lines", lc.mac_errors);
  sim_check(&rep, "no_unexpected_rrc", rrc_unexpected == 0, "%d unexpected MAC to RRC messages", rrc_unexpected);
  s->check(s, &result, &rep);
  printf("%s\n", rep.failed ? "FAILED" : "PASSED");
  free(phy);
  return rep.failed ? 1 : 0;
}

static void usage(void)
{
  printf(
      "nr_schedsim -s <scenario> [options]\n"
      "  -s <name>    scenario (default steady_hi)\n"
      "  -l           list scenarios\n"
      "  -Z <file>    per-transmission CSV trace\n"
      "  -M <file>    write the metrics as JSON\n"
      "  -W <slot>    first slot of the metrics window (default: the scenario's)\n"
      "  -L <file>    keep the OAI log in <file>\n"
      "  -a <slots>   scheduler advance sl_ahead (default 6, as RU sl_ahead)\n"
      "  -p <slots>   L1 UL processing delay (default 1)\n"
      "  -v           print error log lines\n");
}

int main(int argc, char **argv)
{
  /* The log is written with level letters and no colours, for scan_log(). */
  /* writable: the config module tokenizes option values in place */
  static char log_opt[] = "--log_config.global_log_options";
  static char log_val[] = "level,nocolor";
  char *cfg_argv[argc + 3];
  memcpy(cfg_argv, argv, argc * sizeof(*argv));
  cfg_argv[argc] = log_opt;
  cfg_argv[argc + 1] = log_val;
  cfg_argv[argc + 2] = NULL;
  if ((uniqCfg = load_configmodule(argc + 2, cfg_argv, CONFIG_ENABLECMDLINEONLY)) == NULL)
    return 1;

  sim_options_t opt = {.scenario = "steady_hi", .sl_ahead = 6, .ul_proc = 1, .metrics_from = -1};
  int c;
  while ((c = getopt(argc, argv, "a:hlL:M:p:s:vW:Z:")) != -1) {
    switch (c) {
      case 'a':
        opt.sl_ahead = atoi(optarg);
        break;
      case 'l':
        sim_list_scenarios();
        return 0;
      case 'L':
        opt.log = optarg;
        break;
      case 'M':
        opt.metrics = optarg;
        break;
      case 'W':
        opt.metrics_from = atoi(optarg);
        break;
      case 'p':
        opt.ul_proc = atoi(optarg);
        break;
      case 's':
        opt.scenario = optarg;
        break;
      case 'v':
        opt.verbose = true;
        break;
      case 'Z':
        opt.csv = optarg;
        break;
      default:
        usage();
        return c == 'h' ? 0 : 1;
    }
  }
  const sim_scenario_t *s = sim_find_scenario(opt.scenario);
  if (!s) {
    fprintf(stderr, "unknown scenario %s, see -l\n", opt.scenario);
    return 1;
  }
  logInit();
  set_glog(OAILOG_WARNING);
  IS_SOFTMODEM_NOSTATS = true;
  return run(s, &opt);
}
