/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include <stdio.h>
#include <stdint.h>
#include <assert.h>
#include <string.h>
#include <unistd.h>
#include <rte_common.h>
#include <rte_eal.h>
#include <rte_mbuf.h>
#include <rte_ether.h>
#include <rte_byteorder.h>
#include "xran_pkt_api.h"
#include "du_packet_processor.h"
#include "fh_symbol.h"

#include "log.h"
#include "common/config/config_userapi.h"

// OAI Linkage Satisfiers
void exit_function(const char *file, const char *function, const int line, const char *s, const int assertflag)
{
  fprintf(stderr, "Error at %s:%s:%d - %s\n", file, function, line, s ? s : "None");
  exit(1);
}
configmodule_interface_t *uniqCfg = NULL;

struct rte_mempool *mp = NULL;

struct xran_eaxcid_config g_eaxcid_config = XRAN_EAXCID_CONFIG_OAI;

void setup_dpdk(int argc, char **argv)
{
  int ret = rte_eal_init(argc, argv);
  assert(ret >= 0);
  logInit();
  mp = rte_pktmbuf_pool_create("test_pool_du", 1024, 0, 0, 10000, rte_socket_id());
  assert(mp != NULL);
}

void test_basic_round_trip()
{
  printf("Testing basic round trip...\n");
  int mu = 1;
  void *ctx = init_du_packet_processor(mu, 273, 100, 300, 2, 0, 5, false, 1500, 0, 0, g_eaxcid_config);
  assert(ctx != NULL);

  uint64_t current_sym = 1035;
  // The expectation goes out with the UL grant, before the symbol's OTA
  du_packet_processor_handle_absolute_symbol_tick(ctx, current_sym - 12);

  uint64_t target_sym = current_sym - 5; // Arrived delayed by 5 symbols (within 3..10 range since 100-300uS is 3-8 symbols roughly. Wait! 100uS / 35.7uS = 2.8 -> 2 symbols? 300uS / 35.7uS = 8.4 -> 8 symbols. Let's trace it carefully.)
  // 30kHz, slot=500us, symbol = 500/14 = 35.7uS
  // Ta4_min = 100uS -> 100/35.7 = 2.8 -> 2
  // Ta4_max = 300uS -> 300/35.7 = 8.4 -> 8
  // So diff must be between 2 and 8 symbols.
  target_sym = current_sym - 5;

  du_packet_processor_expect_ul_symbol(ctx, target_sym, 0, 0, 0, 1, FH_COMP_NONE, 16);
  du_packet_processor_handle_absolute_symbol_tick(ctx, current_sym);

  int num_symbols_per_frame = 10 * 2 * 14;
  int frameId = (target_sym / num_symbols_per_frame) % 256;
  int slot_in_frame = (target_sym % num_symbols_per_frame) / 14;
  int startSymbolId = target_sym % 14;

  struct rte_mbuf *u_mbuf = rte_pktmbuf_alloc(mp);
  struct xran_ecpri_hdr *u_ecpri = (struct xran_ecpri_hdr *)rte_pktmbuf_append(u_mbuf, sizeof(struct xran_ecpri_hdr));
  fill_ecpri_header(u_ecpri, ECPRI_IQ_DATA, sizeof(struct radio_app_common_hdr) + sizeof(struct data_section_hdr) + 1 * 12 * 4, rte_be_to_cpu_16(xran_compose_cid(&g_eaxcid_config, 0, 0, 0, 0)), 0);

  struct radio_app_common_hdr *u_app = (struct radio_app_common_hdr *)rte_pktmbuf_append(u_mbuf, sizeof(struct radio_app_common_hdr));
  fill_radio_app_header(u_app, 0, XRAN_DIR_UL, frameId, slot_in_frame, startSymbolId, mu);

  struct data_section_hdr *u_data = (struct data_section_hdr *)rte_pktmbuf_append(u_mbuf, sizeof(struct data_section_hdr));
  fill_data_section_header(u_data, 1, 0, 0);

  uint16_t *iq = (uint16_t *)rte_pktmbuf_append(u_mbuf, 1 * 12 * 4);
  assert(iq != NULL);
  iq[0] = rte_cpu_to_be_16(0xAA55);
  iq[1] = rte_cpu_to_be_16(0xBB66);

  du_packet_processor_handle_uplane_packet(ctx, u_mbuf);

  du_packet_processor_stats_t stats;
  du_packet_processor_get_stats(ctx, &stats);
  assert(stats.uplane_err_early == 0);
  assert(stats.uplane_err_late == 0);

  assert(du_packet_processor_get_ready_ul_job_count(ctx) > 0);

  uint32_t output_iq[273 * 12] = {0};
  uint32_t *rxdataF[4] = {output_iq};
  int frame = -1, slot = -1, symbol = -1;
  uint64_t hyper_frame;
  
  while (du_packet_processor_get_ready_ul_job_count(ctx) > 0) {
    du_packet_processor_read_ul_iq(ctx, rxdataF, 1, &hyper_frame, &frame, &slot, &symbol);
    if (symbol == startSymbolId) {
      break;
    }
  }

  assert(symbol == startSymbolId);
  uint16_t *out_iq = (uint16_t *)output_iq;
  assert(out_iq[0] == 0xAA55);
  assert(out_iq[1] == 0xBB66);

  cleanup_du_packet_processor(ctx);
  printf("Basic round trip passed!\n");
}

