/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "common/utils/nr/nr_common.h"
#include "SIMULATION/LTE_PHY/common_sim.h"
#include "common/utils/assertions.h"
#include "PHY/INIT/nr_phy_init.h"
#include "PHY/MODULATION/modulation_UE.h"
#include "PHY/MODULATION/nr_modulation.h"
#include "PHY/NR_UE_TRANSPORT/nr_transport_proto_ue.h"
#include "PHY/nr_phy_common/inc/nr_phy_common_csi_rs.h"
#include "executables/nr-uesoftmodem.h"
#include "SIMULATION/NR_PHY/nr_unitary_defs.h"
#include "SIMULATION/TOOLS/sim.h"
#include "common/ran_context.h"
#include "time_meas.h"
#include "SCHED_NR/phy_frame_config_nr.h"
#include "SCHED_NR/sched_nr.h"
#include "SCHED_NR_UE/defs.h"
#include "NR_PHY_INTERFACE/NR_IF_Module.h"
#include "NR_UE_PHY_INTERFACE/NR_IF_Module.h"
#include "nfapi/open-nFAPI/fapi/inc/nr_fapi_p5_utils.h"

RAN_CONTEXT_t RC;
int64_t uplink_frequency_offset[MAX_NUM_CCs][4];

uint64_t downlink_frequency[MAX_NUM_CCs][4];
THREAD_STRUCT thread_struct;

// needed for some functions
openair0_config_t openair0_cfg_g[MAX_CARDS] = {};
nrUE_params_t nrUE_params;

nrUE_params_t *get_nrUE_params(void)
{
  return &nrUE_params;
}

configmodule_interface_t *uniqCfg = NULL;

NR_IF_Module_t *NR_IF_Module_init(int Mod_id)
{
  return (NULL);
}

/* The CSI report the UE PHY hands to the MAC: captured here instead of going through the IF module. */
static fapi_nr_l1_measurements_t csi_report;
static bool csi_report_valid;

void nr_fill_rx_indication(fapi_nr_rx_indication_t *rx_ind,
                           uint8_t pdu_type,
                           PHY_VARS_NR_UE *ue,
                           int cw_idx,
                           int harq_pid,
                           NR_UE_DLSCH_t *dlsch,
                           const UE_nr_rxtx_proc_t *proc,
                           void *typeSpecific)
{
  AssertFatal(pdu_type == FAPI_NR_MEAS_IND, "unexpected RX indication type %d\n", pdu_type);
  csi_report = *(const fapi_nr_l1_measurements_t *)typeSpecific;
  csi_report_valid = true;
}

static int sim_dl_indication(nr_downlink_indication_t *dl_info)
{
  return 0;
}

// CQI indices follow the 4-bit tables in TS 38.214 Section 5.2.2.1.
static void check_cqi(const fapi_nr_l1_measurements_t *report)
{
  AssertFatal(report->cqi < 16, "Invalid CQI %u\n", report->cqi);
}

// Check RI against the configured Type I single-panel RI restriction (TS 38.214 Section 5.2.2.2.1).
static bool check_ri(const fapi_nr_l1_measurements_t *report, const fapi_nr_dl_config_csirs_pdu_rel15_t *cfg, int ports, int n_rx)
{
  const int ri = report->rank_indicator;
  return ri < NR_MAX_NB_LAYERS && ri < ports && ri < n_rx && ((cfg->ri_restriction >> ri) & 1);
}

// Check supported Type I single-panel PMI indices and two-port restrictions from TS 38.214 Section 5.2.2.2.1.
static bool check_pmi(const fapi_nr_l1_measurements_t *report, const fapi_nr_dl_config_csirs_pdu_rel15_t *cfg, int ports)
{
  const int rank = report->rank_indicator + 1;
  if (ports == 2) {
    const int i2 = report->i_2;
    return rank <= 2 && i2 < (rank == 1 ? 4 : 2) && (cfg->codebook_subset[0] & (UINT64_C(1) << (i2 + (rank == 2 ? 4 : 0))));
  }
  if ((ports == 4 || ports == 8) && cfg->codebook_n1 == ports / 2 && cfg->codebook_n2 == 1)
    return rank <= 2 && report->i_1_1 < 4 * cfg->codebook_n1 && report->i_1_2 == 0
           && report->i_1_3 < (rank == 1    ? 1
                               : ports == 4 ? 2
                                            : 4)
           && report->i_2 < (rank == 1 ? 4 : 2);
  return false;
}

/* Number of frequency domain allocation bits consumed by each row of TS 38.211 table 7.4.1.5.3-1 */
static int row_freq_domain_bits(int row)
{
  switch (row) {
    case 1 ... 5:
      return 1;
    case 7:
    case 8:
      return 2;
    case 9:
      return 6;
    case 10:
    case 13:
    case 14:
    case 15:
      return 3;
    default:
      return 4;
  }
}

