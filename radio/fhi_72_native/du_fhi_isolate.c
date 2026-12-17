/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "du_fhi_isolate.h"
#include "du_fhi_config.h"
#include "du_fhi_prach.h"
#include <string.h>
#include <stdlib.h>
#include "common/utils/utils.h"
#include "common/utils/system.h"
#include "common/utils/LOG/log.h"
#include "common/utils/nr/nr_common.h"
#include "openair1/PHY/nr_phy_common/inc/nr_phy_meas.h" // START_MEAS_FULL_SLOT
#include "executables/nr-softmodem.h" // ru_push_tx_job(), wait_free_rx_tti()
#include "PHY/CODING/nrLDPC_coding/nrLDPC_coding_interface.h"

#define DU_FHI_MAX_SCRATCH_PRB 275

// Single instance: the fhi72_transport_t TX callbacks carry no handle
static du_fhi_state_t *g_state = NULL;
static du_fhi_prach_config_t g_prach_cfg;

du_fhi_state_t *du_fhi_init_from_config(du_fh_config_t *cfg)
{
  du_fhi_state_t *st = calloc_or_fail(1, sizeof(*st));
  st->cfg = *cfg;

  // UL grants are scheduled when a slot's UL window has closed, Ta3_max after its end, and must be
  // sent T1a_cp_ul_max before their own slot; one more slot of margin for the processing.
  int slot_duration_uS = 1000 >> cfg->numerology;
  st->ul_lookahead_slots = 1 + (cfg->Ta3_max_uS + cfg->T1a_cp_ul_max_uS + slot_duration_uS - 1) / slot_duration_uS + 1;

  st->du_fh_handle = du_fh_init(cfg);
  if (!st->du_fh_handle) {
    free(st);
    return NULL;
  }
  return st;
}

void du_fhi_cleanup(du_fhi_state_t *st)
{
  if (!st)
    return;
  if (st->du_fh_handle)
    du_fh_cleanup(st->du_fh_handle);
  free(st);
}

/* DL C-Plane goes out with the DL U-Plane, UL C-Plane from the UL look-ahead: only keep the beams */
static void du_fhi_cp(split7_config_t *s7cfg, uint16_t **beam_id, int frame, int slot)
{
  __atomic_store_n(&g_state->beam_id, beam_id, __ATOMIC_RELEASE);
}

static void du_fhi_dl_up(split7_config_t *s7cfg, c16_t **txdataF, int frame, int slot)
{
  du_fhi_state_t *st = g_state;
  START_MEAS_FULL_SLOT(&s7cfg->dl_up, s7cfg->slot_dir[slot], NR_DOWNLINK_SLOT);
  uint64_t hyper_frame = du_fhi_query_hyper_frame(st->du_fh_handle, frame);
  int ofdm_symbol_size = 1 << s7cfg->fftSize;
  int nb_tx = s7cfg->num_tx_bb;

  // du_fh_schedule_dl() takes one section list per call, shared by every antenna of the call
  du_tx_dl_section_t section = {.beam_id = 0, .start_prb = 0, .num_prb = st->cfg.num_prbs, .section_id = 0};
  for (int symbol = 0; symbol < NR_SYMBOLS_PER_SLOT; symbol++) {
    if (!du_fhi_is_dl_symbol(&st->cfg, slot, symbol))
      continue;
    section.beam_id = du_fhi_beam(st, slot, symbol);
    // txdataF holds each symbol in wire order already (first negative subcarrier first)
    uint32_t *symbol_ptrs[DU_FHI_MAX_ANTENNAS];
    for (int ant = 0; ant < nb_tx; ant++)
      symbol_ptrs[ant] = (uint32_t *)&txdataF[ant][symbol * ofdm_symbol_size];
    du_fh_schedule_dl(st->du_fh_handle, symbol_ptrs, nb_tx, fh_absolute_symbol(st->cfg.numerology, hyper_frame, frame, slot, symbol), &section, 1);
  }
  STOP_MEAS_FULL_SLOT(&s7cfg->dl_up, s7cfg->slot_dir[slot], NR_DOWNLINK_SLOT);
}