void test_multi_fragment_reassembly()
{
  printf("Testing multi fragment reassembly...\n");
  int mu = 1;
  void *ctx = init_du_packet_processor(mu, 273, 100, 300, 2, 0, 5, false, 1500, 0, 0, g_eaxcid_config);
  assert(ctx != NULL);

  uint64_t current_sym = 1035;
  // The expectation goes out with the UL grant, before the symbol's OTA
  du_packet_processor_handle_absolute_symbol_tick(ctx, current_sym - 12);
  uint64_t target_sym = current_sym - 5;

  du_packet_processor_expect_ul_symbol(ctx, target_sym, 0, 0, 0, 10, FH_COMP_NONE, 16);
  du_packet_processor_expect_ul_symbol(ctx, target_sym, 1, 0, 0, 10, FH_COMP_NONE, 16);
  du_packet_processor_handle_absolute_symbol_tick(ctx, current_sym);

  int num_symbols_per_frame = 10 * 2 * 14;
  int frameId = (target_sym / num_symbols_per_frame) % 256;
  int slot_in_frame = (target_sym % num_symbols_per_frame) / 14;
  int startSymbolId = target_sym % 14;

  int initial_ready = du_packet_processor_get_ready_ul_job_count(ctx);

  struct rte_mbuf *u_mbuf1 = rte_pktmbuf_alloc(mp);
  struct xran_ecpri_hdr *u_ecpri1 = (struct xran_ecpri_hdr *)rte_pktmbuf_append(u_mbuf1, sizeof(struct xran_ecpri_hdr));
  fill_ecpri_header(u_ecpri1, ECPRI_IQ_DATA, sizeof(struct radio_app_common_hdr) + sizeof(struct data_section_hdr) + 10 * 12 * 4, rte_be_to_cpu_16(xran_compose_cid(&g_eaxcid_config, 0, 0, 0, 0)), 0);
  struct radio_app_common_hdr *u_app1 = (struct radio_app_common_hdr *)rte_pktmbuf_append(u_mbuf1, sizeof(struct radio_app_common_hdr));
  fill_radio_app_header(u_app1, 0, XRAN_DIR_UL, frameId, slot_in_frame, startSymbolId, mu);
  struct data_section_hdr *u_data1 = (struct data_section_hdr *)rte_pktmbuf_append(u_mbuf1, sizeof(struct data_section_hdr));
  fill_data_section_header(u_data1, 10, 0, 0);
  rte_pktmbuf_append(u_mbuf1, 10 * 12 * 4);
  du_packet_processor_handle_uplane_packet(ctx, u_mbuf1);

  assert(du_packet_processor_get_ready_ul_job_count(ctx) == initial_ready); // Not ready yet

  struct rte_mbuf *u_mbuf2 = rte_pktmbuf_alloc(mp);
  struct xran_ecpri_hdr *u_ecpri2 = (struct xran_ecpri_hdr *)rte_pktmbuf_append(u_mbuf2, sizeof(struct xran_ecpri_hdr));
  fill_ecpri_header(u_ecpri2, ECPRI_IQ_DATA, sizeof(struct radio_app_common_hdr) + sizeof(struct data_section_hdr) + 10 * 12 * 4, rte_be_to_cpu_16(xran_compose_cid(&g_eaxcid_config, 0, 0, 0, 1)), 0);
  struct radio_app_common_hdr *u_app2 = (struct radio_app_common_hdr *)rte_pktmbuf_append(u_mbuf2, sizeof(struct radio_app_common_hdr));
  fill_radio_app_header(u_app2, 0, XRAN_DIR_UL, frameId, slot_in_frame, startSymbolId, mu);
  struct data_section_hdr *u_data2 = (struct data_section_hdr *)rte_pktmbuf_append(u_mbuf2, sizeof(struct data_section_hdr));
  fill_data_section_header(u_data2, 10, 0, 0);
  rte_pktmbuf_append(u_mbuf2, 10 * 12 * 4);
  du_packet_processor_handle_uplane_packet(ctx, u_mbuf2);

  assert(du_packet_processor_get_ready_ul_job_count(ctx) > initial_ready); // Now ready!

  uint32_t output_iq1[273 * 12] = {0};
  uint32_t output_iq2[273 * 12] = {0};
  uint32_t *rxdataF[4] = {output_iq1, output_iq2, NULL, NULL};
  int frame = -1, slot = -1, symbol = -1;
  uint64_t hyper_frame;
  while (du_packet_processor_get_ready_ul_job_count(ctx) > 0) {
    du_packet_processor_read_ul_iq(ctx, rxdataF, 2, &hyper_frame, &frame, &slot, &symbol);
    if (symbol == startSymbolId) break;
  }
  assert(symbol == startSymbolId);

  cleanup_du_packet_processor(ctx);
  printf("Multi fragment reassembly passed!\n");
}

void test_early_rejection()
{
  printf("Testing early rejection...\n");
  int mu = 1;
  void *ctx = init_du_packet_processor(mu, 273, 100, 300, 2, 0, 5, false, 1500, 0, 0, g_eaxcid_config);
  assert(ctx != NULL);
  
  uint64_t current_sym = 1035;
  // The expectation goes out with the UL grant, before the symbol's OTA
  du_packet_processor_handle_absolute_symbol_tick(ctx, current_sym - 12);
  
  uint64_t target_sym = current_sym - 1; // diff = 1 (too early, min is 2)
  du_packet_processor_expect_ul_symbol(ctx, target_sym, 0, 0, 0, 1, FH_COMP_NONE, 16);
  du_packet_processor_handle_absolute_symbol_tick(ctx, current_sym);
  
  int num_symbols_per_frame = 10 * 2 * 14;
  int frameId = (target_sym / num_symbols_per_frame) % 256;
  int slot_in_frame = (target_sym % num_symbols_per_frame) / 14;
  int startSymbolId = target_sym % 14;

  struct rte_mbuf *u_mbuf = rte_pktmbuf_alloc(mp);
  struct xran_ecpri_hdr *u_ecpri = (struct xran_ecpri_hdr *)rte_pktmbuf_append(u_mbuf, sizeof(struct xran_ecpri_hdr));
  fill_ecpri_header(u_ecpri, ECPRI_IQ_DATA, sizeof(struct radio_app_common_hdr) + sizeof(struct data_section_hdr) + 1 * 12 * 4, rte_be_to_cpu_16(xran_compose_cid(&g_eaxcid_config, 0, 0, 0, 0)), 0);
  struct radio_app_common_hdr *u_app = (struct radio_app_common_hdr *)rte_pktmbuf_append(u_mbuf, sizeof(struct radio_app_common_hdr));
  fill_radio_app_header(u_app, 0, XRAN_DIR_UL, frameId, slot_in_frame, startSymbolId, mu);
  struct data_section_hdr *u_data = (struct data_section_hdr *)rte_pktmbuf_append(u_mbuf, sizeof(struct data_section_hdr));
  fill_data_section_header(u_data, 1, 0, 0);
  rte_pktmbuf_append(u_mbuf, 1 * 12 * 4);

  du_packet_processor_handle_uplane_packet(ctx, u_mbuf);

  du_packet_processor_stats_t stats;
  du_packet_processor_get_stats(ctx, &stats);
  assert(stats.uplane_err_early == 1);
  assert(stats.uplane_err_late == 0);

  cleanup_du_packet_processor(ctx);
  printf("Early rejection passed!\n");
}

void test_late_rejection()
{
  printf("Testing late rejection...\n");
  int mu = 1;
  void *ctx = init_du_packet_processor(mu, 273, 100, 300, 2, 0, 5, false, 1500, 0, 0, g_eaxcid_config);
  assert(ctx != NULL);
  
  uint64_t current_sym = 1035;
  // The expectation goes out with the UL grant, before the symbol's OTA
  du_packet_processor_handle_absolute_symbol_tick(ctx, current_sym - 12);
  
  uint64_t target_sym = current_sym - 10; // diff = 10 (too late, max is 8)
  du_packet_processor_expect_ul_symbol(ctx, target_sym, 0, 0, 0, 1, FH_COMP_NONE, 16);
  du_packet_processor_handle_absolute_symbol_tick(ctx, current_sym);
  
  int num_symbols_per_frame = 10 * 2 * 14;
  int frameId = (target_sym / num_symbols_per_frame) % 256;
  int slot_in_frame = (target_sym % num_symbols_per_frame) / 14;
  int startSymbolId = target_sym % 14;

  struct rte_mbuf *u_mbuf = rte_pktmbuf_alloc(mp);
  struct xran_ecpri_hdr *u_ecpri = (struct xran_ecpri_hdr *)rte_pktmbuf_append(u_mbuf, sizeof(struct xran_ecpri_hdr));
  fill_ecpri_header(u_ecpri, ECPRI_IQ_DATA, sizeof(struct radio_app_common_hdr) + sizeof(struct data_section_hdr) + 1 * 12 * 4, rte_be_to_cpu_16(xran_compose_cid(&g_eaxcid_config, 0, 0, 0, 0)), 0);
  struct radio_app_common_hdr *u_app = (struct radio_app_common_hdr *)rte_pktmbuf_append(u_mbuf, sizeof(struct radio_app_common_hdr));
  fill_radio_app_header(u_app, 0, XRAN_DIR_UL, frameId, slot_in_frame, startSymbolId, mu);
  struct data_section_hdr *u_data = (struct data_section_hdr *)rte_pktmbuf_append(u_mbuf, sizeof(struct data_section_hdr));
  fill_data_section_header(u_data, 1, 0, 0);
  rte_pktmbuf_append(u_mbuf, 1 * 12 * 4);

  du_packet_processor_handle_uplane_packet(ctx, u_mbuf);

  du_packet_processor_stats_t stats;
  du_packet_processor_get_stats(ctx, &stats);
  assert(stats.uplane_err_early == 0);
  assert(stats.uplane_err_late == 1);

  cleanup_du_packet_processor(ctx);
  printf("Late rejection passed!\n");
}

