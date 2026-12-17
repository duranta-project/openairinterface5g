#include "du_tx_scheduler.h"
#include "fh_symbol.h"
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <sys/wait.h>
#include <unistd.h>
#include <rte_eal.h>
#include <rte_mbuf.h>
#include <rte_mempool.h>
#include <rte_byteorder.h>
#include <rte_cycles.h>
#include <pthread.h>
#include <stdatomic.h>

#define NUM_MBUFS 8191
#define MBUF_CACHE_SIZE 250
#define MBUF_SIZE (2048 + sizeof(struct rte_mbuf) + RTE_PKTMBUF_HEADROOM)

void exit_function(const char *file, const char *function, const int line, const char *s, const int assertflag)
{
  abort();
}
void *uniqCfg = NULL;

struct rte_mempool *mbuf_pool;


struct rte_mbuf *test_mbufs_captured[1024];
uint32_t test_num_mbufs_captured = 0;
struct rte_mbuf *test_cp_mbufs_captured[1024];
uint32_t test_num_cp_mbufs_captured = 0;
// Wire order over both planes: message type and RU port of every packet sent
uint8_t test_order_type[2048];
uint8_t test_order_port[2048];
uint32_t test_num_order = 0;


void *mock_alloc_func(void *io_controller) {
  return rte_pktmbuf_alloc(mbuf_pool);
}

void mock_send_func
(void *io_controller, struct rte_mbuf **mbufs, uint32_t num_mbufs) {
  for (uint32_t i = 0; i < num_mbufs; i++) {
    struct xran_ecpri_hdr *ecpri;
    struct xran_recv_packet_info info;
    struct xran_ecpri_hdr *hdr = rte_pktmbuf_mtod(mbufs[i], struct xran_ecpri_hdr *);
    struct xran_eaxcid_config eaxc = XRAN_EAXCID_CONFIG_OAI;
    uint8_t ru_port;
    xran_decompose_cid(hdr->ecpri_xtc_id, &eaxc, NULL, NULL, NULL, &ru_port);
    test_order_type[test_num_order] = hdr->cmnhdr.bits.ecpri_mesg_type;
    test_order_port[test_num_order++] = ru_port;
    if (xran_parse_ecpri_hdr(mbufs[i], &ecpri, &info) == 0 && info.msg_type == ECPRI_RT_CONTROL_DATA) {
        test_cp_mbufs_captured[test_num_cp_mbufs_captured++] = mbufs[i];
    } else {
        test_mbufs_captured[test_num_mbufs_captured++] = mbufs[i];
    }
  }
}

void clear_captured_mbufs() {
  for (uint32_t i = 0; i < test_num_mbufs_captured; i++) {
    rte_pktmbuf_free(test_mbufs_captured[i]);
  }
  test_num_mbufs_captured = 0;
  for (uint32_t i = 0; i < test_num_cp_mbufs_captured; i++) {
    rte_pktmbuf_free(test_cp_mbufs_captured[i]);
  }
  test_num_cp_mbufs_captured = 0;
  test_num_order = 0;
}


uint32_t **allocate_txdata(int nb_tx, int num_prb) {
  uint32_t **txdataF = malloc(nb_tx * sizeof(uint32_t *));
  for (int i = 0; i < nb_tx; i++) {
    txdataF[i] = calloc(num_prb * 12, sizeof(uint32_t));
  }
  return txdataF;
}

void free_txdata(uint32_t **txdataF, int nb_tx) {
  for (int i = 0; i < nb_tx; i++) {
    free(txdataF[i]);
  }
  free(txdataF);
}

void test_basic_scheduling() {
  printf("test_basic_scheduling...\n");
  struct xran_eaxcid_config eaxc = XRAN_EAXCID_CONFIG_OAI;
  void *ctx = init_du_tx_scheduler(0 /* mu */, 106 /* num_prb */, 200, 270, 100, 350, 100, 480, 1500, FH_COMP_NONE, 16, eaxc, mock_alloc_func, mock_send_func, NULL, NULL, NULL);
  assert(ctx != NULL);
  
  uint32_t **txdataF = allocate_txdata(1, 106);
  du_tx_dl_section_t sections[1] = {{.beam_id = 0, .start_prb = 0, .num_prb = 10, .section_id = 1}};
  
  uint64_t hyper_frame = 0;
  int frame = 0, slot = 0, symbol = 10;
  // OTA absolute symbol = 10
  // send_at_symbol = 10 - 3 = 7
  
  du_tx_handle_absolute_symbol_tick(ctx, 5); // Current symbol = 5
  
  du_tx_schedule_dl(ctx, txdataF, 1, fh_absolute_symbol(0, hyper_frame, frame, slot, symbol), 1, sections, 1);
  
  du_tx_scheduler_stats_t stats;
  du_tx_get_stats(ctx, &stats);
  assert(stats.total_dl_scheduled == 1);
  
  du_tx_handle_absolute_symbol_tick(ctx, 6);
  assert(test_num_mbufs_captured == 0);
  
  du_tx_handle_absolute_symbol_tick(ctx, 7); // Should fire here
  assert(test_num_mbufs_captured == 1);
  
  du_tx_get_stats(ctx, &stats);
  assert(stats.total_dl_sent == 1);
  
  clear_captured_mbufs();
  free_txdata(txdataF, 1);
  cleanup_du_tx_scheduler(ctx);
}

void test_wire_format() {
  printf("test_wire_format...\n");
  struct xran_eaxcid_config eaxc = XRAN_EAXCID_CONFIG_OAI;
  void *ctx = init_du_tx_scheduler(0, 106, 200, 270, 100, 350, 100, 480, 1500, FH_COMP_NONE, 16, eaxc, mock_alloc_func, mock_send_func, NULL, NULL, NULL);
  
  uint32_t **txdataF = allocate_txdata(1, 106);
  // Distinct marker per int16 slot so a wrong source offset (e.g. reading from the
  // middle of the buffer instead of PRB 5's start) is caught by the content check below.
  int16_t *txdata_i16 = (int16_t *)txdataF[0];
  for (int i = 0; i < 106 * 12 * 2; i++)
    txdata_i16[i] = (int16_t)i;
  du_tx_dl_section_t sections[1] = {{.beam_id = 0, .start_prb = 5, .num_prb = 20, .section_id = 42}};

  du_tx_handle_absolute_symbol_tick(ctx, 10);
  du_tx_schedule_dl(ctx, txdataF, 1, 173, 1, sections, 1); // frame 1, slot 2, symbol 5
  // send_at = 173 - 3 = 170

  du_tx_handle_absolute_symbol_tick(ctx, 170);
  assert(test_num_mbufs_captured == 1);

  struct rte_mbuf *mbuf = test_mbufs_captured[0];

  struct xran_ecpri_hdr *ecpri;
  struct xran_recv_packet_info info;
  assert(xran_parse_ecpri_hdr(mbuf, &ecpri, &info) == 0);
  assert(info.msg_type == ECPRI_IQ_DATA);

  void *iq_data_start = NULL;
  uint8_t cc_id = 0, ant_id = 0, frame_id = 0, subframe_id = 0, slot_id = 0, symb_id = 0, filter_id = 0;
  union ecpri_seq_id seq;
  uint16_t num_prbu, start_prbu, sym_inc, rb, sect_id;
  uint8_t compMeth = 0, iqWidth = 0;

  int ret = xran_extract_iq_samples(mbuf, &eaxc, &iq_data_start, &cc_id, &ant_id, &frame_id, &subframe_id, &slot_id, &symb_id, &filter_id, &seq, &num_prbu, &start_prbu, &sym_inc, &rb, &sect_id, 0, 0, &compMeth, &iqWidth);
  assert(ret != 0);
  assert(frame_id == 1);
  assert(subframe_id == 2);
  assert(slot_id == 0);
  assert(symb_id == 5);
  assert(start_prbu == 5);
  assert(num_prbu == 20);
  assert(sect_id == 42);

  // Content check: the wire payload (network order) must match txdataF starting at
  // PRB 5, not some other offset -- this is what catches a wrong source pointer.
  const uint16_t *wire = (const uint16_t *)iq_data_start;
  int expected_start_i16 = 5 * 12 * 2;
  for (int i = 0; i < 20 * 12 * 2; i++) {
    int16_t got = (int16_t)rte_be_to_cpu_16(wire[i]);
    assert(got == txdata_i16[expected_start_i16 + i]);
  }

  clear_captured_mbufs();
  free_txdata(txdataF, 1);
  cleanup_du_tx_scheduler(ctx);
}