/* Copies every UL symbol received for abs_slot into rxdataF; older symbols belong to skipped slots */
static void read_ul_slot(du_fhi_state_t *st, const split7_config_t *s7cfg, uint64_t abs_slot, int slot)
{
  int nb_rx = s7cfg->num_rx_bb;
  int num_sc = st->cfg.num_prbs * NR_NB_SC_PER_RB;
  int ofdm_symbol_size = 1 << s7cfg->fftSize;
  int rxdataF_slot_size = NR_SYMBOLS_PER_SLOT * ofdm_symbol_size;
  uint64_t first_symbol = abs_slot * NR_SYMBOLS_PER_SLOT;
  uint64_t last_symbol = first_symbol + NR_SYMBOLS_PER_SLOT - 1;
  uint32_t compact[DU_FHI_MAX_ANTENNAS][DU_FHI_MAX_SCRATCH_PRB * NR_NB_SC_PER_RB];
  uint32_t *compact_ptrs[DU_FHI_MAX_ANTENNAS];
  for (int ant = 0; ant < nb_rx; ant++)
    compact_ptrs[ant] = compact[ant];
  uint64_t symbol_abs;
  while (du_fh_read_ul_iq_upto(st->du_fh_handle, compact_ptrs, nb_rx, last_symbol, &symbol_abs)) {
    if (symbol_abs < first_symbol)
      continue;
    int symbol = symbol_abs - first_symbol;
    for (int ant = 0; ant < nb_rx; ant++) {
      // rxdataF is indexed per RU_RX_SLOT_DEPTH slot and holds symbols in wire order
      c16_t *dst = (c16_t *)&s7cfg->rxdataF[ant][(slot % RU_RX_SLOT_DEPTH) * rxdataF_slot_size + symbol * ofdm_symbol_size];
      const c16_t *src = (const c16_t *)compact[ant];
      if (st->cfg.comp_type == FH_COMP_NONE) {
        // same scaling of uncompressed UL IQ as the vendor path (radio/fhi_72/oaioran.c)
        for (int i = 0; i < num_sc; i++)
          dst[i] = (c16_t){src[i].r >> 2, src[i].i >> 2};
      } else {
        memcpy(dst, src, num_sc * sizeof(*dst));
      }
    }
  }
}

/* split 7.2 FH thread: one event per OTA slot once its UL receive window has closed. Schedules UL grants and
 * PRACH ahead, reads UL data of UL slots into rxdataF, then pushes the TX job. It loads the LDPC coding
 * library within the fronthaul's lifetime, as nr_init.c leaves that to the split 7.2 library: an LDPC
 * offload (AAL) uses the DPDK EAL the fronthaul initializes. */
static void *split7_thread(void *param)
{
  PHY_VARS_gNB *gNB = param;
  split7_config_t *s7cfg = &gNB->fhi72_transport->s7cfg;
  du_fhi_state_t *st = g_state;

  wait_sync("split7_thread");

  // after wait_sync(): UL jobs released while nobody reads them would exhaust the job pool
  AssertFatal(du_fh_start(st->du_fh_handle) == 0, "Could not start the native DU fronthaul\n");

  int ret_loader = load_nrLDPC_coding_interface(NULL, &gNB->nrLDPC_coding_interface, 16 * gNB->max_nb_pusch);
  AssertFatal(ret_loader == 0, "error loading LDPC library\n");

  int nb_rx = s7cfg->num_rx_bb;
  // rxdataF slots still being read by L1 (rx_func() releases them through L1_rx_out)
  bool rx_tti_busy[RU_RX_SLOT_DEPTH] = {false};
  while (!oai_exit) {
    uint64_t abs_slot;
    int skipped = du_fh_wait_slot(st->du_fh_handle, &abs_slot);
    if (skipped < 0)
      break; // the fronthaul was stopped
    if (skipped > 0)
      LOG_W(HW, "DU fronthaul: TTI processing delay detected, skipped %d slot(s)\n", skipped);
    int frame = (abs_slot / s7cfg->slots_per_frame) % 1024;
    int slot = abs_slot % s7cfg->slots_per_frame;

    uint64_t first_slot;
    uint64_t target = du_fhi_advance_ul_schedule_lookahead(st, abs_slot, nb_rx, &first_slot);
    du_fhi_advance_prach_lookahead(st, &g_prach_cfg, first_slot, target, nb_rx);

    if (s7cfg->slot_dir[slot] & NR_UPLINK_SLOT) { // also covers NR_MIXED_SLOT (and FDD)
      if (!wait_free_rx_tti(&gNB->L1_rx_out, rx_tti_busy, frame, slot))
        break; // L1_rx_out aborted: stopping
      START_MEAS_FULL_SLOT(&s7cfg->ul_up, s7cfg->slot_dir[slot], NR_UPLINK_SLOT);
      read_ul_slot(st, s7cfg, abs_slot, slot);
      du_fhi_read_prach(st->du_fh_handle, gNB, abs_slot, st->cfg.numerology);
      STOP_MEAS_FULL_SLOT(&s7cfg->ul_up, s7cfg->slot_dir[slot], NR_UPLINK_SLOT);
    }

    int frame_tx = (slot > s7cfg->slots_per_frame - 1 - s7cfg->sl_ahead) ? (frame + 1) & 1023 : frame;
    int slot_tx = (slot + s7cfg->sl_ahead) % s7cfg->slots_per_frame;
    // no timestamp as 7.2 is a frequency domain interface
    ru_push_tx_job(gNB, frame_tx, slot_tx, frame, slot, 0);
  }

  du_fh_stop(st->du_fh_handle); // prints the statistics

  // wait until the L1 threads have stopped, then free LDPC
  notifiedFIFO_elt_t *res;
  while ((res = pullNotifiedFIFO(&gNB->L1_rx_out)) != NULL)
    delNotifiedFIFO_elt(res);
  free_nrLDPC_coding_interface(&gNB->nrLDPC_coding_interface);
  gNB->nrLDPC_coding_interface = (nrLDPC_coding_interface_t){0}; // phy_free_nr_gNB(): nothing left to shut down

  du_fhi_cleanup(st);
  g_state = NULL;
  LOG_I(HW, "Exiting split7_thread\n");
  return NULL;
}

