#include "du_packet_processor.h"
#include "xran_pkt_api.h"
#include "fh_compression.h"
#include <rte_byteorder.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include "assertions.h"
#include "log.h"
#include <rte_ring.h>
#include <rte_mbuf.h>
#include "fh_symbol.h"

#define DU_MAX_UL_ANTENNAS 4 // UL antennas the packet processor buffers per symbol
#define MAX_RX_FRAGMENTS 16 // packets per antenna and symbol: 273 PRBs at MTU 1500 take 10
#define NUM_CONCURRENT_UL_SYMBOL_WINDOWS 1024
#define UL_JOB_RING_SIZE NUM_CONCURRENT_UL_SYMBOL_WINDOWS

#define MAX_UL_SECTIONS 4 // sections the C-Plane may announce per antenna and symbol

/* A section a UL C-Plane message announced */
typedef struct {
  int section_id;
  int start_prb;
  int num_prb;
} ul_section_t;

/* UL U-Plane of one antenna for one symbol */
typedef struct {
  bool expected;
  ul_section_t sections[MAX_UL_SECTIONS];
  int num_sections;
  struct {
    int start_prbc;
    int num_prbc;
    void *iq_data;
    void *mbuf;
  } rx_fragments[MAX_RX_FRAGMENTS];
  int num_rx_fragments;
} ul_antenna_rx_t;

typedef struct {
  ul_antenna_rx_t per_antenna[DU_MAX_UL_ANTENNAS];
  int expected_iq;
  int received_iq;
  uint64_t absolute_symbol;
  fh_comp_method_t comp_method;
  uint8_t iq_width;
} ul_symbol_job_t;

typedef struct {
  ul_symbol_job_t ul_symbol_jobs[UL_JOB_RING_SIZE - 1];
  ul_symbol_job_t *ul_symbol_rx_window[NUM_CONCURRENT_UL_SYMBOL_WINDOWS];
  
  uint64_t current_absolute_symbol;
  uint64_t window_tail_symbol;
  
  struct rte_ring *ul_free_jobs;
  struct rte_ring *ul_ready_jobs;
  ul_symbol_job_t *ul_held_job; // dequeued by du_packet_processor_read_ul_iq_upto() but past its bound
  
  uint32_t Ta4_min_sym_diff;
  uint32_t Ta4_max_sym_diff;
  
  struct xran_eaxcid_config eaxcid_config;
  
  int numerology;
  int num_prb;
  size_t mtu;
  bool fdd_mode;
  
  du_packet_processor_stats_t stats;
  
  uint8_t ul_symbol_bitmask[FH_SYMBOL_BITMASK_SIZE];
  uint16_t symbol_bitmask_length;
  bool static_comp; // no udCompHdr in the U-Plane
} du_packet_processor_context_t;

void *init_du_packet_processor(int numerology,
                               int num_prb,
                               uint32_t Ta4_min_uS,
                               uint32_t Ta4_max_uS,
                               int num_ul_slots,
                               int num_ul_symbols,
                               int tdd_pattern_length_slots,
                               bool fdd_mode,
                               size_t mtu,
                               struct xran_eaxcid_config eaxcid_config)
{
  du_packet_processor_context_t *ctx = calloc(1, sizeof(*ctx));
  ctx->current_absolute_symbol = 0;
  ctx->num_prb = num_prb;
  ctx->numerology = numerology;
  ctx->mtu = mtu;
  ctx->fdd_mode = fdd_mode;
  
  AssertFatal(Ta4_min_uS <= Ta4_max_uS, "Ta4 window must have min <= max\n");
  ctx->Ta4_min_sym_diff = fh_us_to_symbols(numerology, Ta4_min_uS);
  ctx->Ta4_max_sym_diff = fh_us_to_symbols(numerology, Ta4_max_uS);
  