void test_multi_section() {
  printf("test_multi_section...\n");
  struct xran_eaxcid_config eaxc = XRAN_EAXCID_CONFIG_OAI;
  void *ctx = init_du_tx_scheduler(0, 106, 200, 270, 100, 350, 100, 480, 1500, FH_COMP_NONE, 16, eaxc, mock_alloc_func, mock_send_func, NULL, NULL, NULL);
  
  uint32_t **txdataF = allocate_txdata(1, 106);
  du_tx_dl_section_t sections[2] = {
    {.beam_id = 1, .start_prb = 0, .num_prb = 5, .section_id = 10},
    {.beam_id = 2, .start_prb = 10, .num_prb = 5, .section_id = 11}
  };
  
  du_tx_handle_absolute_symbol_tick(ctx, 10);
  du_tx_schedule_dl(ctx, txdataF, 1, 20, 1, sections, 2);
  du_tx_handle_absolute_symbol_tick(ctx, 17); // send_at = 20 - 3 = 17
  
  assert(test_num_mbufs_captured == 2); // Should have generated 2 packets
  
  clear_captured_mbufs();
  free_txdata(txdataF, 1);
  cleanup_du_tx_scheduler(ctx);
}

void test_mtu_fragmentation() {
  printf("test_mtu_fragmentation...\n");
  struct xran_eaxcid_config eaxc = XRAN_EAXCID_CONFIG_OAI;
  size_t overhead = sizeof(struct rte_ether_hdr) + sizeof(struct xran_ecpri_hdr) + sizeof(struct radio_app_common_hdr) + sizeof(struct data_section_hdr);
  size_t prb_size = 12 * 4; // 48 bytes uncompressed
  size_t max_prb = 10;
  size_t test_mtu = overhead + prb_size * max_prb;
  
  void *ctx = init_du_tx_scheduler(0, 106, 200, 270, 100, 350, 100, 480, test_mtu, FH_COMP_NONE, 16, eaxc, mock_alloc_func, mock_send_func, NULL, NULL, NULL);
  
  uint32_t **txdataF = allocate_txdata(1, 106);
  // Distinct marker per int16 slot -- catches a source pointer that drifts wrong
  // across fragments (e.g. doubling the offset on the 2nd/3rd fragment).
  int16_t *txdata_i16 = (int16_t *)txdataF[0];
  for (int i = 0; i < 106 * 12 * 2; i++)
    txdata_i16[i] = (int16_t)i;
  du_tx_dl_section_t sections[1] = {{.beam_id = 0, .start_prb = 0, .num_prb = 25, .section_id = 1}};

  du_tx_handle_absolute_symbol_tick(ctx, 10);
  du_tx_schedule_dl(ctx, txdataF, 1, 20, 1, sections, 1);
  du_tx_handle_absolute_symbol_tick(ctx, 17);

  assert(test_num_mbufs_captured == 3); // 25 PRBs -> 10 + 10 + 5

  void *iq_data_start;
  uint8_t cc_id, ant_id, frame_id, subframe_id, slot_id, symb_id, filter_id;
  union ecpri_seq_id seq;
  uint16_t num_prbu, start_prbu, sym_inc, rb, sect_id;
  uint8_t compMeth, iqWidth;

  int expected_start_prb[3] = {0, 10, 20};
  int expected_num_prb[3] = {10, 10, 5};
  for (int f = 0; f < 3; f++) {
    xran_extract_iq_samples(test_mbufs_captured[f], &eaxc, &iq_data_start, &cc_id, &ant_id, &frame_id, &subframe_id, &slot_id, &symb_id, &filter_id, &seq, &num_prbu, &start_prbu, &sym_inc, &rb, &sect_id, 0, 0, &compMeth, &iqWidth);
    assert(start_prbu == expected_start_prb[f]);
    assert(num_prbu == expected_num_prb[f]);

    const uint16_t *wire = (const uint16_t *)iq_data_start;
    int expected_start_i16 = expected_start_prb[f] * 12 * 2;
    for (int i = 0; i < expected_num_prb[f] * 12 * 2; i++) {
      int16_t got = (int16_t)rte_be_to_cpu_16(wire[i]);
      assert(got == txdata_i16[expected_start_i16 + i]);
    }
  }

  clear_captured_mbufs();
  free_txdata(txdataF, 1);
  cleanup_du_tx_scheduler(ctx);
}