/* Library entry point (see fhi72_init_t): configures the fronthaul, fills gNB->fhi72_transport, spawns split7_thread() */
__attribute__((__visibility__("default"))) int oran_fhi72_init(struct PHY_VARS_gNB_s *gNB)
{
  fhi72_transport_t *t = gNB->fhi72_transport;
  const split7_config_t *s7cfg = &t->s7cfg;
  const nfapi_nr_config_request_scf_t *ru_config = &gNB->RU_list[0]->config;
  if (ru_config->dbt_config.num_dig_beams > 0 && !ru_config->analog_beamforming_ve.analog_bf_vendor_ext.value) {
    LOG_E(HW, "native DU fronthaul: digital beamforming is not supported\n");
    return -1;
  }
  // One PRACH C-Plane and one PRACH item read per slot
  if (ru_config->prach_config.num_prach_fd_occasions.value > 1) {
    LOG_E(HW, "native DU fronthaul: %d PRACH frequency occasions (msg1-FDM) not supported, 1 only\n", ru_config->prach_config.num_prach_fd_occasions.value);
    return -1;
  }
  du_fh_config_t cfg;
  frequency_range_t prach_freq_range;
  if (get_du_fh_options(&cfg, s7cfg, &prach_freq_range) < 0) {
    LOG_E(HW, "native DU fronthaul: failed to read configuration\n");
    return -1;
  }

  g_prach_cfg.prach_config_index = s7cfg->prach_index;
  g_prach_cfg.freq_range = prach_freq_range;
  g_prach_cfg.prach_info = get_nr_prach_occasion_info_from_index(g_prach_cfg.prach_config_index, prach_freq_range, cfg.fdd_mode ? 0 : 1);
  if (du_fhi_prach_is_long_format(g_prach_cfg.prach_info.format)) {
    // The fronthaul library carries the 139-subcarrier short sequence only
    LOG_E(HW, "native DU fronthaul: long PRACH formats (0-3) are not supported, PRACH configuration index %d\n", g_prach_cfg.prach_config_index);
    return -1;
  }
  g_prach_cfg.freq_start = s7cfg->prach_freq_start;
  g_prach_cfg.fft_size = s7cfg->prach_fftSize;

  // DL is queued sl_ahead slots before its slot, within the TX scheduler's window
  if ((s7cfg->sl_ahead + 1) * NR_SYMBOLS_PER_SLOT > DU_TX_WINDOW_SYMBOLS) {
    LOG_E(HW, "native DU fronthaul: sl_ahead %d slots beyond the %d-symbol TX window\n", s7cfg->sl_ahead, DU_TX_WINDOW_SYMBOLS);
    return -1;
  }
  g_state = du_fhi_init_from_config(&cfg);
  if (!g_state) {
    LOG_E(HW, "native DU fronthaul: du_fhi_init_from_config failed\n");
    return -1;
  }
  // The UL and PRACH C-Plane takes the beams of slots L1 has prepared already, sl_ahead ahead
  if (ru_config->analog_beamforming_ve.analog_bf_vendor_ext.value && g_state->ul_lookahead_slots >= s7cfg->sl_ahead) {
    LOG_E(HW,
          "native DU fronthaul: UL look-ahead of %d slots needs sl_ahead above it for analog beams, sl_ahead %d\n",
          g_state->ul_lookahead_slots,
          s7cfg->sl_ahead);
    du_fhi_cleanup(g_state);
    g_state = NULL;
    return -1;
  }

  t->dl_up = du_fhi_dl_up;
  t->cp = du_fhi_cp;
  threadCreate(&t->pthread, split7_thread, gNB, "split7_thread", gNB->RU_list[0]->ru_thread_core, OAI_PRIORITY_RT_MAX);
  return 0;
}