void test_window_eviction()
{
  printf("Testing window eviction...\n");
  int mu = 1;
  void *ctx = init_du_packet_processor(mu, 273, 100, 300, 2, 0, 5, false, 1500, 0, 0, g_eaxcid_config);
  assert(ctx != NULL);
  
  uint64_t current_sym = 1035;
  // The expectation goes out with the UL grant, before the symbol's OTA
  du_packet_processor_handle_absolute_symbol_tick(ctx, current_sym - 12);
  
  uint64_t target_sym = current_sym - 5;
  du_packet_processor_expect_ul_symbol(ctx, target_sym, 0, 0, 0, 10, FH_COMP_NONE, 16);
  du_packet_processor_handle_absolute_symbol_tick(ctx, current_sym);
  int initial_ready = du_packet_processor_get_ready_ul_job_count(ctx);

  // Tick the timer well past Ta4_max_sym_diff (which is 8)
  du_packet_processor_handle_absolute_symbol_tick(ctx, current_sym + 10);
  
  assert(du_packet_processor_get_ready_ul_job_count(ctx) > initial_ready);

  uint32_t output_iq[273 * 12] = {0};
  uint32_t *rxdataF[4] = {output_iq};
  int frame = -1, slot = -1, symbol = -1;
  uint64_t hyper_frame;
  while (du_packet_processor_get_ready_ul_job_count(ctx) > 0) {
    du_packet_processor_read_ul_iq(ctx, rxdataF, 1, &hyper_frame, &frame, &slot, &symbol);
    if (symbol == target_sym % 14) break;
  }
  
  assert(symbol == target_sym % 14);

  cleanup_du_packet_processor(ctx);
  printf("Window eviction passed!\n");
}

void test_fdd_mode()
{
  printf("Testing FDD mode...\n");
  int mu = 1;
  // FDD with no TDD pattern at all, as the driver configures it
  void *ctx = init_du_packet_processor(mu, 273, 100, 300, 0, 0, 0, true, 1500, 0, 0, g_eaxcid_config);
  assert(ctx != NULL);
  
  uint64_t current_sym = 1000;
  // The expectation goes out with the UL grant, before the symbol's OTA
  du_packet_processor_handle_absolute_symbol_tick(ctx, current_sym - 12);
  
  uint64_t target_sym = current_sym - 5;
  du_packet_processor_expect_ul_symbol(ctx, target_sym, 0, 0, 0, 1, FH_COMP_NONE, 16);
  du_packet_processor_handle_absolute_symbol_tick(ctx, current_sym);
  
  int num_symbols_per_frame = 10 * 2 * 14;
  int frameId = (target_sym / num_symbols_per_frame) % 256;
  int slot_in_frame = (target_sym % num_symbols_per_frame) / 14;
  int startSymbolId = target_sym % 14;

  struct rte_mbuf *u_mbuf = rte_pktmbuf_alloc(mp);
  struct xran_ecpri_hdr *u_ecpri = (struct xran_ecpri_hdr *)rte_pktmbuf_append(u_mbuf, sizeof(struct xran_ecpri_hdr));
  fill_ecpri_header(u_ecpri, ECPRI_IQ_DATA, sizeof(struct radio_app_common_hdr) + sizeof(struct data_section_hdr) + 1 * 12 * 4, rte_be_to_cpu_16(xran_compose_cid(&g_eaxcid_config, 0, 0, 0, 0)), 0);
  struct radio_app_common_hdr *u_app = (struct radio_app_common_hdr *)rte_pktmbuf_append(u_mbuf, sizeof(struct radio_app_common_hdr));
  fill_radio_app_header(u_app, 0, XRAN_DIR_UL, frameId, slot_in_frame, startSymbolId, mu);
  struct data_section_hdr *u_data = (struct data_section_hdr *)rte_pktmbuf_append(u_mbuf, sizeof(struct data_section_hdr));
  fill_data_section_header(u_data, 1, 0, 0);
  rte_pktmbuf_append(u_mbuf, 1 * 12 * 4);

  du_packet_processor_handle_uplane_packet(ctx, u_mbuf);

  du_packet_processor_stats_t stats;
  du_packet_processor_get_stats(ctx, &stats);
  assert(stats.ul_tdd_mismatch == 0); // Accepted!

  // Every symbol is UL: closing the windows of the next slot releases one job per symbol
  du_packet_processor_handle_absolute_symbol_tick(ctx, current_sym + 14);
  assert(du_packet_processor_get_ready_ul_job_count(ctx) >= 14);

  cleanup_du_packet_processor(ctx);
  printf("FDD mode passed!\n");
}

void test_tdd_mismatch()
{
  printf("Testing TDD mismatch...\n");
  int mu = 1;
  void *ctx = init_du_packet_processor(mu, 273, 100, 300, 2, 0, 5, false, 1500, 0, 0, g_eaxcid_config);
  assert(ctx != NULL);
  
  uint64_t current_sym = 1000;
  du_packet_processor_handle_absolute_symbol_tick(ctx, current_sym);
  
  uint64_t target_sym = current_sym - 5; 
  // 5 slots pattern. DL: ? UL: 2 slots. Let's make target_sym point to a non-UL symbol.
  // 5 slots * 14 = 70 symbols per pattern. The last 2 slots are UL, meaning last 28 symbols.
  // We want a symbol in the first 42 symbols of the pattern.
  target_sym = (target_sym / 70) * 70 + 10; // definitely DL symbol
  
  // Re-adjust current_sym so diff is 5
  current_sym = target_sym + 5;
  du_packet_processor_handle_absolute_symbol_tick(ctx, current_sym);
  
  du_packet_processor_expect_ul_symbol(ctx, target_sym, 0, 0, 0, 1, FH_COMP_NONE, 16);
  
  int num_symbols_per_frame = 10 * 2 * 14;
  int frameId = (target_sym / num_symbols_per_frame) % 256;
  int slot_in_frame = (target_sym % num_symbols_per_frame) / 14;
  int startSymbolId = target_sym % 14;

  struct rte_mbuf *u_mbuf = rte_pktmbuf_alloc(mp);
  struct xran_ecpri_hdr *u_ecpri = (struct xran_ecpri_hdr *)rte_pktmbuf_append(u_mbuf, sizeof(struct xran_ecpri_hdr));
  fill_ecpri_header(u_ecpri, ECPRI_IQ_DATA, sizeof(struct radio_app_common_hdr) + sizeof(struct data_section_hdr) + 1 * 12 * 4, rte_be_to_cpu_16(xran_compose_cid(&g_eaxcid_config, 0, 0, 0, 0)), 0);
  struct radio_app_common_hdr *u_app = (struct radio_app_common_hdr *)rte_pktmbuf_append(u_mbuf, sizeof(struct radio_app_common_hdr));
  fill_radio_app_header(u_app, 0, XRAN_DIR_UL, frameId, slot_in_frame, startSymbolId, mu);
  struct data_section_hdr *u_data = (struct data_section_hdr *)rte_pktmbuf_append(u_mbuf, sizeof(struct data_section_hdr));
  fill_data_section_header(u_data, 1, 0, 0);
  rte_pktmbuf_append(u_mbuf, 1 * 12 * 4);

  du_packet_processor_handle_uplane_packet(ctx, u_mbuf);

  du_packet_processor_stats_t stats;
  du_packet_processor_get_stats(ctx, &stats);
  assert(stats.ul_tdd_mismatch == 1); // Rejected!

  cleanup_du_packet_processor(ctx);
  printf("TDD mismatch passed!\n");
}