// numPrbu 0 stands for the whole carrier: a part of it larger than 255 PRBs is split at 255, the
// whole carrier goes as 0, and a section beyond the carrier, or a partial one of more than 255
// PRBs, is refused. 2-bit BFP (7 bytes per PRB) fits 273 PRBs in a test mbuf.
void test_wide_carrier_prb_counts() {
  printf("test_wide_carrier_prb_counts...\n");
  struct xran_eaxcid_config eaxc = XRAN_EAXCID_CONFIG_OAI;
  const int num_prb = 273, prb_bytes = 7;
  size_t overhead = sizeof(struct rte_ether_hdr) + sizeof(struct xran_ecpri_hdr) + sizeof(struct radio_app_common_hdr)
                    + sizeof(struct data_section_hdr) + sizeof(struct data_section_compression_hdr);
  uint32_t **txdataF = allocate_txdata(1, num_prb);
  void *iq;
  uint8_t cc_id, ant_id, frame_id, subframe_id, slot_id, symb_id, filter_id, compMeth, iqWidth;
  union ecpri_seq_id seq;
  uint16_t num_prbu, start_prbu, sym_inc, rb, sect_id;

  // 266 PRBs per packet: the first packet is cut to 255, not sent as numPrbu 0
  void *ctx = init_du_tx_scheduler(0, num_prb, 200, 270, 100, 350, 100, 480, overhead + 266 * prb_bytes, FH_COMP_BFP, 2, eaxc,
                                   mock_alloc_func, mock_send_func, NULL, NULL, NULL);
  du_tx_dl_section_t full = {.start_prb = 0, .num_prb = num_prb, .section_id = 1};
  du_tx_handle_absolute_symbol_tick(ctx, 10);
  assert(du_tx_schedule_dl(ctx, txdataF, 1, 20, 1, &full, 1));
  du_tx_handle_absolute_symbol_tick(ctx, 17);
  assert(test_num_mbufs_captured == 2);
  int expected_start[2] = {0, 255}, expected_num[2] = {255, 18};
  for (int f = 0; f < 2; f++) {
    xran_extract_iq_samples(test_mbufs_captured[f], &eaxc, &iq, &cc_id, &ant_id, &frame_id, &subframe_id, &slot_id, &symb_id, &filter_id,
                            &seq, &num_prbu, &start_prbu, &sym_inc, &rb, &sect_id, 1, 0, &compMeth, &iqWidth);
    assert(start_prbu == expected_start[f] && num_prbu == expected_num[f]);
  }
  clear_captured_mbufs();

  // Beyond the carrier, or partial and wider than 255 PRBs: refused
  du_tx_dl_section_t beyond = {.start_prb = 100, .num_prb = 200, .section_id = 2};
  du_tx_dl_section_t wide = {.start_prb = 10, .num_prb = 260, .section_id = 3};
  assert(!du_tx_schedule_dl(ctx, txdataF, 1, 21, 1, &beyond, 1));
  assert(!du_tx_schedule_ul(ctx, 21, 1, 0, &wide, 1));
  assert(!du_tx_schedule_ul(ctx, 21, 1, XRAN_NUM_RU_PORT_IDS, &full, 1));
  du_tx_scheduler_stats_t stats;
  du_tx_get_stats(ctx, &stats);
  assert(stats.invalid_request == 3);
  cleanup_du_tx_scheduler(ctx);

  // Room for the whole carrier: one packet, numPrbu 0
  ctx = init_du_tx_scheduler(0, num_prb, 200, 270, 100, 350, 100, 480, overhead + num_prb * prb_bytes, FH_COMP_BFP, 2, eaxc,
                             mock_alloc_func, mock_send_func, NULL, NULL, NULL);
  du_tx_handle_absolute_symbol_tick(ctx, 10);
  assert(du_tx_schedule_dl(ctx, txdataF, 1, 20, 1, &full, 1));
  du_tx_handle_absolute_symbol_tick(ctx, 17);
  assert(test_num_mbufs_captured == 1);
  xran_extract_iq_samples(test_mbufs_captured[0], &eaxc, &iq, &cc_id, &ant_id, &frame_id, &subframe_id, &slot_id, &symb_id, &filter_id,
                          &seq, &num_prbu, &start_prbu, &sym_inc, &rb, &sect_id, 1, 0, &compMeth, &iqWidth);
  assert(start_prbu == 0 && num_prbu == 0);
  clear_captured_mbufs();
  cleanup_du_tx_scheduler(ctx);
  free_txdata(txdataF, 1);
}

void test_late_enqueue() {
  printf("test_late_enqueue...\n");
  struct xran_eaxcid_config eaxc = XRAN_EAXCID_CONFIG_OAI;
  void *ctx = init_du_tx_scheduler(0, 106, 200, 270, 100, 350, 100, 480, 1500, FH_COMP_NONE, 16, eaxc, mock_alloc_func, mock_send_func, NULL, NULL, NULL);
  
  uint32_t **txdataF = allocate_txdata(1, 106);
  du_tx_dl_section_t sections[1] = {{.beam_id = 0, .start_prb = 0, .num_prb = 10, .section_id = 1}};
  
  du_tx_handle_absolute_symbol_tick(ctx, 20);
  // OTA 20: C-Plane send at 16, U-Plane at 17. Current is 20 -> late
  du_tx_schedule_dl(ctx, txdataF, 1, 20, 1, sections, 1);
  
  du_tx_scheduler_stats_t stats;
  du_tx_get_stats(ctx, &stats);
  assert(stats.total_dl_scheduled == 0);
  assert(stats.dl_cplane_too_late == 1);
  
  clear_captured_mbufs();
  free_txdata(txdataF, 1);
  cleanup_du_tx_scheduler(ctx);
}

void test_compression() {
  printf("test_compression...\n");
  struct xran_eaxcid_config eaxc = XRAN_EAXCID_CONFIG_OAI;
  void *ctx = init_du_tx_scheduler(0, 106, 200, 270, 100, 350, 100, 480, 1500, FH_COMP_BFP, 9, eaxc, mock_alloc_func, mock_send_func, NULL, NULL, NULL);
  
  uint32_t **txdataF = allocate_txdata(1, 106);
  du_tx_dl_section_t sections[1] = {{.beam_id = 0, .start_prb = 0, .num_prb = 10, .section_id = 1}};
  
  for (int i = 0; i < 10 * 12; i++) {
    ((int16_t*)txdataF[0])[i*2] = 1000;   // I
    ((int16_t*)txdataF[0])[i*2+1] = -1000; // Q
  }
  
  du_tx_handle_absolute_symbol_tick(ctx, 10);
  du_tx_schedule_dl(ctx, txdataF, 1, 20, 1, sections, 1);
  du_tx_handle_absolute_symbol_tick(ctx, 17);
  
  assert(test_num_mbufs_captured == 1);
  
  void *iq_data_start;
  uint8_t cc_id, ant_id, frame_id, subframe_id, slot_id, symb_id, filter_id;
  union ecpri_seq_id seq;
  uint16_t num_prbu, start_prbu, sym_inc, rb, sect_id;
  uint8_t compMeth, iqWidth;
  
  xran_extract_iq_samples(test_mbufs_captured[0], &eaxc, &iq_data_start, &cc_id, &ant_id, &frame_id, &subframe_id, &slot_id, &symb_id, &filter_id, &seq, &num_prbu, &start_prbu, &sym_inc, &rb, &sect_id, 1, 0, &compMeth, &iqWidth);
  
  assert(compMeth == FH_COMP_BFP);
  assert(iqWidth == 9);
  
  int16_t decompressed[10 * 12 * 2];
  fh_decompress_prbs(FH_COMP_BFP, 9, 10, (int8_t*)iq_data_start, decompressed);
  
  // Verify approximate round-trip (BFP is lossy but 1000 should round-trip well within +/- a few tens)
  assert(decompressed[0] > 900 && decompressed[0] < 1100);
  assert(decompressed[1] < -900 && decompressed[1] > -1100);
  
  clear_captured_mbufs();
  free_txdata(txdataF, 1);
  cleanup_du_tx_scheduler(ctx);
}