  ctx->ul_ready_jobs = rte_ring_create("du_ul_ready_jobs", UL_JOB_RING_SIZE, rte_socket_id(), 0);
  AssertFatal(ctx->ul_ready_jobs != NULL, "Failed to create ring du_ul_ready_jobs\n");
  ctx->ul_free_jobs = rte_ring_create("du_ul_free_jobs", UL_JOB_RING_SIZE, rte_socket_id(), 0);
  AssertFatal(ctx->ul_free_jobs != NULL, "Failed to create ring du_ul_free_jobs\n");
  for (int i = 0; i < UL_JOB_RING_SIZE - 1; i++) {
    rte_ring_enqueue(ctx->ul_free_jobs, (void *)&ctx->ul_symbol_jobs[i]);
  }
  
  ctx->eaxcid_config = eaxcid_config;

  AssertFatal(fdd_mode || (tdd_pattern_length_slots > 0 && tdd_pattern_length_slots * NR_SYMBOLS_PER_SLOT <= FH_SYMBOL_BITMASK_SIZE * 8),
              "TDD period of %d slots not supported, at most %d\n",
              tdd_pattern_length_slots,
              FH_SYMBOL_BITMASK_SIZE * 8 / NR_SYMBOLS_PER_SLOT);
  // In FDD every symbol is UL, so a one-slot period describes it
  ctx->symbol_bitmask_length = (fdd_mode ? 1 : tdd_pattern_length_slots) * NR_SYMBOLS_PER_SLOT;
  
  if (fdd_mode) {
    memset(ctx->ul_symbol_bitmask, 0xFF, FH_SYMBOL_BITMASK_SIZE);
  } else {
    int last_bit = ctx->symbol_bitmask_length - 1;
    for (int i = 0; i < num_ul_slots * NR_SYMBOLS_PER_SLOT + num_ul_symbols; i++) {
      fh_bitmap_set(ctx->ul_symbol_bitmask, last_bit - i);
    }
  }
  
  return ctx;
}

void cleanup_du_packet_processor(void *context)
{
  du_packet_processor_context_t *ctx = (du_packet_processor_context_t *)context;
  if (ctx) {
    if (ctx->ul_ready_jobs) {
      rte_ring_free(ctx->ul_ready_jobs);
    }
    if (ctx->ul_free_jobs) {
      rte_ring_free(ctx->ul_free_jobs);
    }
    free(ctx);
  }
}

static uint64_t ul_expiry_symbol(const du_packet_processor_context_t *ctx)
{
  return ctx->current_absolute_symbol >= ctx->Ta4_max_sym_diff ? ctx->current_absolute_symbol - ctx->Ta4_max_sym_diff : 0;
}

// Releases UL symbol jobs strictly in symbol order, from the window tail: a symbol nothing was
// expected for as an empty job once its OTA has passed, a job as soon as all its expected PRBs
// have arrived, and any job once its Ta4 window has closed. Symbols that are not UL are skipped.
static void release_ul_jobs(du_packet_processor_context_t *ctx)
{
  uint64_t expiry_symbol = ul_expiry_symbol(ctx);
  while (ctx->window_tail_symbol <= ctx->current_absolute_symbol) {
    uint64_t symbol = ctx->window_tail_symbol;
    if (!fh_bitmap_test(ctx->ul_symbol_bitmask, symbol % ctx->symbol_bitmask_length)) {
      ctx->window_tail_symbol++;
      continue;
    }
    uint32_t job_index = symbol % NUM_CONCURRENT_UL_SYMBOL_WINDOWS;
    ul_symbol_job_t *job = ctx->ul_symbol_rx_window[job_index];
    if (job && job->received_iq < job->expected_iq && symbol > expiry_symbol)
      break;
    if (job) {
      ctx->ul_symbol_rx_window[job_index] = NULL;
    } else {
      if (rte_ring_dequeue(ctx->ul_free_jobs, (void **)&job) != 0) {
        ctx->stats.application_too_slow++;
        return;
      }
      memset(job, 0, sizeof(*job));
      job->absolute_symbol = symbol;
    }
    if (rte_ring_enqueue(ctx->ul_ready_jobs, (void *)job) != 0)
      ctx->stats.application_too_slow++;
    ctx->window_tail_symbol++;
  }
}

