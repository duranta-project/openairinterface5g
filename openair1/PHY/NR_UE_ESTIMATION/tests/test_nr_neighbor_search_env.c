/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "test_nr_neighbor_search_env.h"

#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "PHY/defs_nr_UE.h"
#include "PHY/INIT/nr_parms.h"
#include "PHY/INIT/nr_phy_init.h"
#include "PHY/MODULATION/nr_modulation.h"
#include "PHY/NR_REFSIG/nr_refsig.h"
#include "PHY/NR_REFSIG/ss_pbch_nr.h"
#include "PHY/NR_TRANSPORT/nr_transport_proto.h"
#include "PHY/NR_TRANSPORT/nr_ulsch.h"
#include "PHY/NR_UE_ESTIMATION/nr_estimation.h"
#include "common/config/config_userapi.h"
#include "common/utils/LOG/log.h"
#include "executables/nr-uesoftmodem.h"
#include "executables/softmodem-common.h"
#include "SCHED_NR_UE/defs.h"
#include "SCHED_NR_UE/harq_nr.h"
#include "openair2/NR_UE_PHY_INTERFACE/NR_IF_Module.h"

// Stubs for what the PHY libraries reference but these tests never reach
softmodem_params_t *get_softmodem_params(void)
{
  static softmodem_params_t p;
  return &p;
}
nrUE_params_t nrUE_params;
nrUE_params_t *get_nrUE_params(void)
{
  return &nrUE_params;
}
configmodule_interface_t *uniqCfg = NULL;
void exit_function(const char *file, const char *function, const int line, const char *s, const int assert)
{
  fprintf(stderr, "exit_function %s:%d %s: %s\n", file, line, function, s);
  abort();
}
openair0_config_t openair0_cfg_g[MAX_CARDS];
int openair0_device_load(openair0_device_t *device, openair0_config_t *openair0_cfg)
{
  return -1;
}
void nr_fill_rx_indication(fapi_nr_rx_indication_t *rx_ind,
                           uint8_t pdu_type,
                           PHY_VARS_NR_UE *ue,
                           int cw_idx,
                           int harq_pid,
                           NR_UE_DLSCH_t *dlsch,
                           const UE_nr_rxtx_proc_t *proc,
                           void *typeSpecific)
{
  AssertFatal(false, "Unexpected RX indication\n");
}
void init_downlink_harq_status(NR_DL_UE_HARQ_t *dl_harq)
{
  AssertFatal(false, "Unexpected HARQ initialization\n");
}
NR_gNB_ULSCH_t new_gNB_ulsch(uint8_t max_ldpc_iterations, uint16_t N_RB_UL)
{
  AssertFatal(false, "Unexpected gNB ULSCH allocation\n");
}
void free_gNB_ulsch(NR_gNB_ULSCH_t *ulsch, uint16_t N_RB_UL)
{
  AssertFatal(false, "Unexpected gNB ULSCH release\n");
}

#define SSB_ARFCN 641280
#define SNR_DB 20.0

struct neighbor_test_frame {
  c16_t *samples;
};

struct neighbor_test_ue {
  PHY_VARS_NR_UE *ue;
};

static NR_DL_FRAME_PARMS fp;

#define MAX_REPORTS 64
static struct {
  uint16_t pci;
  int rsrp_dBm;
} reports[MAX_REPORTS];
static int num_reports;

static void capture_meas_ind(module_id_t module_id,
                             uint32_t gNB_index,
                             uint16_t Nid_cell,
                             bool csi_meas,
                             bool is_neighboring_cell,
                             int rsrp_dBm)
{
  if (is_neighboring_cell && num_reports < MAX_REPORTS) {
    reports[num_reports].pci = Nid_cell;
    reports[num_reports].rsrp_dBm = rsrp_dBm;
    num_reports++;
  }
}

static nr_ue_if_module_t if_inst = {.meas_ind = capture_meas_ind};

void neighbor_test_init(void)
{
  load_dftslib(); // also loads the config module and calls logInit()
  set_glog(OAILOG_WARNING);
  const nrUE_cell_params_t cell = {.band = 78, .rf_frequency = 3319680000ULL, .numerology = 1, .N_RB_DL = 106, .ssb_start = 516};
  nr_init_frame_parms_ue_sa(&fp, &cell);
  fp.nb_antennas_rx = 1;
  fp.nb_antennas_tx = 1;
  fp.ofdm_offset_divisor = 8;
  fp.Nid_cell = NEIGHBOR_TEST_SERVING_PCI;
  init_symbol_rotation(&fp);
  init_timeshift_rotation(fp.ofdm_symbol_size,
                          fp.N_RB_DL * NR_NB_SC_PER_RB,
                          fp.nb_prefix_samples,
                          fp.ofdm_offset_divisor,
                          fp.timeshift_symbol_rotation);
  nr_generate_modulation_table(); // QPSK table of the PBCH DM-RS generator
}

