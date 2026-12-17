/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

// O-DU to O-RU loopback: the O-DU TX scheduler, the O-RU packet processor and the O-DU packet
// processor are wired back to back through their send callbacks, on one symbol clock. Each test
// pushes IQ through one direction and checks it arrives intact, inside the other side's timing
// windows.

#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <rte_eal.h>
#include <rte_mbuf.h>
#include <rte_byteorder.h>
#include "fh_compression.h"
#include "du_tx_scheduler.h"
#include "du_packet_processor.h"
#include "oru_packet_processor.h"
#include "log.h"
#include "common/config/config_userapi.h"

// OAI Linkage Satisfiers
void exit_function(const char *file, const char *function, const int line, const char *s, const int assertflag)
{
  fprintf(stderr, "Error at %s:%s:%d - %s\n", file, function, line, s ? s : "None");
  exit(1);
}
configmodule_interface_t *uniqCfg = NULL;

#define MU 1
#define NUM_PRB 106
#define NB_ANT 2
#define PRACH_EAXC_OFFSET 4
#define PRACH_KBAR 4
#define SYMBOLS_PER_FRAME (10 * (1 << MU) * 14)
// TDD pattern of two slots: even slots DL, odd slots UL
#define TDD_PATTERN_SLOTS 2

// At mu=1 the O-DU sends DL C-Plane and UL C-Plane 12 symbols and DL U-Plane 8 symbols ahead of
// OTA, in slot timing the C-Plane 12 symbols ahead of the slot. The O-RU accepts C-Plane 2..14 and U-Plane 1..10 symbols ahead, and the
// O-DU accepts UL U-Plane 0..5 symbols after OTA.
#define T1A_UP_US 100, 300
#define T1A_CP_DL_US 250, 450
#define T1A_CP_UL_US 250, 450
#define T2A_CP_US 100, 1000 // the last symbol of a DL C-Plane message must be within it
#define T2A_UP_US 50, 350
#define TA4_US 0, 200

struct xran_eaxcid_config g_eaxcid_config = XRAN_EAXCID_CONFIG_OAI;

static struct rte_mempool *mp;
static void *g_du_tx;
static void *g_du_rx;
static void *g_oru;

static void *alloc_mbuf(void *io_controller)
{
  return rte_pktmbuf_alloc(mp);
}

// O-DU -> O-RU wire, routed like oru_fh.c's rx_cb
static void du_to_oru(void *io_controller, struct rte_mbuf **mbufs, uint32_t num_mbufs)
{
  for (uint32_t i = 0; i < num_mbufs; i++) {
    struct xran_ecpri_hdr *ecpri = rte_pktmbuf_mtod(mbufs[i], struct xran_ecpri_hdr *);
    if (ecpri->cmnhdr.bits.ecpri_mesg_type == ECPRI_RT_CONTROL_DATA)
      handle_cplane_packet(g_oru, mbufs[i]);
    else
      handle_uplane_packet(g_oru, mbufs[i]);
  }
}

// O-RU -> O-DU wire, routed like du_fh.c's rx_cb
static int oru_to_du(void *io_controller, struct rte_mbuf **mbufs, uint32_t num_mbufs)
{
  for (uint32_t i = 0; i < num_mbufs; i++) {
    struct xran_ecpri_hdr *ecpri = rte_pktmbuf_mtod(mbufs[i], struct xran_ecpri_hdr *);
    uint8_t cu_port_id, band_sector_id, cc_id, ant_id;
    xran_decompose_cid(ecpri->ecpri_xtc_id, &g_eaxcid_config, &cu_port_id, &band_sector_id, &cc_id, &ant_id);
    if (ant_id >= PRACH_EAXC_OFFSET)
      du_packet_processor_handle_prach_uplane_packet(g_du_rx, mbufs[i]);
    else
      du_packet_processor_handle_uplane_packet(g_du_rx, mbufs[i]);
  }
  return num_mbufs;
}