void du_packet_processor_handle_absolute_symbol_tick(void *context, uint64_t absolute_symbol)
{
  du_packet_processor_context_t *ctx = (du_packet_processor_context_t *)context;
  if (ctx->current_absolute_symbol == 0) {
    ctx->current_absolute_symbol = absolute_symbol - 1;
    ctx->window_tail_symbol = absolute_symbol > ctx->Ta4_max_sym_diff ? absolute_symbol - ctx->Ta4_max_sym_diff : 0;
  }
  ctx->current_absolute_symbol = absolute_symbol;
  
  if (ctx->current_absolute_symbol >= ctx->Ta4_max_sym_diff)
    release_ul_jobs(ctx);
}

/* What a U-Plane packet's eCPRI and radio application headers say: its eAxC's ruPortId and OTA symbol */
typedef struct {
  uint8_t ru_port;
  int32_t symbols_since_ota; // how late the packet is, from its symbol's OTA to now
  uint64_t absolute_symbol;
} uplane_header_t;

/* Reads the headers before the first data section and counts the receive time in hist */
static bool read_uplane_header(du_packet_processor_context_t *ctx, struct rte_mbuf *pkt, fh_histogram_t *hist, uplane_header_t *hdr)
{
  if (rte_pktmbuf_data_len(pkt) < sizeof(struct xran_ecpri_hdr) + sizeof(struct radio_app_common_hdr))
    return false;
  const struct xran_ecpri_hdr *ecpri_hdr = rte_pktmbuf_mtod(pkt, const struct xran_ecpri_hdr *);
  xran_decompose_cid(ecpri_hdr->ecpri_xtc_id, &ctx->eaxcid_config, NULL, NULL, NULL, &hdr->ru_port);

  const struct radio_app_common_hdr *apphdr = (const struct radio_app_common_hdr *)(ecpri_hdr + 1);
  typeof(apphdr->sf_slot_sym) sf_slot_sym = {.value = rte_be_to_cpu_16(apphdr->sf_slot_sym.value)};
  int32_t diff = fh_header_symbol_diff(ctx->numerology,
                                       ctx->current_absolute_symbol,
                                       apphdr->frame_id,
                                       sf_slot_sym.subframe_id,
                                       sf_slot_sym.slot_id,
                                       sf_slot_sym.symb_id);
  hdr->symbols_since_ota = -diff;
  hdr->absolute_symbol = ctx->current_absolute_symbol + diff;
  fh_histogram_count(hist, hdr->symbols_since_ota);
  return true;
}

void du_packet_processor_set_static_compression(void *context)
{
  ((du_packet_processor_context_t *)context)->static_comp = true;
}

/* Bytes of one PRB of U-Plane IQ */
static uint32_t prb_bytes(fh_comp_method_t comp_method, uint8_t iq_width)
{
  return comp_method == FH_COMP_NONE ? FH_VALS_PER_PRB * sizeof(int16_t) : FH_COMP_PRB_BYTES(iq_width);
}

/* Strips the headers up to the IQ data of the first data section. Returns the IQ data, NULL if the
 * packet is too short; iq_len is set to the bytes left from there */
static void *strip_to_iq_data(struct rte_mbuf *pkt, bool has_comp_hdr, uint16_t *start_prbu, uint16_t *num_prbu, uint16_t *section_id, uint32_t *iq_len)
{
  const struct data_section_hdr *section =
      (const struct data_section_hdr *)rte_pktmbuf_adj(pkt, sizeof(struct xran_ecpri_hdr) + sizeof(struct radio_app_common_hdr));
  if (!section || rte_pktmbuf_data_len(pkt) < sizeof(*section))
    return NULL;
  struct data_section_hdr fields = {.fields.all_bits = rte_be_to_cpu_32(section->fields.all_bits)};
  *start_prbu = fields.fields.start_prbu;
  *num_prbu = fields.fields.num_prbu;
  *section_id = fields.fields.sect_id;
  void *iq = rte_pktmbuf_adj(pkt, sizeof(*section) + (has_comp_hdr ? sizeof(struct data_section_compression_hdr) : 0));
  *iq_len = iq ? rte_pktmbuf_data_len(pkt) : 0;
  return iq;
}