void test_prach_basic()
{
  printf("Testing PRACH basic...\n");
  int mu = 1;
  const int kbar = 10; // the largest that fits 139 subcarriers in 12 PRBs
  void *ctx = init_du_packet_processor(mu, 273, 100, 300, 2, 0, 5, false, 1500, 0, kbar, g_eaxcid_config);
  assert(ctx != NULL);
  
  uint64_t current_sym = 1035;
  du_packet_processor_handle_absolute_symbol_tick(ctx, current_sym);
  
  uint64_t target_sym = current_sym - 5;
  int num_symbols_per_frame = 10 * 2 * 14;
  int frameId = (target_sym / num_symbols_per_frame) % 256;
  int slot_in_frame = (target_sym % num_symbols_per_frame) / 14;
  int startSymbolId = target_sym % 14;
  
  du_packet_processor_expect_prach_occasion(ctx, target_sym, 1, slot_in_frame, 0, 1, 0, 12, FH_COMP_NONE, 16);
  
  struct rte_mbuf *u_mbuf = rte_pktmbuf_alloc(mp);
  struct xran_ecpri_hdr *u_ecpri = (struct xran_ecpri_hdr *)rte_pktmbuf_append(u_mbuf, sizeof(struct xran_ecpri_hdr));
  fill_ecpri_header(u_ecpri, ECPRI_IQ_DATA, sizeof(struct radio_app_common_hdr) + sizeof(struct data_section_hdr) + (kbar + 139 * 2) * 2, rte_be_to_cpu_16(xran_compose_cid(&g_eaxcid_config, 0, 0, 0, 0)), 0);
  struct radio_app_common_hdr *u_app = (struct radio_app_common_hdr *)rte_pktmbuf_append(u_mbuf, sizeof(struct radio_app_common_hdr));
  fill_radio_app_header(u_app, 0, XRAN_DIR_UL, frameId, slot_in_frame, startSymbolId, mu);
  struct data_section_hdr *u_data = (struct data_section_hdr *)rte_pktmbuf_append(u_mbuf, sizeof(struct data_section_hdr));
  fill_data_section_header(u_data, 12, 0, 1);
  
  uint16_t *iq = (uint16_t *)rte_pktmbuf_append(u_mbuf, (kbar + 139 * 2) * 2);
  memset(iq, 0, (kbar + 139 * 2) * 2);
  iq[kbar + 0] = rte_cpu_to_be_16(0x1111);
  iq[kbar + 1] = rte_cpu_to_be_16(0x2222);
  
  du_packet_processor_handle_prach_uplane_packet(ctx, u_mbuf);
  
  du_packet_processor_handle_absolute_symbol_tick(ctx, current_sym + 10);
  
  assert(du_packet_processor_get_ready_prach_job_count(ctx) == 1);
  
  int16_t out_iq[139 * 2] = {0};
  uint64_t hf;
  int f, s, ant, sec;
  du_packet_processor_read_prach_iq(ctx, out_iq, &hf, &f, &s, &ant, &sec);
  
  assert(f == frameId);
  assert(s == slot_in_frame);
  assert(ant == 0);
  assert(sec == 1);
  assert((uint16_t)out_iq[0] == 0x1111);
  assert((uint16_t)out_iq[1] == 0x2222);
  
  cleanup_du_packet_processor(ctx);
  printf("PRACH basic passed!\n");
}

void test_prach_multi_symbol()
{
  printf("Testing PRACH multi symbol...\n");
  int mu = 1;
  const int kbar = 0;
  void *ctx = init_du_packet_processor(mu, 273, 100, 300, 2, 0, 5, false, 1500, 0, kbar, g_eaxcid_config);
  assert(ctx != NULL);
  
  uint64_t current_sym = 1035;
  du_packet_processor_handle_absolute_symbol_tick(ctx, current_sym);
  uint64_t target_sym = current_sym - 5;
  int num_symbols_per_frame = 10 * 2 * 14;
  int frameId = (target_sym / num_symbols_per_frame) % 256;
  int slot_in_frame = (target_sym % num_symbols_per_frame) / 14;
  int startSymbolId = target_sym % 14;
  
  du_packet_processor_expect_prach_occasion(ctx, target_sym, 2, slot_in_frame, 0, 1, 0, 12, FH_COMP_NONE, 16);
  
  for (int i = 0; i < 2; i++) {
    struct rte_mbuf *u_mbuf = rte_pktmbuf_alloc(mp);
    struct xran_ecpri_hdr *u_ecpri = (struct xran_ecpri_hdr *)rte_pktmbuf_append(u_mbuf, sizeof(struct xran_ecpri_hdr));
    fill_ecpri_header(u_ecpri, ECPRI_IQ_DATA, sizeof(struct radio_app_common_hdr) + sizeof(struct data_section_hdr) + 139 * 2 * 2, rte_be_to_cpu_16(xran_compose_cid(&g_eaxcid_config, 0, 0, 0, 0)), 0);
    struct radio_app_common_hdr *u_app = (struct radio_app_common_hdr *)rte_pktmbuf_append(u_mbuf, sizeof(struct radio_app_common_hdr));
    fill_radio_app_header(u_app, 0, XRAN_DIR_UL, frameId, slot_in_frame, startSymbolId + i, mu);
    struct data_section_hdr *u_data = (struct data_section_hdr *)rte_pktmbuf_append(u_mbuf, sizeof(struct data_section_hdr));
    fill_data_section_header(u_data, 12, 0, 1);
    
    uint16_t *iq = (uint16_t *)rte_pktmbuf_append(u_mbuf, 139 * 2 * 2);
    memset(iq, 0, 139 * 2 * 2);
    iq[0] = rte_cpu_to_be_16(100);
    iq[1] = rte_cpu_to_be_16(200);
    du_packet_processor_handle_prach_uplane_packet(ctx, u_mbuf);
  }
  
  du_packet_processor_handle_absolute_symbol_tick(ctx, current_sym + 10);
  assert(du_packet_processor_get_ready_prach_job_count(ctx) == 1);
  
  int16_t out_iq[139 * 2] = {0};
  du_packet_processor_read_prach_iq(ctx, out_iq, NULL, NULL, NULL, NULL, NULL);
  
  assert(out_iq[0] == 200);
  assert(out_iq[1] == 400);
  
  cleanup_du_packet_processor(ctx);
  printf("PRACH multi symbol passed!\n");
}