static void setup(fh_comp_method_t comp, uint8_t iq_width, bool static_comp, bool slot_timing)
{
  g_du_rx = init_du_packet_processor(MU, NUM_PRB, TA4_US, 1, 0, TDD_PATTERN_SLOTS, false, 1500, PRACH_EAXC_OFFSET, PRACH_KBAR, g_eaxcid_config);
  // the O-DU RX expects the UL C-Plane the O-DU TX sends, as du_fh.c wires them
  g_du_tx = init_du_tx_scheduler(MU,
                                 NUM_PRB,
                                 T1A_UP_US,
                                 T1A_CP_DL_US,
                                 T1A_CP_UL_US,
                                 1500,
                                 comp,
                                 iq_width,
                                 g_eaxcid_config,
                                 alloc_mbuf,
                                 du_to_oru,
                                 NULL,
                                 du_packet_processor_handle_sent_cplane,
                                 g_du_rx);
  const oru_eaxc_lists_t oru_ports = oru_eaxc_ru_port_lists(PRACH_EAXC_OFFSET);
  g_oru = init_packet_processor(MU,
                                NUM_PRB,
                                T2A_CP_US,
                                T2A_UP_US,
                                1,
                                1,
                                0,
                                0,
                                TDD_PATTERN_SLOTS,
                                alloc_mbuf,
                                oru_to_du,
                                NULL,
                                1500,
                                &oru_ports,
                                comp,
                                PRACH_KBAR);
  assert(g_du_tx && g_du_rx && g_oru);
  if (static_comp) {
    du_tx_scheduler_set_static_compression(g_du_tx);
    du_packet_processor_set_static_compression(g_du_rx);
    set_static_compression(g_oru, iq_width, iq_width);
  }
  if (slot_timing)
    du_tx_scheduler_set_cplane_slot_timing(g_du_tx);
}

static void teardown(void)
{
  cleanup_du_tx_scheduler(g_du_tx);
  cleanup_du_packet_processor(g_du_rx);
  cleanup_packet_processor(g_oru);
}

typedef struct {
  uint64_t hyper_frame;
  int frame;
  int slot;
  int symbol;
} sym_time_t;

static sym_time_t to_time(uint64_t absolute_symbol)
{
  return (sym_time_t){.hyper_frame = absolute_symbol / SYMBOLS_PER_FRAME / 1024,
                      .frame = (absolute_symbol / SYMBOLS_PER_FRAME) % 1024,
                      .slot = (absolute_symbol % SYMBOLS_PER_FRAME) / 14,
                      .symbol = absolute_symbol % 14};
}

// One symbol of the shared clock. The O-RU and the O-DU RX tick first, so that what the O-DU
// TX sends from its own tick arrives at an O-RU that is already at this symbol.
static void tick(uint64_t absolute_symbol)
{
  handle_absolute_symbol_tick(g_oru, absolute_symbol);
  du_packet_processor_handle_absolute_symbol_tick(g_du_rx, absolute_symbol);
  du_tx_handle_absolute_symbol_tick(g_du_tx, absolute_symbol);
}

static void fill_pattern(uint32_t *buf, int ant)
{
  int16_t *iq = (int16_t *)buf;
  for (int i = 0; i < NUM_PRB * 12 * 2; i++)
    iq[i] = (int16_t)(((i * 37 + ant * 1001) % 4001) - 2000);
}

// What a lossy round trip through the given compression gives back
static void expected_after_compression(uint32_t *dst, const uint32_t *src, fh_comp_method_t comp, uint8_t iq_width)
{
  if (comp == FH_COMP_NONE) {
    memcpy(dst, src, NUM_PRB * 12 * sizeof(uint32_t));
    return;
  }
  int8_t packed[NUM_PRB * FH_VALS_PER_PRB * 2];
  fh_compress_prbs(comp, iq_width, NUM_PRB, (const int16_t *)src, packed);
  fh_decompress_prbs(comp, iq_width, NUM_PRB, packed, (int16_t *)dst);
}

static void check_oru_windows(void)
{
  oru_packet_processor_stats_t s;
  get_packet_processor_stats(g_oru, &s);
  assert(s.cplane_err_early == 0 && s.cplane_err_late == 0);
  assert(s.uplane_err_early == 0 && s.uplane_err_late == 0);
  assert(s.dl_tdd_mismatch == 0 && s.ul_tdd_mismatch == 0);
  assert(s.uplane_missing_cplane == 0);
}