void neighbor_test_seed(unsigned seed)
{
  srand(seed);
}

int neighbor_test_slots_per_frame(void)
{
  return fp.slots_per_frame;
}

int neighbor_test_meas_period_ms(void)
{
  return NR_UE_MEAS_PERIOD_MS;
}

// Samples of the received frame, with headroom past its end for the measurement buffer of the last slot
static int frame_buffer_size(void)
{
  return fp.samples_per_frame + 2 * fp.samples_per_slot0;
}

static double gaussian(void)
{
  // Box-Muller on a seeded rand() for reproducible noise
  const double u1 = (rand() + 1.0) / ((double)RAND_MAX + 2.0);
  const double u2 = (rand() + 1.0) / ((double)RAND_MAX + 2.0);
  return sqrt(-2 * log(u1)) * cos(2 * M_PI * u2);
}

neighbor_test_frame_t *neighbor_test_generate_frame(const neighbor_test_cell_t *cells, int num_cells)
{
  const int size = frame_buffer_size();
  double *re = calloc_or_fail(size, sizeof(*re));
  double *im = calloc_or_fail(size, sizeof(*im));
  double ssb_energy = 0;
  int ssb_samples = 0;

  for (int c = 0; c < num_cells; c++) {
    const neighbor_test_cell_t *cell = &cells[c];
    nfapi_nr_config_request_scf_t cfg = {.cell_config.phy_cell_id.value = cell->pci};
    c16_t *txdataF = malloc16_clear(NR_N_SYMBOLS_SSB * fp.ofdm_symbol_size * sizeof(c16_t));
    // default gNB TX amplitude
    nr_generate_pss(txdataF, AMP, 0, &cfg, &fp);
    nr_generate_sss(txdataF, AMP, 0, cell->pci, &fp);
    nr_generate_pbch_dmrs(nr_gold_pbch(fp.Lmax, cell->pci, 0, cell->ssb_index), txdataF, AMP, 0, &cfg, &fp);

    const int abs_symbol = nr_get_ssb_start_symbol(&fp, cell->ssb_index);
    const int slot = abs_symbol / fp.symbols_per_slot;
    const double gain = pow(10, cell->gain_dB / 20);
    c16_t *time = malloc16(2 * fp.ofdm_symbol_size * sizeof(c16_t));
    for (int s = 0; s < NR_N_SYMBOLS_SSB; s++) {
      const int symbol = abs_symbol % fp.symbols_per_slot + s;
      const int start = get_samples_slot_timestamp(&fp, slot) + get_samples_symbol_timestamp(&fp, slot, symbol) + cell->delay;
      const int len = get_samples_symbol_duration(&fp, slot, symbol, 1);
      nr_ofdm_mod_symbol(&fp, fp.symbol_rotation[link_type_dl], fp.N_RB_DL, slot, symbol, txdataF + s * fp.ofdm_symbol_size, time);
      for (int i = 0; i < len; i++) {
        re[start + i] += gain * time[i].r;
        im[start + i] += gain * time[i].i;
        if (c == 0) {
          ssb_energy += (double)time[i].r * time[i].r + (double)time[i].i * time[i].i;
          ssb_samples++;
        }
      }
    }
    free(time);
    free(txdataF);
  }

  // Noise referred to the first cell
  const double sigma = ssb_samples ? sqrt(ssb_energy / ssb_samples / pow(10, SNR_DB / 10) / 2) : 1;
  neighbor_test_frame_t *frame = calloc_or_fail(1, sizeof(*frame));
  frame->samples = malloc16(size * sizeof(c16_t));
  for (int i = 0; i < size; i++)
    frame->samples[i] = (c16_t){.r = lround(re[i] + sigma * gaussian()), .i = lround(im[i] + sigma * gaussian())};
  free(re);
  free(im);
  return frame;
}

void neighbor_test_free_frame(neighbor_test_frame_t *frame)
{
  free(frame->samples);
  free(frame);
}