void test_dl_cplane_auto_scheduling() {
  printf("test_dl_cplane_auto_scheduling...\n");
  struct xran_eaxcid_config eaxc = XRAN_EAXCID_CONFIG_OAI;
  void *ctx = init_du_tx_scheduler(0, 106, 200, 270, 100, 350, 100, 480, 1500, FH_COMP_NONE, 16, eaxc, mock_alloc_func, mock_send_func, NULL, NULL, NULL);
  
  uint32_t **txdataF = allocate_txdata(1, 106);
  du_tx_dl_section_t sections[1] = {{.beam_id = 7, .start_prb = 0, .num_prb = 10, .section_id = 1}};
  
  du_tx_handle_absolute_symbol_tick(ctx, 4); 
  
  // ota = 10
  // up_max_sym = 300 / 71 = 4 -> send_at_up = 10 - 3 = 7
  // cp_dl_max_sym = 400 / 71 = 5 -> send_at_cp = 10 - 4 = 6
  du_tx_schedule_dl(ctx, txdataF, 1, 10, 1, sections, 1);
  
  du_tx_handle_absolute_symbol_tick(ctx, 5);
  assert(test_num_mbufs_captured == 0);
  
  du_tx_handle_absolute_symbol_tick(ctx, 6);
  assert(test_num_cp_mbufs_captured == 1); assert(test_num_mbufs_captured == 0); // CP DL sent

  struct xran_ecpri_hdr *ecpri;
  struct xran_recv_packet_info info;
  assert(xran_parse_ecpri_hdr(test_cp_mbufs_captured[0], &ecpri, &info) == 0);
  assert(info.msg_type == ECPRI_RT_CONTROL_DATA);

  // Quick check of contents
  struct radio_app_common_hdr *radio_app = (struct radio_app_common_hdr *)(ecpri + 1);
  assert(radio_app->data_feature.data_direction == XRAN_DIR_DL);
  
  du_tx_handle_absolute_symbol_tick(ctx, 7);
  assert(test_num_mbufs_captured == 1); // U-Plane DL sent
  
  assert(xran_parse_ecpri_hdr(test_mbufs_captured[0], &ecpri, &info) == 0);
  assert(info.msg_type == ECPRI_IQ_DATA);
  
  clear_captured_mbufs();
  free_txdata(txdataF, 1);
  cleanup_du_tx_scheduler(ctx);
}


void test_ul_grant_scheduling() {
  printf("test_ul_grant_scheduling...\n");
  struct xran_eaxcid_config eaxc = XRAN_EAXCID_CONFIG_OAI;
  void *ctx = init_du_tx_scheduler(0, 106, 200, 270, 100, 350, 100, 480, 1500, FH_COMP_NONE, 16, eaxc, mock_alloc_func, mock_send_func, NULL, NULL, NULL);
  
  du_tx_dl_section_t sections[1] = {{.beam_id = 9, .start_prb = 0, .num_prb = 20, .section_id = 2}};
  
  du_tx_handle_absolute_symbol_tick(ctx, 3);
  
  // ota = 10
  // cp_ul_max_sym = 500 / 71 = 7 -> send_at_cp = 10 - 6 = 4
  du_tx_schedule_ul(ctx, 10, 1, 0, sections, 1);
  
  du_tx_handle_absolute_symbol_tick(ctx, 4);
  assert(test_num_cp_mbufs_captured == 1);
  assert(test_num_mbufs_captured == 0);
  
  struct xran_ecpri_hdr *ecpri;
  struct xran_recv_packet_info info;
  assert(xran_parse_ecpri_hdr(test_cp_mbufs_captured[0], &ecpri, &info) == 0);
  assert(info.msg_type == ECPRI_RT_CONTROL_DATA);

  struct radio_app_common_hdr *radio_app = (struct radio_app_common_hdr *)(ecpri + 1);
  assert(radio_app->data_feature.data_direction == XRAN_DIR_UL);
  
  du_tx_handle_absolute_symbol_tick(ctx, 10);
  assert(test_num_mbufs_captured == 0); // No UP packet sent
  
  clear_captured_mbufs();
  cleanup_du_tx_scheduler(ctx);
}

void test_dl_cplane_too_late() {
  printf("test_dl_cplane_too_late...\n");
  struct xran_eaxcid_config eaxc = XRAN_EAXCID_CONFIG_OAI;
  void *ctx = init_du_tx_scheduler(0, 106, 200, 270, 100, 350, 100, 480, 1500, FH_COMP_NONE, 16, eaxc, mock_alloc_func, mock_send_func, NULL, NULL, NULL);
  
  uint32_t **txdataF = allocate_txdata(1, 106);
  du_tx_dl_section_t sections[1] = {{.beam_id = 7, .start_prb = 0, .num_prb = 10, .section_id = 1}};
  
  // CP DL send at 10 - 4 = 6
  // UP DL send at 10 - 3 = 7
  du_tx_handle_absolute_symbol_tick(ctx, 6); 
  
  du_tx_schedule_dl(ctx, txdataF, 1, 10, 1, sections, 1);
  
  du_tx_scheduler_stats_t stats;
  du_tx_get_stats(ctx, &stats);
  assert(stats.dl_cplane_too_late == 1); // CP was too late (current symbol is 6, CP send was 6)
  assert(stats.total_dl_scheduled == 0); // so the U-Plane, which could still make symbol 7, is not queued either

  du_tx_handle_absolute_symbol_tick(ctx, 7);
  assert(test_num_mbufs_captured == 0 && test_num_cp_mbufs_captured == 0);

  clear_captured_mbufs();
  free_txdata(txdataF, 1);
  cleanup_du_tx_scheduler(ctx);
}

void test_cplane_dl_wire_fields() {
  printf("test_cplane_dl_wire_fields...\n");
  struct xran_eaxcid_config eaxc = XRAN_EAXCID_CONFIG_OAI;
  int mu = 1; // slots_per_subframe=2, so a non-trivial slot value exercises the
              // subframe/slotId split (invisible at mu=0, where it's always 0/N).
  void *ctx = init_du_tx_scheduler(mu, 106, 200, 270, 100, 350, 100, 480, 1500, FH_COMP_NONE, 16, eaxc, mock_alloc_func, mock_send_func, NULL, NULL, NULL);

  uint32_t **txdataF = allocate_txdata(1, 106);
  du_tx_dl_section_t sections[1] = {{.beam_id = 11, .start_prb = 8, .num_prb = 15, .section_id = 99}};

  int frame = 1, slot = 3, symbol = 5; // slot=3 at mu=1 -> subframe=1, slotId=1
  int num_symbols_per_frame = 10 * (1 << mu) * 14; // 280
  uint64_t ota = (uint64_t)frame * num_symbols_per_frame + (uint64_t)slot * 14 + symbol; // 327

  uint64_t send_at_cp = ota - 9; // 9.8 symbols in the T1a_cp_dl max of 350 uS

  du_tx_handle_absolute_symbol_tick(ctx, send_at_cp - 5);
  du_tx_schedule_dl(ctx, txdataF, 1, fh_absolute_symbol(mu, 0, frame, slot, symbol), 1, sections, 1);
  du_tx_handle_absolute_symbol_tick(ctx, send_at_cp);

  assert(test_num_cp_mbufs_captured == 1);

  struct rte_mbuf *mbuf = test_cp_mbufs_captured[0];
  struct xran_ecpri_hdr *ecpri;
  struct xran_recv_packet_info info;
  assert(xran_parse_ecpri_hdr(mbuf, &ecpri, &info) == 0);
  assert(info.msg_type == ECPRI_RT_CONTROL_DATA);

  // Read into local copies rather than swapping in place, matching the
  // established discipline elsewhere in this codebase for not mutating a
  // packet's bytes while other checks may still need the original layout.
  struct xran_cp_radioapp_section1_header *apphdr = (struct xran_cp_radioapp_section1_header *)(ecpri + 1);
  struct xran_cp_radioapp_common_header hdr_copy = apphdr->cmnhdr;
  hdr_copy.field.all_bits = rte_be_to_cpu_32(apphdr->cmnhdr.field.all_bits);

  assert(hdr_copy.field.dataDirection == XRAN_DIR_DL);
  assert(hdr_copy.field.frameId == frame);
  assert(hdr_copy.field.subframeId == (slot / (1 << mu))); // == 1
  assert(hdr_copy.field.slotId == (slot % (1 << mu)));     // == 1
  assert(hdr_copy.field.startSymbolId == symbol);
  assert(hdr_copy.numOfSections == 1);
  assert(hdr_copy.sectionType == XRAN_CP_SECTIONTYPE_1);

  struct xran_cp_radioapp_section1 *section = (struct xran_cp_radioapp_section1 *)(apphdr + 1);
  struct xran_cp_radioapp_section1 section_copy = *section;
  *((uint64_t *)&section_copy) = rte_be_to_cpu_64(*((uint64_t *)&section_copy));

  assert(section_copy.hdr.u.s1.beamId == 11);
  assert(section_copy.hdr.u.s1.numSymbol == 1);
  assert(section_copy.hdr.u1.common.sectionId == 99);
  assert(section_copy.hdr.u1.common.startPrbc == 8);
  assert(section_copy.hdr.u1.common.numPrbc == 15);

  clear_captured_mbufs();
  free_txdata(txdataF, 1);
  cleanup_du_tx_scheduler(ctx);
}