void test_prach_missing_symbol()
{
  printf("Testing PRACH missing symbol...\n");
  int mu = 1;
  const int kbar = 0;
  void *ctx = init_du_packet_processor(mu, 273, 100, 300, 2, 0, 5, false, 1500, 0, kbar, g_eaxcid_config);
  assert(ctx != NULL);
  
  uint64_t current_sym = 1035;
  du_packet_processor_handle_absolute_symbol_tick(ctx, current_sym);
  uint64_t target_sym = current_sym - 5;
  int num_symbols_per_frame = 10 * 2 * 14;
  int frameId = (target_sym / num_symbols_per_frame) % 256;
  int slot_in_frame = (target_sym % num_symbols_per_frame) / 14;
  int startSymbolId = target_sym % 14;
  
  du_packet_processor_expect_prach_occasion(ctx, target_sym, 2, slot_in_frame, 0, 1, 0, 12, FH_COMP_NONE, 16);
  
  struct rte_mbuf *u_mbuf = rte_pktmbuf_alloc(mp);
  struct xran_ecpri_hdr *u_ecpri = (struct xran_ecpri_hdr *)rte_pktmbuf_append(u_mbuf, sizeof(struct xran_ecpri_hdr));
  fill_ecpri_header(u_ecpri, ECPRI_IQ_DATA, sizeof(struct radio_app_common_hdr) + sizeof(struct data_section_hdr) + 139 * 2 * 2, rte_be_to_cpu_16(xran_compose_cid(&g_eaxcid_config, 0, 0, 0, 0)), 0);
  struct radio_app_common_hdr *u_app = (struct radio_app_common_hdr *)rte_pktmbuf_append(u_mbuf, sizeof(struct radio_app_common_hdr));
  fill_radio_app_header(u_app, 0, XRAN_DIR_UL, frameId, slot_in_frame, startSymbolId + 1, mu);
  struct data_section_hdr *u_data = (struct data_section_hdr *)rte_pktmbuf_append(u_mbuf, sizeof(struct data_section_hdr));
  fill_data_section_header(u_data, 12, 0, 1);
  uint16_t *iq = (uint16_t *)rte_pktmbuf_append(u_mbuf, 139 * 2 * 2);
  memset(iq, 0, 139 * 2 * 2);
  iq[0] = rte_cpu_to_be_16(100);
  du_packet_processor_handle_prach_uplane_packet(ctx, u_mbuf);
  
  du_packet_processor_handle_absolute_symbol_tick(ctx, current_sym + 10);
  assert(du_packet_processor_get_ready_prach_job_count(ctx) == 1);
  
  int16_t out_iq[139 * 2] = {0};
  du_packet_processor_read_prach_iq(ctx, out_iq, NULL, NULL, NULL, NULL, NULL);
  
  assert(out_iq[0] == 100);
  
  cleanup_du_packet_processor(ctx);
  printf("PRACH missing symbol passed!\n");
}

void test_prach_compressed(bool static_comp)
{
  printf("Testing PRACH compressed, %s compression header...\n", static_comp ? "no" : "with");
  int mu = 1;
  const int kbar = 4;
  void *ctx = init_du_packet_processor(mu, 273, 100, 300, 2, 0, 5, false, 1500, 0, kbar, g_eaxcid_config);
  assert(ctx != NULL);
  if (static_comp)
    du_packet_processor_set_static_compression(ctx);
  
  uint64_t current_sym = 1035;
  du_packet_processor_handle_absolute_symbol_tick(ctx, current_sym);
  uint64_t target_sym = current_sym - 5;
  int num_symbols_per_frame = 10 * 2 * 14;
  int frameId = (target_sym / num_symbols_per_frame) % 256;
  int slot_in_frame = (target_sym % num_symbols_per_frame) / 14;
  int startSymbolId = target_sym % 14;
  int iq_width = 9;
  
  du_packet_processor_expect_prach_occasion(ctx, target_sym, 1, slot_in_frame, 0, 1, 0, 12, FH_COMP_BFP, iq_width);
  
  struct rte_mbuf *u_mbuf = rte_pktmbuf_alloc(mp);
  struct xran_ecpri_hdr *u_ecpri = (struct xran_ecpri_hdr *)rte_pktmbuf_append(u_mbuf, sizeof(struct xran_ecpri_hdr));
  size_t payload_len = FH_COMP_PRB_BYTES(iq_width) * 12;
  fill_ecpri_header(u_ecpri, ECPRI_IQ_DATA, sizeof(struct radio_app_common_hdr) + sizeof(struct data_section_hdr) + sizeof(struct data_section_compression_hdr) + payload_len, rte_be_to_cpu_16(xran_compose_cid(&g_eaxcid_config, 0, 0, 0, 0)), 0);
  
  struct radio_app_common_hdr *u_app = (struct radio_app_common_hdr *)rte_pktmbuf_append(u_mbuf, sizeof(struct radio_app_common_hdr));
  fill_radio_app_header(u_app, 0, XRAN_DIR_UL, frameId, slot_in_frame, startSymbolId, mu);
  
  struct data_section_hdr *u_data = (struct data_section_hdr *)rte_pktmbuf_append(u_mbuf, sizeof(struct data_section_hdr));
  fill_data_section_header(u_data, 12, 0, 1);
  
  if (!static_comp) {
    struct data_section_compression_hdr *comp_hdr = (struct data_section_compression_hdr *)rte_pktmbuf_append(u_mbuf, sizeof(struct data_section_compression_hdr));
    comp_hdr->ud_comp_hdr.ud_comp_meth = FH_COMP_BFP;
    comp_hdr->ud_comp_hdr.ud_iq_width = XRAN_CONVERT_IQWIDTH(iq_width);
    comp_hdr->rsrvd = 0;
  }
  
  int8_t *iq = (int8_t *)rte_pktmbuf_append(u_mbuf, payload_len);
  
  int16_t input_iq[139 * 2] = {0};
  input_iq[0] = 500;
  input_iq[1] = -500;
  fh_compress_prach(FH_COMP_BFP, iq_width, kbar, input_iq, iq);
  
  du_packet_processor_handle_prach_uplane_packet(ctx, u_mbuf);
  
  du_packet_processor_handle_absolute_symbol_tick(ctx, current_sym + 10);
  assert(du_packet_processor_get_ready_prach_job_count(ctx) == 1);
  
  int16_t out_iq[139 * 2] = {0};
  du_packet_processor_read_prach_iq(ctx, out_iq, NULL, NULL, NULL, NULL, NULL);
  
  assert(out_iq[0] > 400 && out_iq[0] < 600);
  assert(out_iq[1] > -600 && out_iq[1] < -400);
  
  cleanup_du_packet_processor(ctx);
  printf("PRACH compressed passed!\n");
}

// A PRACH job of a later slot is kept by the bounded read, not dropped
void test_prach_read_upto()
{
  printf("Testing PRACH bounded read...\n");
  int mu = 1;
  void *ctx = init_du_packet_processor(mu, 273, 100, 300, 2, 0, 5, false, 1500, 0, 0, g_eaxcid_config);
  assert(ctx != NULL);

  // Two one-symbol occasions in consecutive UL slots 3 and 4
  uint64_t slot3 = 1000 * 5 + 3;
  uint64_t first = slot3 * 14;
  uint64_t second = (slot3 + 1) * 14;
  du_packet_processor_handle_absolute_symbol_tick(ctx, first - 1);
  du_packet_processor_expect_prach_occasion(ctx, first, 1, slot3 % 20, 0, 1, 0, 12, FH_COMP_NONE, 16);
  du_packet_processor_expect_prach_occasion(ctx, second, 1, (slot3 + 1) % 20, 0, 2, 0, 12, FH_COMP_NONE, 16);
  // Both windows close
  du_packet_processor_handle_absolute_symbol_tick(ctx, second + 20);
  assert(du_packet_processor_get_ready_prach_job_count(ctx) == 2);

  int16_t out_iq[139 * 2];
  uint64_t start;
  int ant, section;
  // Up to the end of slot 3: the first occasion only
  assert(du_packet_processor_read_prach_iq_upto(ctx, out_iq, first + 13, &start, &ant, &section));
  assert(start == first && section == 1);
  assert(!du_packet_processor_read_prach_iq_upto(ctx, out_iq, first + 13, &start, &ant, &section));
  assert(du_packet_processor_get_ready_prach_job_count(ctx) == 1);
  // The second one is still there for slot 4
  assert(du_packet_processor_read_prach_iq_upto(ctx, out_iq, second + 13, &start, &ant, &section));
  assert(start == second && section == 2);
  assert(du_packet_processor_get_ready_prach_job_count(ctx) == 0);

  cleanup_du_packet_processor(ctx);
  printf("PRACH bounded read passed!\n");
}