void du_packet_processor_handle_uplane_packet(void *context, void *pkt)
{
  du_packet_processor_context_t *ctx = (du_packet_processor_context_t *)context;
  ctx->stats.total_uplane_received++;

  // Compression is per symbol job, so find the job before reading the data section
  uplane_header_t hdr;
  if (!read_uplane_header(ctx, pkt, &ctx->stats.ul_uplane_hist, &hdr)) {
    rte_pktmbuf_free(pkt);
    return;
  }
  if (hdr.symbols_since_ota < (int32_t)ctx->Ta4_min_sym_diff) {
    ctx->stats.uplane_err_early++;
    rte_pktmbuf_free(pkt);
    return;
  }
  if (hdr.symbols_since_ota > (int32_t)ctx->Ta4_max_sym_diff) {
    ctx->stats.uplane_err_late++;
    rte_pktmbuf_free(pkt);
    return;
  }

  bool is_ul_symbol = fh_bitmap_test(ctx->ul_symbol_bitmask, hdr.absolute_symbol % ctx->symbol_bitmask_length);
  if (!is_ul_symbol) {
    ctx->stats.ul_tdd_mismatch++;
    rte_pktmbuf_free(pkt);
    return;
  }

  ul_symbol_job_t *job = ctx->ul_symbol_rx_window[hdr.absolute_symbol % NUM_CONCURRENT_UL_SYMBOL_WINDOWS];
  if (!job || job->absolute_symbol != hdr.absolute_symbol) {
    ctx->stats.uplane_err_late++;
    rte_pktmbuf_free(pkt);
    return;
  }

  if (hdr.ru_port >= DU_MAX_UL_ANTENNAS) {
    LOG_W(HW, "Antenna id (%d) exceeds supported value %d\n", hdr.ru_port, DU_MAX_UL_ANTENNAS);
    rte_pktmbuf_free(pkt);
    return;
  }
  ul_antenna_rx_t *ant = &job->per_antenna[hdr.ru_port];
  if (!ant->expected) {
    ctx->stats.uplane_not_announced++;
    rte_pktmbuf_free(pkt);
    return;
  }

  uint16_t start_prbu, num_prbu, section_id;
  uint32_t iq_len;
  void *iq_data_start = strip_to_iq_data(pkt, job->comp_method != FH_COMP_NONE && !ctx->static_comp, &start_prbu, &num_prbu, &section_id, &iq_len);
  if (!iq_data_start) {
    LOG_W(HW, "Error reading UL packet\n");
    rte_pktmbuf_free(pkt);
    return;
  }
  if (num_prbu == 0)
    num_prbu = ctx->num_prb;
  if (iq_len < num_prbu * prb_bytes(job->comp_method, job->iq_width)) {
    ctx->stats.uplane_truncated++;
    rte_pktmbuf_free(pkt);
    return;
  }
  // Only what the C-Plane announced: its section, within its PRBs
  bool announced = false;
  for (int i = 0; i < ant->num_sections && !announced; i++) {
    const ul_section_t *sec = &ant->sections[i];
    announced = sec->section_id == section_id && start_prbu >= sec->start_prb && start_prbu + num_prbu <= sec->start_prb + sec->num_prb;
  }
  if (!announced) {
    ctx->stats.uplane_not_announced++;
    rte_pktmbuf_free(pkt);
    return;
  }

  if (ant->num_rx_fragments == MAX_RX_FRAGMENTS) {
    ctx->stats.uplane_too_many_fragments++;
    rte_pktmbuf_free(pkt);
    return;
  }
  int frag_idx = ant->num_rx_fragments++;
  ant->rx_fragments[frag_idx].iq_data = iq_data_start;
  ant->rx_fragments[frag_idx].mbuf = pkt;
  ant->rx_fragments[frag_idx].start_prbc = start_prbu;
  ant->rx_fragments[frag_idx].num_prbc = num_prbu;

  job->received_iq += num_prbu;
  if (job->received_iq >= job->expected_iq)
    release_ul_jobs(ctx);
}