void test_too_far_ahead() {
  printf("test_too_far_ahead...\n");
  struct xran_eaxcid_config eaxc = XRAN_EAXCID_CONFIG_OAI;
  void *ctx = init_du_tx_scheduler(0, 106, 200, 270, 100, 350, 100, 480, 1500, FH_COMP_NONE, 16, eaxc, mock_alloc_func, mock_send_func, NULL, NULL, NULL);

  du_tx_dl_section_t sections[1] = {{.beam_id = 0, .start_prb = 0, .num_prb = 10, .section_id = 1}};
  du_tx_handle_absolute_symbol_tick(ctx, 10);
  // frame 10 is 1400 symbols ahead, beyond the send queues' look-ahead
  du_tx_schedule_ul(ctx, 1400, 1, 0, sections, 1);

  du_tx_scheduler_stats_t stats;
  du_tx_get_stats(ctx, &stats);
  assert(stats.too_far_ahead == 1);
  assert(stats.ul_grant_too_late == 0);
  for (uint64_t s = 11; s <= 1400; s++)
    du_tx_handle_absolute_symbol_tick(ctx, s);
  assert(test_num_cp_mbufs_captured == 0);

  clear_captured_mbufs();
  cleanup_du_tx_scheduler(ctx);
}

// The eCPRI sequence number is set when a packet is sent, so it follows the wire order even when
// the packets were queued in a different order.
void test_seq_id_follows_send_order() {
  printf("test_seq_id_follows_send_order...\n");
  struct xran_eaxcid_config eaxc = XRAN_EAXCID_CONFIG_OAI;
  void *ctx = init_du_tx_scheduler(0, 106, 200, 270, 100, 350, 100, 480, 1500, FH_COMP_NONE, 16, eaxc, mock_alloc_func, mock_send_func, NULL, NULL, NULL);

  du_tx_dl_section_t sections[1] = {{.beam_id = 0, .start_prb = 0, .num_prb = 10, .section_id = 1}};
  du_tx_handle_absolute_symbol_tick(ctx, 2);
  // UL grant for OTA 20 is sent at 20 - 6 = 14, queued first; UL grant for OTA 10 is sent at 4
  du_tx_schedule_ul(ctx, 20, 1, 0, sections, 1);
  du_tx_schedule_ul(ctx, 10, 1, 0, sections, 1);
  for (uint64_t s = 3; s <= 14; s++)
    du_tx_handle_absolute_symbol_tick(ctx, s);
  assert(test_num_cp_mbufs_captured == 2);

  for (uint32_t i = 0; i < 2; i++) {
    struct xran_ecpri_hdr *ecpri;
    struct xran_recv_packet_info info;
    assert(xran_parse_ecpri_hdr(test_cp_mbufs_captured[i], &ecpri, &info) == 0);
    assert(info.seq_id == i);
  }

  clear_captured_mbufs();
  cleanup_du_tx_scheduler(ctx);
}

// A packet still in the intake when its send symbol has come is sent on that tick; one already
// filed on the wheel is sent when the tick catches up with its bucket.
void test_send_on_catch_up() {
  printf("test_send_on_catch_up...\n");
  struct xran_eaxcid_config eaxc = XRAN_EAXCID_CONFIG_OAI;
  void *ctx = init_du_tx_scheduler(0, 106, 200, 270, 100, 350, 100, 480, 1500, FH_COMP_NONE, 16, eaxc, mock_alloc_func, mock_send_func, NULL, NULL, NULL);
  du_tx_dl_section_t sections[1] = {{.beam_id = 0, .start_prb = 0, .num_prb = 10, .section_id = 1}};

  // OTA 23 is sent at 23 - 6 = 17
  du_tx_handle_absolute_symbol_tick(ctx, 10);
  du_tx_schedule_ul(ctx, 23, 1, 0, sections, 1);
  du_tx_handle_absolute_symbol_tick(ctx, 20);
  assert(test_num_cp_mbufs_captured == 1);

  // OTA 33 is sent at 27, filed at tick 21
  du_tx_schedule_ul(ctx, 33, 1, 0, sections, 1);
  du_tx_handle_absolute_symbol_tick(ctx, 21);
  assert(test_num_cp_mbufs_captured == 1);
  du_tx_handle_absolute_symbol_tick(ctx, 30);
  assert(test_num_cp_mbufs_captured == 2);

  du_tx_scheduler_stats_t stats;
  du_tx_get_stats(ctx, &stats);
  assert(stats.tx_late == 0);
  clear_captured_mbufs();
  cleanup_du_tx_scheduler(ctx);
}

// One producer thread queues UL grants close to their send symbol while the main thread ticks: no
// packet may go out after its send symbol's tick, and every grant is either sent or counted.
#define RACE_LAST_TICK 100000
#define RACE_CP_UL_OFFSET 6 // 6.7 symbols in the T1a_cp_ul max of 480 uS at mu 0
static _Atomic uint64_t race_tick;
static _Atomic bool race_started;
static _Atomic bool race_done;
static uint64_t race_sent;
static uint64_t race_wrong_symbol;