// An occasion is refused while the previous one of its slot and antenna is not read, and a PRACH
// packet shorter than its IQ is dropped
void test_prach_unread_and_truncated()
{
  printf("Testing PRACH unread occasion and truncated packet...\n");
  int mu = 1;
  void *ctx = init_du_packet_processor(mu, 273, 100, 300, 2, 0, 5, false, 1500, 0, 0, g_eaxcid_config);
  uint64_t slot3 = 1000 * 5 + 3;
  uint64_t first = slot3 * 14;
  uint64_t next_frame = first + 20 * 14;
  du_packet_processor_handle_absolute_symbol_tick(ctx, first - 1);
  du_packet_processor_expect_prach_occasion(ctx, first, 1, slot3 % 20, 0, 1, 0, 12, FH_COMP_NONE, 16);

  // Claims 12 PRBs, carries 10 subcarriers
  struct rte_mbuf *m = rte_pktmbuf_alloc(mp);
  struct xran_ecpri_hdr *e = (struct xran_ecpri_hdr *)rte_pktmbuf_append(m, sizeof(*e));
  fill_ecpri_header(e, ECPRI_IQ_DATA, sizeof(struct radio_app_common_hdr) + sizeof(struct data_section_hdr) + 40,
                    rte_be_to_cpu_16(xran_compose_cid(&g_eaxcid_config, 0, 0, 0, 0)), 0);
  struct radio_app_common_hdr *a = (struct radio_app_common_hdr *)rte_pktmbuf_append(m, sizeof(*a));
  fill_radio_app_header(a, 0, XRAN_DIR_UL, (first / (20 * 14)) % 256, slot3 % 20, 0, mu);
  fill_data_section_header((struct data_section_hdr *)rte_pktmbuf_append(m, sizeof(struct data_section_hdr)), 12, 0, 1);
  memset(rte_pktmbuf_append(m, 40), 0x55, 40);
  du_packet_processor_handle_absolute_symbol_tick(ctx, first + 3);
  du_packet_processor_handle_prach_uplane_packet(ctx, m);
  du_packet_processor_stats_t stats;
  du_packet_processor_get_stats(ctx, &stats);
  assert(stats.prach_uplane_truncated == 1);

  // Released, not read: the same slot a frame later is refused
  du_packet_processor_handle_absolute_symbol_tick(ctx, next_frame - 1);
  assert(du_packet_processor_get_ready_prach_job_count(ctx) == 1);
  du_packet_processor_expect_prach_occasion(ctx, next_frame, 1, slot3 % 20, 0, 2, 0, 12, FH_COMP_NONE, 16);
  du_packet_processor_get_stats(ctx, &stats);
  assert(stats.prach_expect_unread == 1);

  // The reader gets the first occasion untouched, then the slot is free again
  int16_t out_iq[139 * 2];
  uint64_t start;
  int ant, section;
  assert(du_packet_processor_read_prach_iq_upto(ctx, out_iq, UINT64_MAX, &start, &ant, &section));
  assert(start == first && section == 1 && out_iq[0] == 0);
  du_packet_processor_expect_prach_occasion(ctx, next_frame, 1, slot3 % 20, 0, 2, 0, 12, FH_COMP_NONE, 16);
  du_packet_processor_handle_absolute_symbol_tick(ctx, next_frame + 20);
  assert(du_packet_processor_read_prach_iq_upto(ctx, out_iq, UINT64_MAX, &start, &ant, &section));
  assert(start == next_frame && section == 2);
  du_packet_processor_get_stats(ctx, &stats);
  assert(stats.prach_expect_unread == 1);

  cleanup_du_packet_processor(ctx);
  printf("PRACH unread occasion and truncated packet passed!\n");
}

// One uncompressed PRB of UL U-Plane for absolute_symbol on antenna 0, first I value set to value
static void send_ul_prb(void *ctx, uint64_t absolute_symbol, uint16_t value)
{
  int mu = 1;
  int num_symbols_per_frame = 10 * 2 * 14;
  struct rte_mbuf *m = rte_pktmbuf_alloc(mp);
  struct xran_ecpri_hdr *ecpri = (struct xran_ecpri_hdr *)rte_pktmbuf_append(m, sizeof(struct xran_ecpri_hdr));
  fill_ecpri_header(ecpri, ECPRI_IQ_DATA, sizeof(struct radio_app_common_hdr) + sizeof(struct data_section_hdr) + 12 * 4, rte_be_to_cpu_16(xran_compose_cid(&g_eaxcid_config, 0, 0, 0, 0)), 0);
  struct radio_app_common_hdr *app = (struct radio_app_common_hdr *)rte_pktmbuf_append(m, sizeof(struct radio_app_common_hdr));
  fill_radio_app_header(app,
                        0,
                        XRAN_DIR_UL,
                        (absolute_symbol / num_symbols_per_frame) % 256,
                        (absolute_symbol % num_symbols_per_frame) / 14,
                        absolute_symbol % 14,
                        mu);
  struct data_section_hdr *data = (struct data_section_hdr *)rte_pktmbuf_append(m, sizeof(struct data_section_hdr));
  fill_data_section_header(data, 1, 0, 0);
  uint16_t *iq = (uint16_t *)rte_pktmbuf_append(m, 12 * 4);
  memset(iq, 0, 12 * 4);
  iq[0] = rte_cpu_to_be_16(value);
  du_packet_processor_handle_uplane_packet(ctx, m);
}

// A symbol that completes before an earlier one is not released ahead of it
void test_ul_in_order_release()
{
  printf("Testing UL in-order release...\n");
  void *ctx = init_du_packet_processor(1, 273, 100, 300, 2, 0, 5, false, 1500, 0, 0, g_eaxcid_config);
  assert(ctx != NULL);

  // Symbols 2 and 3 of slot 5003, a UL slot
  uint64_t first = 5003 * 14 + 2;
  uint64_t second = first + 1;
  du_packet_processor_handle_absolute_symbol_tick(ctx, first - 5);
  du_packet_processor_expect_ul_symbol(ctx, first, 0, 0, 0, 1, FH_COMP_NONE, 16);
  du_packet_processor_expect_ul_symbol(ctx, second, 0, 0, 0, 1, FH_COMP_NONE, 16);
  // Both inside their Ta4 window (2 to 8 symbols after OTA)
  du_packet_processor_handle_absolute_symbol_tick(ctx, second + 3);

  uint32_t output_iq[273 * 12];
  uint32_t *rxdataF[1] = {output_iq};
  uint64_t hf;
  int frame, slot, symbol;
  // Empty jobs of the UL symbols before the first one
  while (du_packet_processor_get_ready_ul_job_count(ctx) > 0)
    du_packet_processor_read_ul_iq(ctx, rxdataF, 1, &hf, &frame, &slot, &symbol);

  send_ul_prb(ctx, second, 0x2222);
  assert(du_packet_processor_get_ready_ul_job_count(ctx) == 0); // held back by the first symbol
  send_ul_prb(ctx, first, 0x1111);
  // Both, followed by the empty jobs of the later UL symbols whose OTA has passed
  assert(du_packet_processor_get_ready_ul_job_count(ctx) >= 2);

  du_packet_processor_read_ul_iq(ctx, rxdataF, 1, &hf, &frame, &slot, &symbol);
  assert(symbol == first % 14 && ((uint16_t *)output_iq)[0] == 0x1111);
  du_packet_processor_read_ul_iq(ctx, rxdataF, 1, &hf, &frame, &slot, &symbol);
  assert(symbol == second % 14 && ((uint16_t *)output_iq)[0] == 0x2222);

  cleanup_du_packet_processor(ctx);
  printf("UL in-order release passed!\n");
}

