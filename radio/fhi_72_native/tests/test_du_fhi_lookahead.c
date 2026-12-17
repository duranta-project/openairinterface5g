/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#define _GNU_SOURCE
#include <sched.h>
#include <unistd.h>
#include "du_fhi_core.h"
#include "common/config/config_userapi.h"
#include <rte_eal.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

// OAI Linkage Satisfiers
void exit_function(const char *file, const char *function, const int line, const char *s, const int assertflag)
{
  fprintf(stderr, "Error at %s:%s:%d - %s\n", file, function, line, s ? s : "None");
  exit(1);
}
configmodule_interface_t *uniqCfg = NULL;

#include "log.h"

static int get_available_core(void)
{
  cpu_set_t cpuset;
  CPU_ZERO(&cpuset);
  if (sched_getaffinity(0, sizeof(cpu_set_t), &cpuset) == -1)
    return -1;
  long num_cpus = sysconf(_SC_NPROCESSORS_ONLN);
  for (int i = 0; i < num_cpus; i++)
    if (CPU_ISSET(i, &cpuset))
      return i;
  return -1;
}

static void test_no_gap_no_duplicate(void *handle, du_fh_config_t cfg, bool cplane_per_symbol)
{
  printf("Testing UL-grant look-ahead, C-Plane per %s: no gaps, no duplicate scheduling...\n", cplane_per_symbol ? "symbol" : "slot");
  const uint64_t grants_per_slot = cplane_per_symbol ? NR_SYMBOLS_PER_SLOT : 1;

  du_fhi_state_t st;
  memset(&st, 0, sizeof(st));
  st.cfg = cfg;
  st.du_fh_handle = handle;
  st.ul_lookahead_slots = 3;
  st.cfg.cplane_per_symbol = cplane_per_symbol;
  int nb_rx = 1;

  // Two frames back, so every UL grant is already late and shows up in ul_grant_too_late. The
  // look-ahead then targets the last slot of a TDD period, a full UL slot.
  int slots_per_frame = 10 << cfg.numerology;
  uint64_t hf;
  uint32_t now_frame, now_slot;
  struct timespec ts;
  du_fh_get_utc_anchor_point(handle, &hf, &now_frame, &now_slot, &ts);
  uint64_t absolute_slot = du_fhi_absolute_slot_number(hf, now_frame, now_slot, slots_per_frame) - 2 * slots_per_frame;
  absolute_slot += 4 - (absolute_slot + st.ul_lookahead_slots) % 5;

  du_tx_scheduler_stats_t tx;
  du_fh_get_stats(handle, NULL, &tx);
  const uint64_t late_before = tx.ul_grant_too_late;
  uint64_t first;
  uint64_t target1 = du_fhi_advance_ul_schedule_lookahead(&st, absolute_slot, nb_rx, &first);
  assert(target1 == absolute_slot + st.ul_lookahead_slots);
  assert(first == target1);
  assert(st.last_scheduled_absolute_slot == target1);
  du_fh_get_stats(handle, NULL, &tx);
  assert(tx.ul_grant_too_late - late_before == grants_per_slot);

  // Same slot again: nothing is scheduled twice and the frontier stays
  uint64_t target2 = du_fhi_advance_ul_schedule_lookahead(&st, absolute_slot, nb_rx, &first);
  assert(target2 == target1);
  assert(first > target2);
  assert(st.last_scheduled_absolute_slot == target1);
  du_fh_get_stats(handle, NULL, &tx);
  assert(tx.ul_grant_too_late - late_before == grants_per_slot);

  // An earlier slot does not move the frontier back
  uint64_t target_back = du_fhi_advance_ul_schedule_lookahead(&st, absolute_slot - 1, nb_rx, &first);
  assert(target_back == target1);
  assert(st.last_scheduled_absolute_slot == target1);

  // Advancing by exactly one slot must advance the frontier by exactly one slot (no gap, no jump)
  uint64_t target3 = du_fhi_advance_ul_schedule_lookahead(&st, absolute_slot + 1, nb_rx, &first);
  assert(target3 == target1 + 1);
  assert(first == target3);
  assert(st.last_scheduled_absolute_slot == target1 + 1);

  // After a delay, catch-up starts after the current slot, not at the old frontier
  uint64_t target4 = du_fhi_advance_ul_schedule_lookahead(&st, absolute_slot + 10, nb_rx, &first);
  assert(target4 == absolute_slot + 10 + st.ul_lookahead_slots);
  assert(first == absolute_slot + 11);

  printf("PASS\n");
}

// Both C-Plane modes on one fronthaul: a DPDK port is set up once per process
static void test_lookahead_modes(void)
{
  char *extra_eal_args[] = {"--no-shconf", "--no-huge", "--no-pci", "--iova-mode=va", "-m", "1024", "--file-prefix=test_du_fhi_lookahead"};

  du_fh_config_t cfg = {.comp_type = FH_COMP_NONE,
                        .numerology = 1,
                        .ru_mac_addrs = {"00:11:22:33:44:66"},
                        .num_ru_mac_addrs = 1,
                        .num_prbs = 106,
                        .mtu = 1500,
                        .dpdk_conf = {.num_dpdk_devices = 1, .dpdk_devices = {"net_null6"}, .extra_eal_args = extra_eal_args, .num_extra_eal_args = 7},
                        .worker_core = get_available_core(),
                        .fdd_mode = false,
                        .tdd_pattern = {.num_dl_slots = 3, .num_ul_slots = 1, .num_dl_symbols = 6, .num_ul_symbols = 4, .tdd_pattern_length_slots = 5},
                        .T1a_cp_dl_min_uS = 100,
                        .T1a_cp_dl_max_uS = 400,
                        .T1a_cp_ul_min_uS = 100,
                        .T1a_cp_ul_max_uS = 400,
                        .T1a_up_min_uS = 50,
                        .T1a_up_max_uS = 200,
                        .Ta4_min_uS = 50,
                        .Ta4_max_uS = 200,
                        .prach_eaxc_offset = 4,
                        .prach_kbar = 2};

  void *handle = du_fh_init(&cfg);
  assert(handle != NULL);

  test_no_gap_no_duplicate(handle, cfg, false);
  test_no_gap_no_duplicate(handle, cfg, true);
  du_fh_cleanup(handle);
}