static void race_send_func(void *io_controller, struct rte_mbuf **mbufs, uint32_t num_mbufs)
{
  uint64_t tick = atomic_load(&race_tick);
  for (uint32_t i = 0; i < num_mbufs; i++) {
    struct xran_ecpri_hdr *ecpri = rte_pktmbuf_mtod(mbufs[i], struct xran_ecpri_hdr *);
    struct xran_cp_radioapp_section1_header *apphdr = (struct xran_cp_radioapp_section1_header *)(ecpri + 1);
    struct xran_cp_radioapp_common_header hdr = apphdr->cmnhdr;
    hdr.field.all_bits = rte_be_to_cpu_32(apphdr->cmnhdr.field.all_bits);
    // frameId wraps every 256 frames: rebuild the OTA symbol from the tick. A packet in flight is
    // never more than one wheel turn ahead of the tick.
    uint64_t wrapped = (uint64_t)hdr.field.frameId * 140 + hdr.field.subframeId * 14 + hdr.field.startSymbolId;
    uint64_t newest = tick + RACE_CP_UL_OFFSET + 256;
    uint64_t ota = newest - (newest - wrapped) % (256 * 140);
    uint64_t send_symbol = ota - RACE_CP_UL_OFFSET;
    // Sent on its own tick, or on the tick that found it in the intake after a catch-up
    if (send_symbol > tick)
      race_wrong_symbol++;
    race_sent++;
    rte_pktmbuf_free(mbufs[i]);
  }
}

static void *race_producer(void *ctx)
{
  du_tx_dl_section_t sections[1] = {{.beam_id = 0, .start_prb = 0, .num_prb = 10, .section_id = 1}};
  uint64_t calls = 0;
  unsigned seed = 1;
  atomic_store(&race_started, true);
  while (!atomic_load(&race_done)) {
    // send symbol from one before to two after the current tick
    uint64_t ota = atomic_load(&race_tick) + RACE_CP_UL_OFFSET - 1 + rand_r(&seed) % 4;
    du_tx_schedule_ul(ctx, ota, 1, 0, sections, 1);
    calls++;
  }
  return (void *)calls;
}

void test_producer_races_tick() {
  printf("test_producer_races_tick...\n");
  struct xran_eaxcid_config eaxc = XRAN_EAXCID_CONFIG_OAI;
  void *ctx = init_du_tx_scheduler(0, 106, 200, 270, 100, 350, 100, 480, 1500, FH_COMP_NONE, 16, eaxc, mock_alloc_func, race_send_func, NULL, NULL, NULL);
  unsigned free_mbufs = rte_mempool_avail_count(mbuf_pool);

  atomic_store(&race_tick, 10);
  du_tx_handle_absolute_symbol_tick(ctx, 10);
  pthread_t producer;
  assert(pthread_create(&producer, NULL, race_producer, ctx) == 0);
  while (!atomic_load(&race_started))
    ;
  for (uint64_t s = 11; s <= RACE_LAST_TICK; s++) {
    // skip ahead now and then, like a delayed timer
    uint64_t next = s % 1000 == 0 ? s + 20 : s;
    atomic_store(&race_tick, next);
    du_tx_handle_absolute_symbol_tick(ctx, next);
    s = next;
    rte_delay_us_block(1);
  }
  atomic_store(&race_done, true);
  void *calls;
  pthread_join(producer, &calls);
  // nothing queued now is more than WINDOW_DEPTH ahead
  for (uint64_t s = RACE_LAST_TICK + 1; s <= RACE_LAST_TICK + 300; s++) {
    atomic_store(&race_tick, s);
    du_tx_handle_absolute_symbol_tick(ctx, s);
  }

  du_tx_scheduler_stats_t stats;
  du_tx_get_stats(ctx, &stats);
  printf("  %lu grants: %lu sent, %lu too late to build, %lu late at the transmitter, %lu bucket full, %lu intake full, %lu out of mbufs\n",
         (uint64_t)calls, race_sent, stats.ul_grant_too_late, stats.tx_late, stats.send_queue_full, stats.intake_full, stats.out_of_mbufs);
  assert(rte_mempool_avail_count(mbuf_pool) == free_mbufs); // nothing left in the intake or on the wheel
  assert(race_sent > 0 && stats.tx_late + stats.ul_grant_too_late > 0); // the race was exercised
  assert(race_wrong_symbol == 0);
  assert(race_sent == stats.total_cplane_ul_sent);
  assert((uint64_t)calls == race_sent + stats.ul_grant_too_late + stats.too_far_ahead + stats.tx_late + stats.send_queue_full + stats.intake_full + stats.out_of_mbufs);
  cleanup_du_tx_scheduler(ctx);
}

// Reads the start symbol and numSymbol of a section type 1 C-Plane message
static void read_cplane_symbols(struct rte_mbuf *m, int *start_symbol, int *num_symbols)
{
  const struct xran_ecpri_hdr *ecpri = rte_pktmbuf_mtod(m, const struct xran_ecpri_hdr *);
  const struct xran_cp_radioapp_section1_header *hdr = (const struct xran_cp_radioapp_section1_header *)(ecpri + 1);
  struct xran_cp_radioapp_common_header cmn = hdr->cmnhdr;
  cmn.field.all_bits = rte_be_to_cpu_32(hdr->cmnhdr.field.all_bits);
  assert(hdr->cmnhdr.numOfSections == 1);
  uint64_t wire;
  memcpy(&wire, hdr + 1, sizeof(wire));
  wire = rte_be_to_cpu_64(wire);
  struct xran_cp_radioapp_section1 section;
  memcpy(&section, &wire, sizeof(wire));
  *start_symbol = cmn.field.startSymbolId;
  *num_symbols = section.hdr.u.s1.numSymbol;
}