static void check_du_windows(void)
{
  du_tx_scheduler_stats_t tx;
  du_tx_get_stats(g_du_tx, &tx);
  assert(tx.dl_cplane_too_late == 0 && tx.ul_grant_too_late == 0 && tx.uplane_without_cplane == 0);
  du_packet_processor_stats_t rx;
  du_packet_processor_get_stats(g_du_rx, &rx);
  assert(rx.uplane_err_early == 0 && rx.uplane_err_late == 0 && rx.ul_tdd_mismatch == 0);
  assert(rx.prach_uplane_err_early == 0 && rx.prach_uplane_err_late == 0 && rx.prach_missing_expect_job == 0);
  assert(rx.expect_out_of_window == 0 && rx.prach_expect_out_of_window == 0);
}

static const uint64_t start_symbol = 2000 * 14; // first symbol of an even (DL) slot

// num_symbols symbols from symbol 3 on in one call
static void test_dl(fh_comp_method_t comp, uint8_t iq_width, bool static_comp, bool slot_timing, int num_symbols)
{
  printf("Testing O-DU -> O-RU DL, comp %d iq_width %d static %d slot timing %d, %d symbols...\n", comp, iq_width, static_comp, slot_timing, num_symbols);
  setup(comp, iq_width, static_comp, slot_timing);
  tick(start_symbol);

  // From symbol 3 of the DL slot two slots ahead, with two beams that split the carrier
  uint64_t ota = start_symbol + 2 * 14 + 3;
  sym_time_t t = to_time(ota);
  static uint32_t tx_iq[14 * NB_ANT][NUM_PRB * 12];
  uint32_t *txdataF[14 * NB_ANT];
  for (int i = 0; i < num_symbols * NB_ANT; i++) {
    fill_pattern(tx_iq[i], i);
    txdataF[i] = tx_iq[i];
  }
  du_tx_dl_section_t sections[2] = {{.beam_id = 1, .start_prb = 0, .num_prb = 50, .section_id = 1},
                                    {.beam_id = 2, .start_prb = 50, .num_prb = NUM_PRB - 50, .section_id = 2}};
  assert(du_tx_schedule_dl(g_du_tx, txdataF, NB_ANT, ota, num_symbols, sections, 2));
  // the O-DU keeps its own copy, so the caller's buffer may be reused right away
  static uint32_t sent[14 * NB_ANT][NUM_PRB * 12];
  memcpy(sent, tx_iq, sizeof(sent));
  memset(tx_iq, 0x5a, sizeof(tx_iq));

  static uint32_t rx_iq[14 * NB_ANT][NUM_PRB * 12];
  memset(rx_iq, 0, sizeof(rx_iq));
  static dl_iq_stream_t streams[MAX_DL_FRAGMENTS_PER_SYMBOL];
  static uint32_t arena[DL_IQ_ARENA_PRBS(NUM_PRB) * 12];
  int num_found = 0;
  for (uint64_t s = start_symbol + 1; s <= ota + num_symbols; s++) {
    tick(s);
    while (get_ready_job_count(g_oru) > 0) {
      uint64_t hf;
      int frame, slot, symbol;
      int n = read_dl_iq_streams(g_oru, streams, arena, MAX_DL_FRAGMENTS_PER_SYMBOL, &hf, &frame, &slot, &symbol);
      if (frame != t.frame || slot != t.slot || symbol < t.symbol || symbol >= t.symbol + num_symbols)
        continue;
      num_found++;
      assert(n >= 2 * NB_ANT); // at least one fragment per section and antenna
      for (int i = 0; i < n; i++) {
        assert(streams[i].ant_id < NB_ANT);
        assert(streams[i].beam_id == (streams[i].start_prb < 50 ? 1 : 2));
        memcpy(&rx_iq[(symbol - t.symbol) * NB_ANT + streams[i].ant_id][streams[i].start_prb * 12], streams[i].iq, streams[i].num_prb * 12 * sizeof(uint32_t));
      }
    }
  }
  assert(num_found == num_symbols);
  for (int i = 0; i < num_symbols * NB_ANT; i++) {
    static uint32_t expected[NUM_PRB * 12];
    expected_after_compression(expected, sent[i], comp, iq_width);
    assert(memcmp(rx_iq[i], expected, sizeof(expected)) == 0);
  }
  check_oru_windows();
  check_du_windows();
  teardown();
  printf("O-DU -> O-RU DL passed!\n");
}