void du_packet_processor_expect_ul_symbol(void *context, uint64_t absolute_symbol, int ant_id, int section_id, int start_prb, int num_prb, fh_comp_method_t comp_method, uint8_t iq_width)
{
  du_packet_processor_context_t *ctx = (du_packet_processor_context_t *)context;
  if (ant_id < 0 || ant_id >= DU_MAX_UL_ANTENNAS || start_prb < 0 || num_prb <= 0 || start_prb + num_prb > ctx->num_prb) {
    ctx->stats.expect_invalid++;
    return;
  }
  // Already released, or so far ahead that its window entry is still in use
  if (ctx->current_absolute_symbol == 0 || absolute_symbol < ctx->window_tail_symbol
      || absolute_symbol >= ctx->window_tail_symbol + NUM_CONCURRENT_UL_SYMBOL_WINDOWS) {
    ctx->stats.expect_out_of_window++;
    return;
  }
  // Only UL symbols are ever released
  if (!fh_bitmap_test(ctx->ul_symbol_bitmask, absolute_symbol % ctx->symbol_bitmask_length)) {
    ctx->stats.ul_tdd_mismatch++;
    return;
  }
  uint32_t job_index = absolute_symbol % NUM_CONCURRENT_UL_SYMBOL_WINDOWS;
  ul_symbol_job_t *job = ctx->ul_symbol_rx_window[job_index];
  
  if (!job) {
    int ret = rte_ring_dequeue(ctx->ul_free_jobs, (void **)&job);
    if (ret != 0) {
      ctx->stats.application_too_slow++;
      return;
    }
    job->absolute_symbol = absolute_symbol;
    job->expected_iq = 0;
    job->received_iq = 0;
    job->comp_method = comp_method;
    job->iq_width = iq_width;
    for (int j = 0; j < DU_MAX_UL_ANTENNAS; j++) {
      job->per_antenna[j].expected = false;
      job->per_antenna[j].num_sections = 0;
      job->per_antenna[j].num_rx_fragments = 0;
      for (int k = 0; k < MAX_RX_FRAGMENTS; k++) {
        job->per_antenna[j].rx_fragments[k].iq_data = NULL;
        job->per_antenna[j].rx_fragments[k].mbuf = NULL;
      }
    }
    ctx->ul_symbol_rx_window[job_index] = job;
  }
  
  ul_antenna_rx_t *ant = &job->per_antenna[ant_id];
  if (ant->num_sections == MAX_UL_SECTIONS) {
    ctx->stats.expect_invalid++;
    return;
  }
  ant->expected = true;
  ant->sections[ant->num_sections++] = (ul_section_t){.section_id = section_id, .start_prb = start_prb, .num_prb = num_prb};
  job->expected_iq += num_prb;
}

int du_packet_processor_get_ready_ul_job_count(void *context)
{
  du_packet_processor_context_t *ctx = (du_packet_processor_context_t *)context;
  if (ctx == NULL)
    return 0;
  return rte_ring_count(ctx->ul_ready_jobs) + (ctx->ul_held_job != NULL);
}

static void unpack_ul_job(du_packet_processor_context_t *ctx, ul_symbol_job_t *job, uint32_t **rxdataF, int nb_rx)
{
  for (int aatx = 0; aatx < nb_rx; aatx++) {
    memset(rxdataF[aatx], 0, ctx->num_prb * NR_NB_SC_PER_RB * sizeof(uint32_t));
    if (job->per_antenna[aatx].num_rx_fragments == 0) {
      continue;
    }
    for (int k = 0; k < job->per_antenna[aatx].num_rx_fragments; k++) {
      fh_unpack_prbs(job->comp_method,
                     job->iq_width,
                     job->per_antenna[aatx].rx_fragments[k].start_prbc,
                     job->per_antenna[aatx].rx_fragments[k].num_prbc,
                     job->per_antenna[aatx].rx_fragments[k].iq_data,
                     rxdataF[aatx]);
      if (job->per_antenna[aatx].rx_fragments[k].mbuf) {
        rte_pktmbuf_free(job->per_antenna[aatx].rx_fragments[k].mbuf);
      }
    }
  }
  int ret = rte_ring_enqueue(ctx->ul_free_jobs, (void *)job);
  AssertFatal(ret == 0,
              "Failed to enqueue to ring du_ul_free_jobs. du_ul_free_jobs num_elements %d\n",
              rte_ring_count(ctx->ul_free_jobs));
}