// One C-Plane message per antenna covers all symbols of a call; each symbol's U-Plane still goes at
// its own T1a and carries its own IQ. A call beyond its slot is refused.
void test_multi_symbol() {
  printf("test_multi_symbol...\n");
  struct xran_eaxcid_config eaxc = XRAN_EAXCID_CONFIG_OAI;
  void *ctx = init_du_tx_scheduler(0, 106, 200, 270, 100, 350, 100, 480, 1500, FH_COMP_NONE, 16, eaxc, mock_alloc_func, mock_send_func, NULL, NULL, NULL);
  const int nb_tx = 2, num_symbols = 5;
  uint32_t **txdataF = allocate_txdata(num_symbols * nb_tx, 106);
  for (int i = 0; i < num_symbols * nb_tx; i++)
    txdataF[i][0] = 100 + i;
  du_tx_dl_section_t section = {.beam_id = 3, .start_prb = 0, .num_prb = 10, .section_id = 1};

  du_tx_handle_absolute_symbol_tick(ctx, 10);
  // DL symbols 2..6 of slot 2: C-Plane at 30 - 4 = 26, U-Plane at 27..31
  assert(du_tx_schedule_dl(ctx, txdataF, nb_tx, 30, num_symbols, &section, 1));
  for (uint64_t s = 11; s <= 26; s++)
    du_tx_handle_absolute_symbol_tick(ctx, s);
  assert(test_num_cp_mbufs_captured == nb_tx && test_num_mbufs_captured == 0);
  int start, num;
  for (int ant = 0; ant < nb_tx; ant++) {
    read_cplane_symbols(test_cp_mbufs_captured[ant], &start, &num);
    assert(start == 2 && num == num_symbols);
  }
  for (int sym = 0; sym < num_symbols; sym++) {
    du_tx_handle_absolute_symbol_tick(ctx, 27 + sym);
    assert(test_num_mbufs_captured == (uint32_t)(sym + 1) * nb_tx);
    for (int ant = 0; ant < nb_tx; ant++) {
      void *iq;
      uint8_t cc_id, ant_id, frame_id, subframe_id, slot_id, symb_id, filter_id, compMeth, iqWidth;
      union ecpri_seq_id seq;
      uint16_t num_prbu, start_prbu, sym_inc, rb, sect_id;
      xran_extract_iq_samples(test_mbufs_captured[sym * nb_tx + ant], &eaxc, &iq, &cc_id, &ant_id, &frame_id, &subframe_id, &slot_id, &symb_id,
                              &filter_id, &seq, &num_prbu, &start_prbu, &sym_inc, &rb, &sect_id, 0, 0, &compMeth, &iqWidth);
      assert(symb_id == 2 + sym && ant_id == ant);
      assert(rte_be_to_cpu_16(*(uint16_t *)iq) == 100 + sym * nb_tx + ant);
    }
  }
  assert(test_num_cp_mbufs_captured == nb_tx);
  clear_captured_mbufs();

  // A whole UL slot in one message
  assert(du_tx_schedule_ul(ctx, 56, 14, 0, &section, 1));
  for (uint64_t s = 32; s <= 70; s++)
    du_tx_handle_absolute_symbol_tick(ctx, s);
  assert(test_num_cp_mbufs_captured == 1);
  read_cplane_symbols(test_cp_mbufs_captured[0], &start, &num);
  assert(start == 0 && num == 14);

  assert(!du_tx_schedule_ul(ctx, 85, 14, 0, &section, 1));
  assert(!du_tx_schedule_dl(ctx, txdataF, nb_tx, 95, num_symbols, &section, 1));
  assert(!du_tx_schedule_ul(ctx, 85, 0, 0, &section, 1));
  du_tx_scheduler_stats_t stats;
  du_tx_get_stats(ctx, &stats);
  assert(stats.invalid_request == 3);
  assert(stats.total_dl_scheduled == (uint64_t)num_symbols);

  clear_captured_mbufs();
  free_txdata(txdataF, num_symbols * nb_tx);
  cleanup_du_tx_scheduler(ctx);
}

// With slot timing the C-Plane of symbols late in a slot goes T1a before the slot
void test_cplane_slot_timing() {
  printf("test_cplane_slot_timing...\n");
  struct xran_eaxcid_config eaxc = XRAN_EAXCID_CONFIG_OAI;
  void *ctx = init_du_tx_scheduler(0, 106, 200, 270, 100, 350, 100, 480, 1500, FH_COMP_NONE, 16, eaxc, mock_alloc_func, mock_send_func, NULL, NULL, NULL);
  du_tx_scheduler_set_cplane_slot_timing(ctx);
  du_tx_dl_section_t section = {.start_prb = 0, .num_prb = 10, .section_id = 1};
  du_tx_prach_section_t prach = {.num_symbol = 2, .num_prb = 12};

  du_tx_handle_absolute_symbol_tick(ctx, 20);
  // Slot 3 starts at 42: UL C-Plane at 42 - 6 = 36, for symbols 10..13 as for the PRACH at symbol 4
  assert(du_tx_schedule_ul(ctx, 52, 4, 0, &section, 1));
  assert(du_tx_schedule_prach(ctx, 46, 1, &prach));
  for (uint64_t s = 21; s <= 35; s++)
    du_tx_handle_absolute_symbol_tick(ctx, s);
  assert(test_num_cp_mbufs_captured == 0);
  du_tx_handle_absolute_symbol_tick(ctx, 36);
  assert(test_num_cp_mbufs_captured == 2);
  int start, num;
  read_cplane_symbols(test_cp_mbufs_captured[0], &start, &num);
  assert(start == 10 && num == 4);

  // DL symbol 9: C-Plane at 56 - 4 = 52, U-Plane at its own 65 - 3 = 62
  clear_captured_mbufs();
  uint32_t **txdataF = allocate_txdata(1, 106);
  assert(du_tx_schedule_dl(ctx, txdataF, 1, 65, 1, &section, 1));
  for (uint64_t s = 37; s <= 61; s++) {
    du_tx_handle_absolute_symbol_tick(ctx, s);
    assert(test_num_cp_mbufs_captured == (s >= 52 ? 1 : 0) && test_num_mbufs_captured == 0);
  }
  du_tx_handle_absolute_symbol_tick(ctx, 62);
  assert(test_num_mbufs_captured == 1);

  clear_captured_mbufs();
  free_txdata(txdataF, 1);
  cleanup_du_tx_scheduler(ctx);
}

// With T1a_up_max equal to T1a_cp_dl_max both planes share a send symbol: every U-Plane packet
// still follows the C-Plane of its antenna on the wire.
void test_uplane_after_cplane_same_symbol() {
  printf("test_uplane_after_cplane_same_symbol...\n");
  struct xran_eaxcid_config eaxc = XRAN_EAXCID_CONFIG_OAI;
  void *ctx = init_du_tx_scheduler(0, 106, 200, 350, 100, 350, 100, 480, 1500, FH_COMP_NONE, 16, eaxc, mock_alloc_func, mock_send_func, NULL, NULL, NULL);
  uint32_t **txdataF = allocate_txdata(2, 106);
  du_tx_dl_section_t sections[1] = {{.beam_id = 0, .start_prb = 0, .num_prb = 50, .section_id = 1}};

  du_tx_handle_absolute_symbol_tick(ctx, 2);
  assert(du_tx_schedule_dl(ctx, txdataF, 2, 10, 1, sections, 1)); // both planes sent at 10 - 4 = 6
  for (uint64_t s = 3; s <= 6; s++)
    du_tx_handle_absolute_symbol_tick(ctx, s);
  assert(test_num_cp_mbufs_captured == 2 && test_num_mbufs_captured == 4); // 50 PRBs need 2 packets of 1500 bytes
  bool cplane_seen[2] = {false, false};
  for (uint32_t i = 0; i < test_num_order; i++) {
    if (test_order_type[i] == ECPRI_RT_CONTROL_DATA)
      cplane_seen[test_order_port[i]] = true;
    else
      assert(cplane_seen[test_order_port[i]]);
  }

  clear_captured_mbufs();
  free_txdata(txdataF, 2);
  cleanup_du_tx_scheduler(ctx);
}

// A DL symbol whose C-Plane cannot be sent (its bucket is full) loses its U-Plane too, even though
// the U-Plane's own bucket has room.
void test_uplane_dropped_with_cplane() {
  printf("test_uplane_dropped_with_cplane...\n");
  struct xran_eaxcid_config eaxc = XRAN_EAXCID_CONFIG_OAI;
  void *ctx = init_du_tx_scheduler(0, 106, 200, 270, 100, 350, 100, 480, 1500, FH_COMP_NONE, 16, eaxc, mock_alloc_func, mock_send_func, NULL, NULL, NULL);
  uint32_t **txdataF = allocate_txdata(1, 106);
  du_tx_dl_section_t sections[1] = {{.beam_id = 0, .start_prb = 0, .num_prb = 10, .section_id = 1}};

  du_tx_handle_absolute_symbol_tick(ctx, 10);
  // 128 UL grants for OTA 40 fill the bucket of send symbol 40 - 6 = 34
  for (int i = 0; i < 128; i++)
    assert(du_tx_schedule_ul(ctx, 40, 1, i % 4, sections, 1));
  // DL OTA 38: C-Plane at 38 - 4 = 34 (full), U-Plane at 38 - 3 = 35
  assert(du_tx_schedule_dl(ctx, txdataF, 1, 38, 1, sections, 1));
  for (uint64_t s = 11; s <= 40; s++)
    du_tx_handle_absolute_symbol_tick(ctx, s);

  du_tx_scheduler_stats_t stats;
  du_tx_get_stats(ctx, &stats);
  assert(stats.send_queue_full == 1);
  assert(stats.uplane_without_cplane == 1);
  assert(test_num_cp_mbufs_captured == 128);
  assert(test_num_mbufs_captured == 0);

  clear_captured_mbufs();
  free_txdata(txdataF, 1);
  cleanup_du_tx_scheduler(ctx);
}