/* Frequency response at carrier subcarrier k of the sampled impulse response multipath_channel() convolves
   with. Subcarrier 0 is the lowest one of the carrier, so its baseband frequency is (k - N_RB_DL * 6) * SCS. */
static struct complexd channel_response(const channel_desc_t *chan, int tx, int rx, int k, int dc, int fft_size)
{
  cast3Darray(ch, struct complexd, chan->ch);
  struct complexd h = {0};
  for (int tap = 0; tap < chan->channel_length; tap++) {
    const double angle = -2.0 * M_PI * (k - dc) * tap / fft_size;
    const double c = cos(angle), s = sin(angle);
    h.r += ch[tx][rx][tap].r * c - ch[tx][rx][tap].i * s;
    h.i += ch[tx][rx][tap].r * s + ch[tx][rx][tap].i * c;
  }
  return h;
}

int main(int argc, char *argv[])
{
  stop = false;
  __attribute__((unused)) struct sigaction oldaction;
  sigaction(SIGINT, &sigint_action, &oldaction);

  double SNR, snr0 = 20.0, snr1 = 30.0;
  double snr_step = 5;
  uint8_t snr1set = 0;
  double **s_re, **s_im, **r_re, **r_im;
  int trial, n_trials = 10;
  double maxDoppler = 0.0;
  uint8_t n_rx = 2;
  uint8_t extended_prefix_flag = 0;
  SCM_t channel_model = TDL_A;
  corr_level_t corr_level = CORR_LEVEL_LOW;
  uint16_t N_RB_DL = 106, N_RB_UL = 106, mu = 1;
  int csi_row = 6;
  int csi_symb_l0 = 3;
  int csi_symb_l1 = 9;
  int csi_density = 2;
  int csi_freq_domain = 0; // 0: derived from the row
  int csi_num_rb = 0; // 0: whole carrier rounded down to a multiple of 4
  int csi_start_rb = 0;
  int csi_scramb_id = 0;
  int csi_meas_bitmap = 1;
  uint64_t codebook_subset = UINT64_MAX;
  double rsrp_tol_dB = 2.0;
  int i;
  PHY_VARS_gNB *gNB;
  PHY_VARS_NR_UE *UE;
  int loglvl = OAILOG_WARNING;
  int print_perf = 0;
  int slot = 2;
  int frame = 1;
  double DS_TDL = .03;
  int threequarter_fs = 0;
  uint64_t SSB_positions = 0x01;
  uint16_t Nid_cell = 0;

  if ((uniqCfg = load_configmodule(argc, argv, CONFIG_ENABLECMDLINEONLY)) == 0) {
    fprintf(stderr, "configuration module init failed\n");
    return 1;
  }

  randominit();

  /* initialize the sin-cos table */
  InitSinLUT();

  int c;
  while ((c = getopt(argc, argv, "--:O:a:b:d:f:g:hkm:n:o:pr:s:t:u:w:z:B:H:L:N:PR:S:")) != -1) {
    /* ignore long options starting with '--', option '-O' and their arguments that are handled by configmodule */
    /* with this opstring getopt returns 1 for non-option arguments, refer to 'man 3 getopt' */
    if (c == 1 || c == '-' || c == 'O')
      continue;

    switch (c) {
      case 'a':
        csi_symb_l0 = atoi(optarg);
        break;

      case 'b':
        csi_symb_l1 = atoi(optarg);
        break;

      case 'd':
        csi_density = atoi(optarg);
        AssertFatal(csi_density >= 0 && csi_density <= 3, "frequency density %d is not in 0..3\n", csi_density);
        break;

      case 'f':
        csi_freq_domain = strtol(optarg, NULL, 0);
        break;

      case 'g':

        switch ((char)*optarg) {
          case 'A':
            channel_model = TDL_A;
            DS_TDL = 0.030; // 30 ns
            printf("Channel model: TDLA30\n");
            break;
          case 'B':
            channel_model = TDL_B;
            DS_TDL = 0.100; // 100ns
            printf("Channel model: TDLB100\n");
            break;
          case 'C':
            channel_model = TDL_C;
            DS_TDL = 0.300; // 300 ns
            printf("Channel model: TDLC300\n");
            break;
          case 'N':
            channel_model = AWGN;
            printf("Channel model: AWGN\n");
            break;
          default:
            printf("Unsupported channel model!\n");
            exit(-1);
        }

        if (strlen(optarg) > 2 && optarg[1] == ',') {
          switch (optarg[2]) {
            case 'l':
              corr_level = CORR_LEVEL_LOW;
              break;
            case 'm':
              corr_level = CORR_LEVEL_MEDIUM;
              break;
            case 'h':
              corr_level = CORR_LEVEL_HIGH;
              break;
            default:
              printf("Invalid correlation level!\n");
              exit(-1);
          }
        }

        if (strlen(optarg) > 3 && optarg[3] == ',') {
          maxDoppler = atoi(&optarg[4]);
          printf("Maximum Doppler Frequency: %.0f Hz\n", maxDoppler);
        }
        break;

      case 'k':
        printf("Setting threequarter_fs_flag\n");
        threequarter_fs = 1;
        break;

      case 'm':
        csi_meas_bitmap = atoi(optarg);
        break;

      case 'n':
        n_trials = atoi(optarg);
        break;

      case 'o':
        csi_start_rb = atoi(optarg);
        break;

      case 'p':
        extended_prefix_flag = 1;
        break;

      case 'r':
        csi_row = atoi(optarg);
        AssertFatal(csi_row >= 1 && csi_row <= 18, "CSI-RS row %d is not in 1..18\n", csi_row);
        break;

      case 's':
        snr0 = atof(optarg);
        printf("Setting SNR0 to %f\n", snr0);
        break;

      case 't':
        rsrp_tol_dB = atof(optarg);
        break;

      case 'u':
        mu = atoi(optarg);
        break;

      case 'w':
        csi_num_rb = atoi(optarg);
        break;

      case 'z':
        n_rx = atoi(optarg);
        if ((n_rx == 0) || (n_rx > 4)) {
          printf("Unsupported number of rx antennas %d\n", n_rx);
          exit(-1);
        }
        break;

      case 'H':
        slot = atoi(optarg);
        break;

      case 'B':
        codebook_subset = strtol(optarg, NULL, 0);
        AssertFatal(codebook_subset > 0 && codebook_subset <= 0x3f, "Two-port codebook subset must be between 1 and 0x3f\n");
        break;

      case 'N':
        csi_scramb_id = atoi(optarg);
        AssertFatal(csi_scramb_id >= 0 && csi_scramb_id <= 1023, "CSI-RS scrambling id %d is not in 0..1023\n", csi_scramb_id);
        break;

      case 'R':
        N_RB_DL = atoi(optarg);
        N_RB_UL = N_RB_DL;
        break;

      case 'S':
        snr1 = atof(optarg);
        snr1set = 1;
        printf("Setting SNR1 to %f\n", snr1);
        break;

      case 'P':
        print_perf = 1;
        cpu_meas_enabled = 1;
        break;

      case 'L':
        loglvl = atoi(optarg);
        break;

      case 'h':
      default:
        if (c != 'h')
          printf("Unknown option -%c\n", optopt);
        printf("%s -h(elp)\n", argv[0]);
        printf("-a CSI-RS first symbol l0 (0 .. 13)\n");
        printf("-b CSI-RS second symbol l1, rows 13, 14, 16 and 17 (2 .. 12)\n");
        printf("-B Two-port codebook subset mask, e.g. 0x24 (bits 0..3 rank 1, bits 4..5 rank 2)\n");
        printf("-d CSI-RS frequency density, 0 (dot5, even RB), 1 (dot5, odd RB), 2 (one), 3 (three)\n");
        printf("-f CSI-RS frequency domain allocation bitmap, default is the LSBs the row selects\n");
        printf(
            "-g Channel model configuration. Arguments list: Number of arguments = 3, {Channel model: [A] TDLA30, [B] TDLB100, [C] "
            "TDLC300, [N] AWGN}, {Correlation: [l] Low, [m] Medium, [h] High} e.g. -g A,l\n");
        printf("-h This message\n");
        printf("-H Slot of the CSI-RS resource\n");
        printf("-k 3/4 sampling\n");
        printf("-L <log level, 0(errors), 1(warning), 2(info) 3(debug) 4 (trace)>\n");
        printf("-m CSI measurement bitmap, 0 (none), 1 (RSRP), 26 (RI, PMI, CQI), 27 (RSRP, RI, PMI, CQI)\n");
        printf("-n Number of trials to simulate\n");
        printf("-N CSI-RS scrambling id, 0 .. 1023\n");
        printf("-o CSI-RS start RB\n");
        printf("-P Print CSI-RS performances\n");
        printf("-r CSI-RS row of TS 38.211 table 7.4.1.5.3-1, 1 .. 18\n");
        printf("-R Maximum number of available resource blocks (N_RB_DL)\n");
        printf("-s Starting SNR, runs from SNR0 to SNR0 + 10 dB if ending SNR isn't given\n");
        printf("-S Ending SNR, runs from SNR0 to SNR1\n");
        printf("-t Tolerance in dB of the RSRP the UE reports\n");
        printf("-u Set the numerology\n");
        printf("-w CSI-RS number of RBs (multiple of 4, 24 .. 272), default is N_RB_DL rounded down to a multiple of 4\n");
        printf("-z Number of RX antennas used at UE\n");
        exit(-1);
        break;
    }
  }

  logInit();
  set_glog(loglvl);

  int ret = 1;

  if (snr1set == 0)
    snr1 = snr0 + 10;

  if (extended_prefix_flag || maxDoppler != 0) {
    fprintf(stderr, "Extended cyclic prefix and nonzero Doppler are not supported by this simulator\n");
    return EXIT_FAILURE;
  }
  if (n_trials < 1 || !isfinite(snr0) || !isfinite(snr1) || snr1 < snr0 || !isfinite(rsrp_tol_dB) || rsrp_tol_dB < 0 || mu > 3 || N_RB_DL < 24 || N_RB_DL > 273
      || slot < 0 || slot >= 10 * (1 << mu)) {
    fprintf(stderr, "Invalid simulation parameters\n");
    return EXIT_FAILURE;
  }

  if (csi_num_rb == 0)
    csi_num_rb = N_RB_DL & ~3;
  if (csi_freq_domain == 0)
    csi_freq_domain = (1 << row_freq_domain_bits(csi_row)) - 1;

  // TS 38.211 Table 7.4.1.5.3-1 and TS 38.331 section 6.3.2, CSI-RS-ResourceMapping.
  const int bitmap_width = csi_row == 1 ? 4 : csi_row == 2 ? 12 : csi_row == 4 ? 3 : 6;
  const bool density_valid = csi_row == 1 ? csi_density == 3 : csi_row >= 4 && csi_row <= 10 ? csi_density == 2
                                                                                              : csi_density <= 2;
  const bool two_symbols = csi_row == 13 || csi_row == 14 || csi_row == 16 || csi_row == 17;
  if (!density_valid || csi_freq_domain <= 0 || (unsigned)csi_freq_domain >= (1U << bitmap_width)
      || __builtin_popcount((unsigned)csi_freq_domain) != row_freq_domain_bits(csi_row)
      || csi_start_rb < 0 || csi_start_rb % 4 != 0 || csi_num_rb < 24 || csi_num_rb > 276 || csi_num_rb % 4 != 0
      || csi_symb_l0 < 0 || csi_symb_l0 > 13 || (two_symbols && (csi_symb_l1 < 2 || csi_symb_l1 > 12))) {
    fprintf(stderr, "Invalid CSI-RS mapping for row %d\n", csi_row);
    return EXIT_FAILURE;
  }

  AssertFatal(csi_start_rb + csi_num_rb <= N_RB_DL,
              "CSI-RS allocation %d+%d exceeds N_RB_DL %d\n",
              csi_start_rb,
              csi_num_rb,
              N_RB_DL);
  AssertFatal(csi_meas_bitmap == 0 || csi_meas_bitmap == 1 || csi_meas_bitmap == 26 || csi_meas_bitmap == 27,
              "measurement bitmap %d is not 0, 1, 26 or 27\n",
              csi_meas_bitmap);

  const csi_mapping_parms_t mapping = get_csi_mapping_parms(csi_row, csi_freq_domain, csi_symb_l0, csi_symb_l1);
  const int ports = mapping.ports;
  AssertFatal(codebook_subset == UINT64_MAX || (ports == 2 && (csi_meas_bitmap & 8)),
              "Codebook subset mask requires a two-port PMI report\n");
  if ((csi_meas_bitmap & 8) && ports != 2 && ports != 4 && ports != 8) {
    fprintf(stderr, "PMI validation for %d CSI-RS ports is not supported\n", ports);
    return EXIT_FAILURE;
  }
  // TS 38.211 table 7.4.1.5.3-1 ties the CDM type to the row: a group spans (k'+1) x (l'+1) resource elements
  const int cdm_group_size = (mapping.kprime + 1) * (mapping.lprime + 1);
  const int cdm_type = log2_approx(cdm_group_size);
  AssertFatal(get_cdm_group_size(cdm_type) == cdm_group_size, "CDM group of %d REs is not supported\n", cdm_group_size);
  for (i = 0; i < mapping.size; i++)
    AssertFatal(mapping.loverline[i] + mapping.lprime < NR_SYMBOLS_PER_SLOT,
                "CSI-RS symbols %d..%d of row %d do not fit in a slot\n",
                mapping.loverline[i],
                mapping.loverline[i] + mapping.lprime,
                csi_row);
  for (int a = 0; a < mapping.size; a++)
    for (int b = a + 1; b < mapping.size; b++)
      if (mapping.koverline[a] == mapping.koverline[b]
          && abs(mapping.loverline[a] - mapping.loverline[b]) <= mapping.lprime) {
        fprintf(stderr, "Overlapping CSI-RS CDM groups for row %d\n", csi_row);
        return EXIT_FAILURE;
      }

  double sampling_rate, tx_bandwidth, rx_bandwidth;
  get_samplerate_and_bw(mu, N_RB_DL, threequarter_fs, &sampling_rate, &tx_bandwidth, &rx_bandwidth);

  /* nr_generate_csi_rs_gNB() reserves one antenna per port of every CDM group, which is more than the ports
     of row 1, where the three groups share the single port. */
  const int n_tx = max(ports, mapping.size * cdm_group_size);
  AssertFatal(ports <= 8 && n_tx <= 8, "This simulator supports up to 8 CSI-RS ports and TX antennas\n");

  // Initialize gNB with one TX antenna per CSI-RS port
  gNB = calloc_or_fail(1, sizeof(PHY_VARS_gNB));
  gNB->ofdm_offset_divisor = UINT_MAX;
  gNB->RU_list[0] = calloc_or_fail(1, sizeof(**gNB->RU_list));
  gNB->RU_list[0]->rfdevice.openair0_cfg = openair0_cfg_g;

  NR_DL_FRAME_PARMS *fp = &gNB->frame_parms;
  fp->N_RB_DL = N_RB_DL;
  fp->N_RB_UL = N_RB_UL;
  fp->Ncp = extended_prefix_flag ? NR_EXTENDED : NR_NORMAL;
  fp->nb_antennas_tx = n_tx;
  fp->nb_antennas_rx = n_rx;
  fp->threequarter_fs = threequarter_fs;
  nr_phy_config_request_sim(gNB, N_RB_DL, N_RB_UL, mu, Nid_cell, SSB_positions);
  printf("dl freq %" PRIu64 " , ul freq %" PRIu64 " \n", fp->dl_CarrierFreq, fp->ul_CarrierFreq);
  do_tdd_config_sim(gNB, mu);
  AssertFatal(nr_slot_select(&gNB->gNB_config, frame, slot) != NR_UPLINK_SLOT, "slot %d is an uplink slot\n", slot);

  /* The phase compensation stays off because nr_generate_csi_rs_gNB() applies it on txdataF in place, and
     the UE estimates the channel against the unrotated sequence it regenerates itself: the OFDM modulator
     applies it instead. */
  gNB->phase_comp = false;
  phy_init_nr_gNB(gNB);
  printf("gNB: %d TX antennas, full PHY initialization\n", n_tx);

  // Initialize UE
  UE = calloc_or_fail(1, sizeof(PHY_VARS_NR_UE));
  memcpy(&UE->frame_parms, fp, sizeof(NR_DL_FRAME_PARMS)); // setting same frame parameters as gNB
  UE->is_synchronized = 1;
  if (init_nr_ue_signal(UE, 1) != 0) {
    printf("Error at UE NR initialisation\n");
    exit(-1);
  }
  nr_ue_if_module_t if_module = {.dl_indication = sim_dl_indication};
  UE->if_inst = &if_module;
  c16_t **rxdata = UE->common_vars.rxdata;

  const int ofdm_symbol_size = fp->ofdm_symbol_size;
  const int dc_subcarrier = N_RB_DL * NR_NB_SC_PER_RB / 2;
  const int slot_offset = get_samples_slot_timestamp(fp, slot);
  const int slot_length = get_samples_per_slot(slot, fp);

  c16_t *txdata[NR_MAX_CSI_PORTS];
  for (i = 0; i < ports; i++)
    txdata[i] = malloc16_clear(fp->samples_per_frame * sizeof(**txdata));

  // the DFT needs a 32-byte aligned output buffer
  c16_t(*rxdataF)[fp->samples_per_slot_wCP] = aligned_alloc(32, n_rx * sizeof(*rxdataF));
  AssertFatal(rxdataF != NULL, "aligned_alloc failed\n");
  memset(rxdataF, 0, n_rx * sizeof(*rxdataF));

  c16_t(*trs_estimates)[1][ofdm_symbol_size] = calloc_or_fail(n_rx, sizeof(*trs_estimates));

  // Configure the channel model, one TX antenna per CSI-RS port
  channel_desc_t *chan = new_channel_desc_scm(ports,
                                              n_rx,
                                              channel_model,
                                              sampling_rate / 1e6,
                                              fp->dl_CarrierFreq,
                                              tx_bandwidth,
                                              DS_TDL,
                                              maxDoppler,
                                              corr_level,
                                              0,
                                              0,
                                              0,
                                              0);
  if (chan == NULL) {
    printf("Problem generating channel model. Exiting.\n");
    exit(-1);
  }
  if (channel_model == AWGN && ports > n_rx)
    printf("AWGN identity channel excites only %d of %d CSI-RS ports\n", n_rx, ports);

  // Allocate memory to intermediate variables to apply channel
  s_re = malloc_or_fail(ports * sizeof(double *));
  s_im = malloc_or_fail(ports * sizeof(double *));
  r_re = malloc_or_fail(n_rx * sizeof(double *));
  r_im = malloc_or_fail(n_rx * sizeof(double *));
  for (i = 0; i < ports; i++) {
    s_re[i] = calloc_or_fail(1, slot_length * sizeof(double));
    s_im[i] = calloc_or_fail(1, slot_length * sizeof(double));
  }
  for (i = 0; i < n_rx; i++) {
    r_re[i] = calloc_or_fail(1, slot_length * sizeof(double));
    r_im[i] = calloc_or_fail(1, slot_length * sizeof(double));
  }

  //----------- configure CSI-RS ----------------------------
  // gNB side: FAPI DL_TTI.request CSI-RS PDU
  nfapi_nr_dl_tti_csi_rs_pdu_rel15_t csi_pdu = {.bwp_size = N_RB_DL,
                                                .subcarrier_spacing = mu,
                                                .cyclic_prefix = extended_prefix_flag,
                                                .start_rb = csi_start_rb,
                                                .nr_of_rbs = csi_num_rb,
                                                .csi_type = 1, // NZP CSI-RS
                                                .row = csi_row,
                                                .freq_domain = csi_freq_domain,
                                                .symb_l0 = csi_symb_l0,
                                                .symb_l1 = csi_symb_l1,
                                                .cdm_type = cdm_type,
                                                .freq_density = csi_density,
                                                .scramb_id = csi_scramb_id,
                                                .power_control_offset_ss = 1}; // 0 dB over the SSB EPRE
  // UE side: FAPI DL_CONFIG CSI-RS PDU
  fapi_nr_dl_config_csirs_pdu_rel15_t csi_config_pdu = {.subcarrier_spacing = csi_pdu.subcarrier_spacing,
                                                        .cyclic_prefix = csi_pdu.cyclic_prefix,
                                                        .start_rb = csi_pdu.start_rb,
                                                        .nr_of_rbs = csi_pdu.nr_of_rbs,
                                                        .csi_type = csi_pdu.csi_type,
                                                        .row = csi_pdu.row,
                                                        .freq_domain = csi_pdu.freq_domain,
                                                        .symb_l0 = csi_pdu.symb_l0,
                                                        .symb_l1 = csi_pdu.symb_l1,
                                                        .cdm_type = csi_pdu.cdm_type,
                                                        .freq_density = csi_pdu.freq_density,
                                                        .scramb_id = csi_pdu.scramb_id,
                                                        .power_control_offset_ss = csi_pdu.power_control_offset_ss,
                                                        .power_control_offset = 8,
                                                        .codebook_n1 = ports / 2,
                                                        .codebook_n2 = 1,
                                                        .ri_restriction = 0xff,
                                                        .codebook_subset = {codebook_subset, UINT64_MAX},
                                                        .measurement_bitmap = csi_meas_bitmap};

  printf("CSI-RS row %d: %d ports, CDM group of %d REs (cdm type %d), %d RBs from RB %d, density %d, symbols l0 %d l1 %d\n",
         csi_row,
         ports,
         cdm_group_size,
         cdm_type,
         csi_num_rb,
         csi_start_rb,
         csi_density,
         csi_symb_l0,
         csi_symb_l1);

  //----------- gNB TX CSI-RS procedures ---------------------
  bool was_symbol_used[NR_SYMBOLS_PER_SLOT] = {0};
  for (i = 0; i < NR_SYMBOLS_PER_SLOT; i++)
    was_symbol_used[i] = is_csi_rs_in_symbol(csi_config_pdu, i);

  // the scheduled response is expected to be 32-byte aligned
  NR_Sched_Rsp_t *sched = aligned_alloc(32, (sizeof(*sched) + 31) & ~31UL);
  AssertFatal(sched != NULL, "aligned_alloc failed\n");
  memset(sched, 0, sizeof(*sched));
  nfapi_nr_dl_tti_request_body_t *dl_req = &sched->DL_req.dl_tti_request_body;
  dl_req->nPDUs = 1;
  dl_req->dl_tti_pdu_list[0].PDUType = NFAPI_NR_DL_TTI_CSI_RS_PDU_TYPE;
  dl_req->dl_tti_pdu_list[0].PDUSize = sizeof(dl_req->dl_tti_pdu_list[0]);
  dl_req->dl_tti_pdu_list[0].csi_rs_pdu.csi_rs_pdu_rel15 = csi_pdu;
  phy_procedures_gNB_TX(gNB, &sched->DL_req, &sched->TX_req, &sched->UL_dci_req, frame, slot);

  /* Keep the generated grid: nr_tx_rotation_and_ofdm_mod() phase compensates txdataF in place, and the UE
     estimates the channel against the unrotated sequence it regenerates itself. */
  c16_t(*txF)[fp->samples_per_slot_wCP] = calloc_or_fail(ports, sizeof(*txF));
  c16_t *txd[NR_MAX_CSI_PORTS];
  for (i = 0; i < ports; i++) {
    memcpy(txF[i], gNB->common_vars.txdataF[i], fp->samples_per_slot_wCP * sizeof(**txF));
    txd[i] = txdata[i] + slot_offset;
  }
  nr_tx_rotation_and_ofdm_mod(slot, fp, ports, gNB->common_vars.txdataF, txd, link_type_dl, was_symbol_used, false);

  double ts = 1.0 / (fp->subcarrier_spacing * ofdm_symbol_size);

  // Compare UE RSRP with the expected received power for each channel realization.

  time_stats_t csi_rx_stats = {0};

  /* The UE only estimates the rank of a 2x2 channel, and only computes a PMI, hence a precoded SINR and a
     CQI, for a rank 1 channel of at most 8 ports (TS 38.214 section 5.2.2.2.1). Any other geometry reports
     rank 1 without estimating it. */

  ret = 0;
  for (SNR = snr0; SNR <= snr1 && !stop; SNR += snr_step) {
    reset_meas(&csi_rx_stats);
    double rsrp_err = 0;
    int rsrp_count = 0;
    int ri_count[NR_MAX_NB_LAYERS] = {0};
    int invalid_pmi_count = 0;
    for (trial = 0; trial < n_trials && !stop; trial++) {
      //----------- Apply the propagation channel ----------------------------
      for (i = 0; i < slot_length; i++) {
        for (int aa = 0; aa < ports; aa++) {
          s_re[aa][i] = (double)txdata[aa][slot_offset + i].r;
          s_im[aa][i] = (double)txdata[aa][slot_offset + i].i;
        }
      }
      // multipath_channel() draws a new realization before convolving, so chan->ch is the channel it applied
      multipath_channel(chan, s_re, s_im, r_re, r_im, slot_length, 0, (n_trials == 1) ? 1 : 0);

      //----------- Noiseless received grid of that realization ----------------
      double signal_power = 0;
      int signal_res = 0;
      for (int cdm_id = 0; cdm_id < mapping.size; cdm_id++) {
        for (int rb = csi_start_rb; rb < csi_start_rb + csi_num_rb; rb++) {
          // for freq density 0.5 checks if even or odd RB
          if (csi_density <= 1 && csi_density != (rb % 2))
            continue;
          for (int kp = 0; kp <= mapping.kprime; kp++) {
            const int k = rb * NR_NB_SC_PER_RB + mapping.koverline[cdm_id] + kp;
            struct complexd h[n_rx][ports];
            for (int aarx = 0; aarx < n_rx; aarx++)
              for (int p = 0; p < ports; p++)
                h[aarx][p] = channel_response(chan, p, aarx, k, dc_subcarrier, ofdm_symbol_size);
            for (int lp = 0; lp <= mapping.lprime; lp++) {
              const int offset = (mapping.loverline[cdm_id] + lp) * ofdm_symbol_size + k;
              for (int aarx = 0; aarx < n_rx; aarx++) {
                c64_t acc = {0};
                for (int p = 0; p < ports; p++) {
                  acc.r += txF[p][offset].r * h[aarx][p].r - txF[p][offset].i * h[aarx][p].i;
                  acc.i += txF[p][offset].r * h[aarx][p].i + txF[p][offset].i * h[aarx][p].r;
                }
                signal_power += acc.r * acc.r + acc.i * acc.i;
              }
              signal_res++;
            }
          }
        }
      }
      AssertFatal(signal_res > 0, "the CSI-RS resource has no resource element\n");
      // SNR is the ratio of the received CSI-RS power to the noise power, both per resource element. The DFT
      // of nr_slot_fep() preserves energy, so that noise power is the time domain one add_noise() applies.
      const double mean_signal = signal_power / (signal_res * n_rx);
      const double sigma = mean_signal / pow(10.0, SNR / 10.0);

      //----------- Add noise ----------------------------
      add_noise(rxdata,
                (const double **)r_re,
                (const double **)r_im,
                sigma, // noise power
                slot_length,
                slot_offset,
                ts,
                0, // delay
                0, // pdu_bit_map
                0, // PTRS_BITMAP,
                n_rx);

      //----------- UE RX CSI-RS procedures ---------------------
      UE_nr_rxtx_proc_t proc = {.frame_rx = frame, .frame_tx = frame, .nr_slot_rx = slot, .nr_slot_tx = slot};
      csi_report_valid = false;
      start_meas(&csi_rx_stats);
      for (int l = 0; l < fp->symbols_per_slot; l++)
        if (was_symbol_used[l])
          nr_slot_fep(UE, fp, frame, slot, l, rxdataF, link_type_dl, 0, rxdata);
      nr_ue_csi_rs_procedures(UE, &proc, (const c16_t(*)[fp->samples_per_slot_wCP])rxdataF, &csi_config_pdu, trs_estimates, 0, -1);
      stop_meas(&csi_rx_stats);

      //----------- CSI report ---------------------
      if (csi_meas_bitmap != 0)
        AssertFatal(csi_report_valid, "the UE did not report any CSI measurement\n");
      if (csi_meas_bitmap & 1) {
        /* RSRP is the mean received power per CSI-RS resource element, noise included, converted to dBm the
           way nr_get_csi_rs_signal() does so that the comparison is of the measurement, not of the dB scale. */
        const double expected_rsrp = mean_signal + sigma;
        const double expected_dBm = dB_fixed(expected_rsrp) + 30 - SQ15_SQUARED_NORM_FACTOR_DB - dB_fixed(ofdm_symbol_size);
        rsrp_err += fabs(csi_report.rsrp_dBm - expected_dBm);
        rsrp_count++;
        if (n_trials == 1)
          printf("RSRP %d dBm (expected %.1f dBm)\n", csi_report.rsrp_dBm, expected_dBm);
      }
      // Measurement bitmap: bit 1 requests RI, bit 3 PMI, and bit 4 CQI.
      if (csi_meas_bitmap & 2) {
        AssertFatal(check_ri(&csi_report, &csi_config_pdu, ports, n_rx),
                    "Invalid reported rank %d\n",
                    csi_report.rank_indicator + 1);
        ri_count[csi_report.rank_indicator]++;
      }
      if (csi_meas_bitmap & 16)
        check_cqi(&csi_report);
      if ((csi_meas_bitmap & 8) && !check_pmi(&csi_report, &csi_config_pdu, ports))
        invalid_pmi_count++;
    } // trial loop

    char rsrp_summary[128] = "";
    char ri_summary[256] = "";
    if (rsrp_count > 0) {
      const double mean_err = rsrp_err / rsrp_count;
      snprintf(rsrp_summary, sizeof(rsrp_summary), ", RSRP error %.1f dB (tolerance %.1f dB)", mean_err, rsrp_tol_dB);
      if (mean_err > rsrp_tol_dB)
        ret = 1;
    }
    if (csi_meas_bitmap & 2) {
      snprintf(ri_summary, sizeof(ri_summary), ", rank");
      for (int rank = 0; rank < NR_MAX_NB_LAYERS; rank++)
        if (ri_count[rank] > 0) {
          size_t summary_length = strlen(ri_summary);
          snprintf(ri_summary + summary_length, sizeof(ri_summary) - summary_length, " %d (%d)", rank + 1, ri_count[rank]);
        }
    }
    printf("SNR %.1f dB%s%s\n", SNR, rsrp_summary, ri_summary);
    if (invalid_pmi_count > 0) {
      fprintf(stderr, "Invalid %d-port PMI in %d trials\n", ports, invalid_pmi_count);
      ret = 1;
    }
    if (print_perf == 1) {
      printf("\nUE RX\n");
      printStatIndent(&csi_rx_stats, "RX CSI-RS time (FEP + channel estimation + reporting)");
      printf("\n");
    }
  } // SNR loop

  if (stop)
    ret = 1;
  printf("*************\n");
  printf("CSI-RS test %s\n", ret == 0 ? "OK" : "FAILED");
  printf("*************\n");

  // free memory
  for (i = 0; i < ports; i++) {
    free(s_re[i]);
    free(s_im[i]);
    free(txdata[i]);
  }
  free(s_re);
  free(s_im);
  free(sched);

  for (i = 0; i < n_rx; i++) {
    free(r_re[i]);
    free(r_im[i]);
  }
  free(r_re);
  free(r_im);
  free(rxdataF);
  free(txF);
  free(trs_estimates);
  free_channel_desc_scm(chan);

  free_config_request(&gNB->gNB_config);

  phy_free_nr_gNB(gNB);
  free(gNB->RU_list[0]);
  free(gNB);
  term_nr_ue_signal(UE);
  free(UE);

  return ret;
}