void du_packet_processor_read_ul_iq(void *context, uint32_t **rxdataF, int nb_rx, uint64_t *hyper_frame, int *frame, int *slot, int *symbol)
{
  du_packet_processor_context_t *ctx = (du_packet_processor_context_t *)context;
  if (ctx == NULL)
    return;
  ul_symbol_job_t *job = ctx->ul_held_job;
  ctx->ul_held_job = NULL;
  while (job == NULL) {
    if (rte_ring_dequeue(ctx->ul_ready_jobs, (void **)&job) != 0)
      job = NULL;
    rte_pause();
  }

  fh_split_absolute_symbol(ctx->numerology, job->absolute_symbol, hyper_frame, frame, slot, symbol);
  unpack_ul_job(ctx, job, rxdataF, nb_rx);
}

bool du_packet_processor_read_ul_iq_upto(void *context, uint32_t **rxdataF, int nb_rx, uint64_t last_absolute_symbol, uint64_t *absolute_symbol)
{
  du_packet_processor_context_t *ctx = (du_packet_processor_context_t *)context;
  ul_symbol_job_t *job = ctx->ul_held_job;
  ctx->ul_held_job = NULL;
  if (job == NULL && rte_ring_dequeue(ctx->ul_ready_jobs, (void **)&job) != 0)
    return false;
  if (job->absolute_symbol > last_absolute_symbol) {
    ctx->ul_held_job = job;
    return false;
  }
  *absolute_symbol = job->absolute_symbol;
  unpack_ul_job(ctx, job, rxdataF, nb_rx);
  return true;
}

void du_packet_processor_get_stats(void *context, du_packet_processor_stats_t *out)
{
  du_packet_processor_context_t *ctx = (du_packet_processor_context_t *)context;
  if (ctx && out) {
    *out = ctx->stats;
  }
}

void du_packet_processor_print_stats(void *context)
{
  du_packet_processor_context_t *ctx = (du_packet_processor_context_t *)context;
  if (ctx == NULL)
    return;

  LOG_I(HW, "ODU Packet Processor Stats:\n");
  LOG_I(HW, "  Total U-Plane Packets received: %lu\n", ctx->stats.total_uplane_received);
  if (ctx->stats.uplane_err_early > 0)
    LOG_I(HW, "  U-Plane Timing Early Errors: %lu\n", ctx->stats.uplane_err_early);
  if (ctx->stats.uplane_err_late > 0)
    LOG_I(HW, "  U-Plane Timing Late Errors: %lu\n", ctx->stats.uplane_err_late);
  if (ctx->stats.ul_tdd_mismatch > 0)
    LOG_I(HW, "  UL TDD Mismatch Errors: %lu\n", ctx->stats.ul_tdd_mismatch);
  if (ctx->stats.expect_invalid > 0)
    LOG_I(HW, "  UL Expectations Refused (antenna or sections): %lu\n", ctx->stats.expect_invalid);
  if (ctx->stats.uplane_not_announced > 0)
    LOG_I(HW, "  UL U-Plane Not Announced By C-Plane: %lu\n", ctx->stats.uplane_not_announced);
  if (ctx->stats.uplane_truncated > 0)
    LOG_I(HW, "  UL U-Plane Shorter Than Its PRBs: %lu\n", ctx->stats.uplane_truncated);
  if (ctx->stats.uplane_too_many_fragments > 0)
    LOG_I(HW, "  UL U-Plane Beyond The Packets Per Symbol: %lu\n", ctx->stats.uplane_too_many_fragments);
  if (ctx->stats.application_too_slow > 0)
    LOG_I(HW, "  Application Too Slow Errors: %lu\n", ctx->stats.application_too_slow);
  if (ctx->stats.expect_out_of_window > 0)
    LOG_I(HW, "  UL Expectations Outside The Window: %lu\n", ctx->stats.expect_out_of_window);
  if (ctx->stats.out_of_mbufs > 0)
    LOG_I(HW, "  Out Of Mbufs Errors: %lu\n", ctx->stats.out_of_mbufs);

  fh_histogram_print("UL U-Plane", &ctx->stats.ul_uplane_hist, ctx->Ta4_min_sym_diff, ctx->Ta4_max_sym_diff);
}