static int cplane_reports;
static uint32_t cplane_sent_before_report;
static void count_cplane_sent(void *user_data, const struct rte_mbuf *cplane)
{
  assert(user_data == &cplane_reports);
  const struct xran_ecpri_hdr *ecpri = rte_pktmbuf_mtod(cplane, const struct xran_ecpri_hdr *);
  assert(ecpri->cmnhdr.bits.ecpri_mesg_type == ECPRI_RT_CONTROL_DATA);
  cplane_reports++;
  cplane_sent_before_report = test_num_cp_mbufs_captured;
}

// The UL C-Plane messages (section types 1 and 3), and only those, are reported before they go.
void test_ul_cplane_reported() {
  printf("test_ul_cplane_reported...\n");
  struct xran_eaxcid_config eaxc = XRAN_EAXCID_CONFIG_OAI;
  void *ctx = init_du_tx_scheduler(0, 106, 200, 270, 100, 350, 100, 480, 1500, FH_COMP_NONE, 16, eaxc, mock_alloc_func, mock_send_func, NULL, count_cplane_sent, &cplane_reports);
  uint32_t **txdataF = allocate_txdata(1, 106);
  du_tx_dl_section_t sections[1] = {{.beam_id = 0, .start_prb = 0, .num_prb = 10, .section_id = 1}};
  du_tx_prach_section_t prach = {.num_symbol = 12, .num_prb = 12};

  du_tx_handle_absolute_symbol_tick(ctx, 10);
  assert(du_tx_schedule_dl(ctx, txdataF, 1, 30, 1, sections, 1));
  assert(du_tx_schedule_ul(ctx, 40, 1, 0, sections, 1));
  for (uint64_t s = 11; s <= 34; s++)
    du_tx_handle_absolute_symbol_tick(ctx, s);
  assert(cplane_reports == 1); // the UL grant, not the DL C-Plane
  assert(cplane_sent_before_report == 1); // reported before it was sent
  assert(du_tx_schedule_prach(ctx, 50, 1, &prach));
  for (uint64_t s = 35; s <= 44; s++)
    du_tx_handle_absolute_symbol_tick(ctx, s);
  assert(cplane_reports == 2);
  assert(test_num_cp_mbufs_captured == 3);

  clear_captured_mbufs();
  free_txdata(txdataF, 1);
  cleanup_du_tx_scheduler(ctx);
}

// Packets leave at the first symbol start inside T1a, by the exact symbol duration
void test_T1a_windows() {
  printf("test_T1a_windows...\n");
  const struct {
    int mu;
    uint32_t min, max; // uS
    int advance; // symbols
  } windows[] = {{0, 285, 470, 6}, {1, 455, 470, 13}, {1, 419, 470, 13}, {1, 294, 345, 9}, {1, 285, 336, 9}, {1, 96, 196, 5}, {3, 285, 470, 52}};
  struct xran_eaxcid_config eaxc = XRAN_EAXCID_CONFIG_OAI;
  du_tx_dl_section_t sections[1] = {{.beam_id = 0, .start_prb = 0, .num_prb = 10, .section_id = 1}};
  for (size_t i = 0; i < sizeof(windows) / sizeof(windows[0]); i++) {
    const uint32_t min = windows[i].min, max = windows[i].max;
    void *ctx = init_du_tx_scheduler(windows[i].mu, 106, min, max, min, max, min, max, 1500, FH_COMP_NONE, 16, eaxc, mock_alloc_func, mock_send_func, NULL, NULL, NULL);
    uint32_t **txdataF = allocate_txdata(1, 106);
    const uint64_t ota = 100;
    du_tx_handle_absolute_symbol_tick(ctx, 10);
    assert(du_tx_schedule_dl(ctx, txdataF, 1, ota, 1, sections, 1));
    assert(du_tx_schedule_ul(ctx, ota, 1, 0, sections, 1));
    du_tx_handle_absolute_symbol_tick(ctx, 11); // file them
    du_tx_handle_absolute_symbol_tick(ctx, ota - windows[i].advance - 1);
    assert(test_num_cp_mbufs_captured == 0 && test_num_mbufs_captured == 0);
    du_tx_handle_absolute_symbol_tick(ctx, ota - windows[i].advance);
    assert(test_num_cp_mbufs_captured == 2 && test_num_mbufs_captured == 1);
    clear_captured_mbufs();
    free_txdata(txdataF, 1);
    cleanup_du_tx_scheduler(ctx);
  }

  // Symbols start 107.1 and 116.1 uS ahead at mu 3, neither in this window: refused
  fflush(stdout);
  pid_t pid = fork();
  if (pid == 0) {
    signal(SIGABRT, SIG_DFL);
    init_du_tx_scheduler(3, 106, 110, 111, 110, 111, 110, 111, 1500, FH_COMP_NONE, 16, eaxc, mock_alloc_func, mock_send_func, NULL, NULL, NULL);
    _exit(0);
  }
  int status;
  assert(pid > 0 && waitpid(pid, &status, 0) == pid);
  assert(!WIFEXITED(status) || WEXITSTATUS(status) != 0);
}

int main(int argc, char **argv) {
  int ret = rte_eal_init(argc, argv);
  if (ret < 0) rte_exit(EXIT_FAILURE, "Error with EAL initialization\n");

  mbuf_pool = rte_pktmbuf_pool_create("MBUF_POOL", NUM_MBUFS, MBUF_CACHE_SIZE, 0, MBUF_SIZE, rte_socket_id());
  if (mbuf_pool == NULL) rte_exit(EXIT_FAILURE, "Cannot create mbuf pool\n");

  test_basic_scheduling();
  test_T1a_windows();
  test_too_far_ahead();
  test_seq_id_follows_send_order();
  test_wire_format();
  test_multi_section();
  test_mtu_fragmentation();
  test_wide_carrier_prb_counts();
  test_late_enqueue();
  test_compression();
  test_dl_cplane_auto_scheduling();
  test_ul_grant_scheduling();
  test_dl_cplane_too_late();
  test_multi_symbol();
  test_cplane_slot_timing();
  test_uplane_after_cplane_same_symbol();
  test_uplane_dropped_with_cplane();
  test_ul_cplane_reported();
  test_cplane_dl_wire_fields();
  test_send_on_catch_up();
  test_producer_races_tick();

  printf("All tests passed.\n");
  return 0;
}