neighbor_test_ue_t *neighbor_test_new_ue(void)
{
  neighbor_test_ue_t *t = calloc_or_fail(1, sizeof(*t));
  t->ue = calloc_or_fail(1, sizeof(*t->ue));
  t->ue->frame_parms = fp;
  t->ue->if_inst = &if_inst;
  init_phy_nr_measurements(t->ue);
  return t;
}

void neighbor_test_free_ue(neighbor_test_ue_t *ue)
{
  free(ue->ue);
  free(ue);
}

void neighbor_test_add_neighbor(neighbor_test_ue_t *ue, int idx, int pci)
{
  fapi_nr_neighboring_cell_t *cell = &ue->ue->nrUE_config.meas_config.nr_neighboring_cell[idx];
  cell->active = 1;
  cell->ssb_freq = SSB_ARFCN;
  cell->Nid_cell = pci;
  cell->Nid_cell_was_configured = pci != -1;
}

void neighbor_test_set_measured(neighbor_test_ue_t *ue, int idx, int ssb_slot, int last_meas_slot)
{
  neighboring_cell_info_t *info = &ue->ue->measurements.neighboring_cell_info[idx];
  info->pss_search_length = fp.samples_per_slot_wCP;
  info->ssb_slot = ssb_slot;
  info->last_meas_slot = last_meas_slot;
}

neighbor_test_cell_state_t neighbor_test_cell_state(const neighbor_test_ue_t *ue, int idx)
{
  const neighboring_cell_info_t *info = &ue->ue->measurements.neighboring_cell_info[idx];
  return (neighbor_test_cell_state_t){.valid_meas = info->valid_meas, .ssb_slot = info->ssb_slot, .consec_fail = info->consec_fail};
}

// Same buffer as create_meas_task_args() in phy_procedures_nr_ue.c: the slot, with headroom for the SSB symbols
static nr_meas_task_args_t *meas_args(neighbor_test_ue_t *ue, const neighbor_test_frame_t *frame, int frame_rx, int slot)
{
  const uint32_t rxdata_size = fp.samples_per_slot_wCP + NR_N_SYMBOLS_SSB * (fp.ofdm_symbol_size + fp.nb_prefix_samples);
  nr_meas_task_args_t *args = malloc_or_fail(sizeof(*args) + rxdata_size * sizeof(c16_t));
  args->proc = (UE_nr_rxtx_proc_t){.frame_rx = frame_rx, .nr_slot_rx = slot};
  args->ue = ue->ue;
  args->nb_ant = 1;
  args->rxdata_size = rxdata_size;
  memcpy(args->rxdata_ant, frame->samples + get_samples_slot_timestamp(&fp, slot), rxdata_size * sizeof(c16_t));
  return args;
}

void neighbor_test_blind_search(neighbor_test_ue_t *ue, const neighbor_test_frame_t *frame, int frame_rx, int slot)
{
  ue->ue->measurements.search_new_cells_pending = true;
  nr_ue_search_new_neighboring_cell(meas_args(ue, frame, frame_rx, slot));
}

uint64_t neighbor_test_found_pcis(const neighbor_test_ue_t *ue)
{
  uint64_t found = 0;
  for (int i = 0; i < NUMBER_OF_NEIGHBORING_CELLS_MAX; i++) {
    const fapi_nr_neighboring_cell_t *cell = &ue->ue->nrUE_config.meas_config.nr_neighboring_cell[i];
    if (cell->active && cell->Nid_cell != (uint16_t)-1)
      found |= cell->Nid_cell < 63 ? 1ULL << cell->Nid_cell : 1ULL << 63;
  }
  return found;
}

void neighbor_test_measure(neighbor_test_ue_t *ue, const neighbor_test_frame_t *frame, int frame_rx, int slot)
{
  num_reports = 0;
  ue->ue->measurements.meas_request_pending = true;
  nr_ue_meas_neighboring_cell(meas_args(ue, frame, frame_rx, slot));
}

int neighbor_test_reported_rsrp(int pci)
{
  for (int i = num_reports - 1; i >= 0; i--)
    if (reports[i].pci == pci)
      return reports[i].rsrp_dBm;
  return NEIGHBOR_TEST_NO_REPORT;
}

bool neighbor_test_meas_due(const neighbor_test_ue_t *ue, int idx, int frame, int slot)
{
  return nr_neighbor_meas_due(ue->ue, idx, frame, slot);
}