// Expectations the window can no longer or not yet hold are refused and counted
void test_expect_out_of_window()
{
  printf("Testing expectations outside the window...\n");
  void *ctx = init_du_packet_processor(1, 273, 100, 300, 2, 0, 5, false, 1500, 0, 0, g_eaxcid_config);
  assert(ctx != NULL);

  uint64_t now = 5003 * 14;
  du_packet_processor_handle_absolute_symbol_tick(ctx, now);
  du_packet_processor_handle_absolute_symbol_tick(ctx, now + 14);
  du_packet_processor_stats_t stats;

  // Slot 5003 has been released: its UL symbols are behind the window
  du_packet_processor_expect_ul_symbol(ctx, now + 2, 0, 0, 0, 1, FH_COMP_NONE, 16);
  // Slot 5003 + 1024 / 14 slots ahead reuses window entries still in use
  du_packet_processor_expect_ul_symbol(ctx, now + 14 + 2048, 0, 0, 0, 1, FH_COMP_NONE, 16);
  du_packet_processor_get_stats(ctx, &stats);
  assert(stats.expect_out_of_window == 2);
  // Slot 5005 is DL
  du_packet_processor_expect_ul_symbol(ctx, 5005 * 14 + 2, 0, 0, 0, 1, FH_COMP_NONE, 16);
  du_packet_processor_get_stats(ctx, &stats);
  assert(stats.ul_tdd_mismatch == 1);
  assert(stats.expect_out_of_window == 2);

  // PRACH: an occasion already past its release, and one a frame ahead
  du_packet_processor_handle_absolute_symbol_tick(ctx, now + 28);
  du_packet_processor_expect_prach_occasion(ctx, now, 1, 5003 % 20, 0, 1, 0, 12, FH_COMP_NONE, 16);
  du_packet_processor_expect_prach_occasion(ctx, now + 28 + 280, 1, 5003 % 20, 0, 1, 0, 12, FH_COMP_NONE, 16);
  du_packet_processor_get_stats(ctx, &stats);
  assert(stats.prach_expect_out_of_window == 2);
  // The next UL slot is fine
  du_packet_processor_expect_prach_occasion(ctx, 5008 * 14, 1, 5008 % 20, 0, 1, 0, 12, FH_COMP_NONE, 16);
  du_packet_processor_get_stats(ctx, &stats);
  assert(stats.prach_expect_out_of_window == 2);

  cleanup_du_packet_processor(ctx);
  printf("Expectations outside the window passed!\n");
}

static struct rte_mbuf *ul_uplane(int mu, uint64_t symbol, int ru_port, int section_id, int start_prb, int num_prb, uint16_t marker)
{
  int symbols_per_frame = 10 * (1 << mu) * 14;
  struct rte_mbuf *m = rte_pktmbuf_alloc(mp);
  struct xran_ecpri_hdr *ecpri = (struct xran_ecpri_hdr *)rte_pktmbuf_append(m, sizeof(struct xran_ecpri_hdr));
  fill_ecpri_header(ecpri, ECPRI_IQ_DATA, sizeof(struct radio_app_common_hdr) + sizeof(struct data_section_hdr) + num_prb * 12 * 4,
                    rte_be_to_cpu_16(xran_compose_cid(&g_eaxcid_config, 0, 0, 0, ru_port)), 0);
  struct radio_app_common_hdr *app = (struct radio_app_common_hdr *)rte_pktmbuf_append(m, sizeof(struct radio_app_common_hdr));
  fill_radio_app_header(app, 0, XRAN_DIR_UL, (symbol / symbols_per_frame) % 256, (symbol % symbols_per_frame) / 14, symbol % 14, mu);
  struct data_section_hdr *data = (struct data_section_hdr *)rte_pktmbuf_append(m, sizeof(struct data_section_hdr));
  fill_data_section_header(data, num_prb, start_prb, section_id);
  uint16_t *iq = (uint16_t *)rte_pktmbuf_append(m, num_prb * 12 * 4);
  memset(iq, 0, num_prb * 12 * 4);
  iq[0] = rte_cpu_to_be_16(marker);
  return m;
}

// Only U-Plane of an announced antenna and section, inside its PRBs, is kept
void test_uplane_not_announced()
{
  printf("Testing U-Plane not announced...\n");
  const int mu = 1;
  void *ctx = init_du_packet_processor(mu, 273, 100, 300, 2, 0, 5, false, 1500, 0, 0, g_eaxcid_config);
  uint64_t target = 1030; // slot 73 of the 5-slot TDD period: a UL slot
  du_packet_processor_handle_absolute_symbol_tick(ctx, target - 12);
  du_packet_processor_expect_ul_symbol(ctx, target, 1, 7, 10, 4, FH_COMP_NONE, 16);

  du_packet_processor_handle_absolute_symbol_tick(ctx, target + 3);
  du_packet_processor_handle_uplane_packet(ctx, ul_uplane(mu, target, 0, 7, 10, 4, 0x0BAD)); // antenna not announced
  du_packet_processor_handle_uplane_packet(ctx, ul_uplane(mu, target, 1, 8, 10, 4, 0x0BAD)); // wrong section
  du_packet_processor_handle_uplane_packet(ctx, ul_uplane(mu, target, 1, 7, 12, 4, 0x0BAD)); // PRBs 12..15 past 13
  du_packet_processor_handle_uplane_packet(ctx, ul_uplane(mu, target, 1, 7, 10, 4, 0x1111));
  du_packet_processor_stats_t stats;
  du_packet_processor_get_stats(ctx, &stats);
  assert(stats.uplane_not_announced == 3);

  // Complete with the announced packet alone: released before its Ta4 window closes
  uint32_t iq0[273 * 12], iq1[273 * 12];
  uint32_t *rxdataF[2] = {iq0, iq1};
  uint64_t symbol = 0;
  while (symbol != target)
    assert(du_packet_processor_read_ul_iq_upto(ctx, rxdataF, 2, target, &symbol));
  assert(((uint16_t *)iq0)[10 * 12 * 2] == 0);
  assert(((uint16_t *)iq1)[10 * 12 * 2] == 0x1111);

  cleanup_du_packet_processor(ctx);
  printf("U-Plane not announced passed!\n");
}