static void test_beam_lookup(void)
{
  printf("Testing analog beam lookup...\n");
  du_fhi_state_t st;
  memset(&st, 0, sizeof(st));
  assert(du_fhi_beam(&st, 3, 5) == 0); // no analog beamforming
  static uint16_t beams[20 * NR_SYMBOLS_PER_SLOT][2];
  static uint16_t *beam_rows[20 * NR_SYMBOLS_PER_SLOT];
  for (int i = 0; i < 20 * NR_SYMBOLS_PER_SLOT; i++) {
    beams[i][0] = i;
    beams[i][1] = 1000 + i;
    beam_rows[i] = beams[i];
  }
  st.beam_id = beam_rows;
  assert(du_fhi_beam(&st, 3, 5) == 3 * NR_SYMBOLS_PER_SLOT + 5); // antenna 0's beam of that symbol
  printf("PASS\n");
}

static void test_cplane_symbols(void)
{
  printf("Testing the symbols one C-Plane message covers...\n");
  du_fhi_state_t st;
  memset(&st, 0, sizeof(st));
  st.cfg.tdd_pattern = (fh_tdd_pattern_t){.num_dl_slots = 3, .num_ul_slots = 1, .num_dl_symbols = 6, .num_ul_symbols = 4, .tdd_pattern_length_slots = 5};
  assert(du_fhi_cplane_symbols(&st, du_fhi_is_dl_symbol, 0, 0) == 14);
  assert(du_fhi_cplane_symbols(&st, du_fhi_is_ul_symbol, 0, 0) == 0);
  // Mixed slot: 6 DL, 4 guard, 4 UL symbols
  assert(du_fhi_cplane_symbols(&st, du_fhi_is_dl_symbol, 3, 0) == 6);
  assert(du_fhi_cplane_symbols(&st, du_fhi_is_dl_symbol, 3, 6) == 0);
  assert(du_fhi_cplane_symbols(&st, du_fhi_is_ul_symbol, 3, 9) == 0);
  assert(du_fhi_cplane_symbols(&st, du_fhi_is_ul_symbol, 3, 10) == 4);

  // The beam changes at symbol 5
  static uint16_t beams[20 * NR_SYMBOLS_PER_SLOT];
  static uint16_t *beam_rows[20 * NR_SYMBOLS_PER_SLOT];
  for (int i = 0; i < 20 * NR_SYMBOLS_PER_SLOT; i++) {
    beams[i] = i % NR_SYMBOLS_PER_SLOT < 5 ? 1 : 2;
    beam_rows[i] = &beams[i];
  }
  st.beam_id = beam_rows;
  assert(du_fhi_cplane_symbols(&st, du_fhi_is_ul_symbol, 4, 0) == 5);
  assert(du_fhi_cplane_symbols(&st, du_fhi_is_ul_symbol, 4, 5) == 9);

  st.cfg.cplane_per_symbol = true;
  assert(du_fhi_cplane_symbols(&st, du_fhi_is_ul_symbol, 4, 5) == 1);
  assert(du_fhi_cplane_symbols(&st, du_fhi_is_ul_symbol, 3, 9) == 0);
  printf("PASS\n");
}

static void test_hyper_frame_wrap_adjustment(void)
{
  printf("Testing hyper-frame wrap adjustment near the 1023->0 boundary...\n");

  // Ordinary small skew between the query-time anchor and the caller's own frame (matching
  // south_in's Ta4-window lag, or plain scheduling jitter) must never trigger a correction.
  assert(du_fhi_hyper_frame_wrap_adjustment(560, 560) == 0);
  assert(du_fhi_hyper_frame_wrap_adjustment(560, 559) == 0);
  assert(du_fhi_hyper_frame_wrap_adjustment(559, 560) == 0);

  // Anchor has already wrapped to a low frame while the caller still reports a pre-wrap high
  // frame belonging to the previous hyperframe -- subtract 1 to pair it correctly.
  assert(du_fhi_hyper_frame_wrap_adjustment(0, 1023) == -1);
  // Anchor hasn't wrapped yet but the caller already reports the new hyperframe's low frame --
  // add 1 to pair it correctly.
  assert(du_fhi_hyper_frame_wrap_adjustment(1023, 0) == 1);

  int slots_per_frame = 20;
  uint64_t abs_before_wrap = du_fhi_absolute_slot_number(0, 1023, 5, slots_per_frame);
  uint64_t abs_after_wrap = du_fhi_absolute_slot_number(1, 0, 0, slots_per_frame);
  assert(abs_after_wrap > abs_before_wrap);
  printf("PASS\n");
}

int main(int argc, char **argv)
{
  logInit();
  test_lookahead_modes();
  test_cplane_symbols();
  test_hyper_frame_wrap_adjustment();
  test_beam_lookup();
  printf("--- All du_fhi_core look-ahead tests passed ---\n");
  return 0;
}