// num_symbols symbols from symbol 5 on in one grant
static void test_ul(fh_comp_method_t comp, uint8_t iq_width, bool static_comp, bool slot_timing, int num_symbols)
{
  printf("Testing O-RU -> O-DU UL, comp %d iq_width %d static %d slot timing %d, %d symbols...\n", comp, iq_width, static_comp, slot_timing, num_symbols);
  setup(comp, iq_width, static_comp, slot_timing);
  tick(start_symbol);

  // From symbol 5 of the UL slot three slots ahead
  uint64_t ota = start_symbol + 3 * 14 + 5;
  sym_time_t t = to_time(ota);
  du_tx_dl_section_t section = {.beam_id = 3, .start_prb = 0, .num_prb = NUM_PRB, .section_id = 7};
  // the O-DU RX expects the symbols when the grant is sent
  for (int a = 0; a < NB_ANT; a++)
    assert(du_tx_schedule_ul(g_du_tx, ota, num_symbols, a, &section, 1));

  static uint32_t ul_iq[14][NB_ANT][NUM_PRB * 12];
  for (int i = 0; i < num_symbols; i++)
    for (int a = 0; a < NB_ANT; a++)
      fill_pattern(ul_iq[i][a], i * NB_ANT + a + 2);
  static uint32_t rx_iq[NB_ANT][NUM_PRB * 12];
  uint32_t *rxdataF[NB_ANT] = {rx_iq[0], rx_iq[1]};
  ul_job_t jobs[NB_ANT];
  int num_ul_jobs = 0;
  int num_found = 0;
  for (uint64_t s = start_symbol + 1; s <= ota + num_symbols + 5 && num_found < num_symbols; s++) {
    tick(s);
    if (s == ota + 1) {
      ul_job_t job;
      while (poll_ul_job(g_oru, &job) == 0) {
        assert(num_ul_jobs < NB_ANT && job.num_symbols == num_symbols);
        assert(job.frame == t.frame && job.slot_in_frame == t.slot && job.symbol == t.symbol);
        assert(job.start_prb == 0 && job.num_prb == NUM_PRB && job.beam_id == 3);
        assert(job.response_payload.section_id == 7);
        jobs[num_ul_jobs++] = job;
      }
    }
    // the O-RU answers each symbol one symbol after its OTA, inside the O-DU's Ta4 window
    if (s > ota && s <= ota + num_symbols) {
      int i = s - ota - 1;
      for (int j = 0; j < num_ul_jobs; j++)
        write_ul_iq(g_oru, ul_iq[i][jobs[j].antenna_id], t.symbol + i, &jobs[j]);
    }
    uint64_t abs;
    while (du_packet_processor_read_ul_iq_upto(g_du_rx, rxdataF, NB_ANT, ota + num_symbols - 1, &abs)) {
      if (abs < ota)
        continue;
      assert(abs == ota + num_found);
      for (int a = 0; a < NB_ANT; a++) {
        static uint32_t expected[NUM_PRB * 12];
        expected_after_compression(expected, ul_iq[num_found][a], comp, iq_width);
        assert(memcmp(rx_iq[a], expected, sizeof(expected)) == 0);
      }
      num_found++;
    }
  }
  assert(num_ul_jobs == NB_ANT);
  assert(num_found == num_symbols);
  check_oru_windows();
  check_du_windows();
  teardown();
  printf("O-RU -> O-DU UL passed!\n");
}