// A packet shorter than its PRBs, and packets beyond the ones kept per antenna and symbol, are
// dropped and counted, and their PRBs are not counted as received
void test_truncated_and_extra_packets()
{
  printf("Testing truncated and extra packets...\n");
  const int mu = 1;
  void *ctx = init_du_packet_processor(mu, 273, 100, 300, 2, 0, 5, false, 1500, 0, 0, g_eaxcid_config);
  uint64_t target = 1030; // a UL symbol
  du_packet_processor_handle_absolute_symbol_tick(ctx, target - 12);
  du_packet_processor_expect_ul_symbol(ctx, target, 0, 7, 0, 20, FH_COMP_NONE, 16);
  du_packet_processor_handle_absolute_symbol_tick(ctx, target + 3);

  struct rte_mbuf *short_pkt = ul_uplane(mu, target, 0, 7, 0, 4, 0x0BAD);
  rte_pktmbuf_trim(short_pkt, 3 * 12 * 4); // claims 4 PRBs, carries 1
  du_packet_processor_handle_uplane_packet(ctx, short_pkt);
  // 20 one-PRB packets: the ones past the 16th are dropped, so the symbol stays incomplete
  for (int prb = 0; prb < 20; prb++)
    du_packet_processor_handle_uplane_packet(ctx, ul_uplane(mu, target, 0, 7, prb, 1, 0x1000 + prb));
  du_packet_processor_stats_t stats;
  du_packet_processor_get_stats(ctx, &stats);
  assert(stats.uplane_truncated == 1);
  assert(stats.uplane_too_many_fragments == 4);

  uint32_t iq0[273 * 12];
  uint32_t *rxdataF[1] = {iq0};
  uint64_t symbol = 0;
  while (du_packet_processor_read_ul_iq_upto(ctx, rxdataF, 1, target, &symbol) && symbol < target)
    ;
  assert(symbol < target); // not released early
  // Released once its window closes, with the kept PRBs only
  du_packet_processor_handle_absolute_symbol_tick(ctx, target + 300 * 28 / 1000 + 1);
  while (symbol != target)
    assert(du_packet_processor_read_ul_iq_upto(ctx, rxdataF, 1, target, &symbol));
  assert(((uint16_t *)iq0)[15 * 12 * 2] == 0x1000 + 15);
  assert(((uint16_t *)iq0)[16 * 12 * 2] == 0);

  // An expectation beyond the carrier is refused, so no U-Plane can be written past it
  du_packet_processor_expect_ul_symbol(ctx, target + 14, 0, 8, 270, 10, FH_COMP_NONE, 16);
  du_packet_processor_get_stats(ctx, &stats);
  assert(stats.expect_invalid == 1);

  cleanup_du_packet_processor(ctx);
  printf("Truncated and extra packets passed!\n");
}

// The expectations come from the UL C-Plane messages as sent: a section type 1 message announces its
// symbols, eAxC and PRBs, a section type 3 message its PRACH occasion. A DL message announces nothing.
void test_expect_from_sent_cplane()
{
  printf("Testing expectations from sent C-Plane...\n");
  const int mu = 1, prach_offset = 4, kbar = 2;
  void *ctx = init_du_packet_processor(mu, 273, 100, 300, 2, 0, 5, false, 1500, prach_offset, kbar, g_eaxcid_config);
  const int symbols_per_frame = 280;
  uint64_t target = 1030; // slot 73 of the 5-slot TDD period: a UL slot
  du_packet_processor_handle_absolute_symbol_tick(ctx, target - 12);

  int frame = (target / symbols_per_frame) % 256, slot = (target % symbols_per_frame) / 14, sym = target % 14;
  struct xran_radioapp_udComp_header udComp = {.udCompMeth = FH_COMP_NONE, .udIqWidth = 0};
  // UL grant: eAxC 1, PRBs 10..13, two symbols
  struct rte_mbuf *cp = rte_pktmbuf_alloc(mp);
  fill_cplane_section1(cp, &g_eaxcid_config, XRAN_DIR_UL, frame, slot / 2, slot % 2, sym, 0, udComp, 0, 1, 0, 7, 0, 2, 10, 4, 0xfff, 0, 0);
  du_packet_processor_handle_sent_cplane(ctx, cp);
  rte_pktmbuf_free(cp);
  // A DL message for eAxC 0 of the same symbol announces no UL
  cp = rte_pktmbuf_alloc(mp);
  fill_cplane_section1(cp, &g_eaxcid_config, XRAN_DIR_DL, frame, slot / 2, slot % 2, sym, 0, udComp, 0, 0, 0, 7, 0, 1, 0, 273, 0xfff, 0, 0);
  du_packet_processor_handle_sent_cplane(ctx, cp);
  rte_pktmbuf_free(cp);
  // PRACH occasion on the PRACH eAxC of antenna 1
  cp = rte_pktmbuf_alloc(mp);
  fill_cplane_section3(cp, &g_eaxcid_config, frame, slot / 2, slot % 2, sym, 0, 0, 0, 0, 0, udComp, 0, prach_offset + 1, 0, 3, 0, 1, 0, 12, 0);
  du_packet_processor_handle_sent_cplane(ctx, cp);
  rte_pktmbuf_free(cp);

  du_packet_processor_handle_absolute_symbol_tick(ctx, target + 3);
  du_packet_processor_handle_uplane_packet(ctx, ul_uplane(mu, target, 0, 7, 0, 4, 0x0BAD)); // not announced: dropped
  du_packet_processor_handle_uplane_packet(ctx, ul_uplane(mu, target, 1, 7, 10, 4, 0x1111));
  du_packet_processor_stats_t stats;
  du_packet_processor_get_stats(ctx, &stats);
  assert(stats.uplane_not_announced == 1);
  du_packet_processor_handle_absolute_symbol_tick(ctx, target + 4);
  du_packet_processor_handle_uplane_packet(ctx, ul_uplane(mu, target + 1, 1, 7, 10, 4, 0x2222));

  uint32_t iq0[273 * 12], iq1[273 * 12];
  uint32_t *rxdataF[2] = {iq0, iq1};
  uint64_t symbol;
  // Both announced symbols are complete: released before their Ta4 window closes
  for (uint64_t expected = target; expected <= target + 1; expected++) {
    bool found = false;
    while (du_packet_processor_read_ul_iq_upto(ctx, rxdataF, 2, target + 1, &symbol)) {
      if (symbol == expected) {
        found = true;
        break;
      }
    }
    assert(found);
    assert(((uint16_t *)iq0)[0] == 0); // eAxC 0 was not announced
    assert(((uint16_t *)iq1)[10 * 12 * 2] == (expected == target ? 0x1111 : 0x2222)); // at PRB 10
  }

  // PRACH: the occasion announced for antenna 1, sectionId 3
  struct rte_mbuf *pu = ul_uplane(mu, target, prach_offset + 1, 3, 0, 12, 0);
  uint16_t *iq = rte_pktmbuf_mtod_offset(pu, uint16_t *, sizeof(struct xran_ecpri_hdr) + sizeof(struct radio_app_common_hdr) + sizeof(struct data_section_hdr));
  iq[kbar] = rte_cpu_to_be_16(0x3333); // the read starts kbar values in, as in test_prach_basic
  du_packet_processor_handle_prach_uplane_packet(ctx, pu);
  du_packet_processor_handle_absolute_symbol_tick(ctx, target + 12);
  int16_t prach_iq[139 * 2];
  uint64_t start;
  int ant, section_id;
  assert(du_packet_processor_read_prach_iq_upto(ctx, prach_iq, target + 12, &start, &ant, &section_id));
  assert(start == target && ant == 1 && section_id == 3);
  assert((uint16_t)prach_iq[0] == 0x3333);

  cleanup_du_packet_processor(ctx);
  printf("Expectations from sent C-Plane passed!\n");
}

int main(int argc, char **argv)
{
  setup_dpdk(argc, argv);
  test_basic_round_trip();
  test_multi_fragment_reassembly();
  test_early_rejection();
  test_late_rejection();
  test_window_eviction();
  test_fdd_mode();
  test_ul_in_order_release();
  test_expect_out_of_window();
  test_uplane_not_announced();
  test_truncated_and_extra_packets();
  test_tdd_mismatch();
  
  test_prach_basic();
  test_prach_multi_symbol();
  test_prach_missing_symbol();
  test_prach_compressed(false);
  test_prach_compressed(true);
  test_prach_read_upto();
  test_prach_unread_and_truncated();
  test_expect_from_sent_cplane();
  
  printf("All DU Packet Processor tests passed!\n");
  return 0;
}