static void test_prach(fh_comp_method_t comp, uint8_t iq_width, bool static_comp, bool slot_timing)
{
  printf("Testing O-RU -> O-DU PRACH, comp %d iq_width %d static %d slot timing %d...\n", comp, iq_width, static_comp, slot_timing);
  setup(comp, iq_width, static_comp, slot_timing);
  tick(start_symbol);

  // Two-symbol occasion at the start of the UL slot three slots ahead
  const int num_symbols = 2;
  uint64_t ota = start_symbol + 3 * 14;
  sym_time_t t = to_time(ota);
  du_tx_prach_section_t prach = {.filter_index = 1,
                                 .time_offset = 0,
                                 .fft_size = 8,
                                 .scs = 1,
                                 .section_id = 9,
                                 .beam_id = 0,
                                 .num_symbol = num_symbols,
                                 .start_prb = 10,
                                 .num_prb = FH_PRACH_NUM_PRBS,
                                 .freq_offset = 0};
  assert(du_tx_schedule_prach(g_du_tx, ota, PRACH_EAXC_OFFSET, &prach));

  // One PRACH sequence, padded the way the O-RU expects its input
  static int16_t seq[FH_PRACH_NUM_PRBS * FH_VALS_PER_PRB];
  for (int i = 0; i < FH_PRACH_NUM_SUBCARRIERS * 2; i++)
    seq[i] = (int16_t)((i * 53 % 1001) - 500);
  uint32_t *prach_in[1] = {(uint32_t *)seq};

  int16_t rx[FH_PRACH_NUM_SUBCARRIERS * 2];
  bool found = false;
  for (uint64_t s = start_symbol + 1; s <= ota + num_symbols + 6 && !found; s++) {
    tick(s);
    if (s == ota + 1) {
      bool active = false;
      int section_id = -1, num_prb = -1;
      test_get_prach_cplane_info(g_oru, t.slot, PRACH_EAXC_OFFSET, &active, &section_id, &num_prb);
      assert(active && section_id == 9 && num_prb == FH_PRACH_NUM_PRBS);
    }
    // each PRACH symbol is sent one symbol after its OTA
    if (s > ota && s <= ota + num_symbols)
      write_prach_iq(g_oru, prach_in, 1, t.frame, t.slot, (int)(s - 1 - ota) + t.symbol);
    if (du_packet_processor_get_ready_prach_job_count(g_du_rx) > 0) {
      uint64_t hf;
      int frame, slot, antenna, section_id;
      du_packet_processor_read_prach_iq(g_du_rx, rx, &hf, &frame, &slot, &antenna, &section_id);
      assert(frame == t.frame && slot == t.slot && antenna == 0);
      found = true;
    }
  }
  assert(found);

  // The O-DU accumulates the repetitions
  int16_t expected[FH_PRACH_NUM_PRBS * FH_VALS_PER_PRB] = {0};
  if (comp == FH_COMP_NONE) {
    memcpy(expected, seq, FH_PRACH_NUM_SUBCARRIERS * 2 * sizeof(int16_t));
  } else {
    int8_t packed[FH_PRACH_NUM_PRBS * FH_VALS_PER_PRB * 2];
    int16_t unpacked[FH_PRACH_NUM_PRBS * FH_VALS_PER_PRB];
    fh_compress_prach(comp, iq_width, PRACH_KBAR, seq, packed);
    fh_decompress_prbs(comp, iq_width, FH_PRACH_NUM_PRBS, packed, unpacked);
    memcpy(expected, &unpacked[PRACH_KBAR], FH_PRACH_NUM_SUBCARRIERS * 2 * sizeof(int16_t));
  }
  for (int i = 0; i < FH_PRACH_NUM_SUBCARRIERS * 2; i++)
    assert(rx[i] == (int16_t)(num_symbols * expected[i]));

  oru_packet_processor_stats_t s;
  get_packet_processor_stats(g_oru, &s);
  assert(s.prach_cplane_missing == 0);
  check_du_windows();
  teardown();
  printf("O-RU -> O-DU PRACH passed!\n");
}

int main(int argc, char **argv)
{
  int ret = rte_eal_init(argc, argv);
  assert(ret >= 0);
  logInit();
  mp = rte_pktmbuf_pool_create("test_pool_loopback", 8191, 0, 0, 10000, rte_socket_id());
  assert(mp != NULL);

  for (int slot_timing = 0; slot_timing <= 1; slot_timing++) {
    for (int num_symbols = 1; num_symbols <= 9; num_symbols += 8) {
      test_dl(FH_COMP_NONE, 16, false, slot_timing, num_symbols);
      test_ul(FH_COMP_NONE, 16, false, slot_timing, num_symbols);
      for (int static_comp = 0; static_comp <= 1; static_comp++) {
        test_dl(FH_COMP_BFP, 9, static_comp, slot_timing, num_symbols);
        test_ul(FH_COMP_BFP, 9, static_comp, slot_timing, num_symbols);
      }
    }
    test_prach(FH_COMP_NONE, 16, false, slot_timing);
    test_prach(FH_COMP_BFP, 9, false, slot_timing);
    test_prach(FH_COMP_BFP, 9, true, slot_timing);
  }

  printf("All O-DU <-> O-RU loopback tests passed!\n");
  rte_eal_cleanup();
  return 0;
}
