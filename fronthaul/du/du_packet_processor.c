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

#define DU_MAX_UL_ANTENNAS 4 // UL and PRACH antennas the packet processor buffers per symbol
#define MAX_RX_FRAGMENTS 16 // packets per antenna and symbol: 273 PRBs at MTU 1500 take 10
#define NUM_CONCURRENT_UL_SYMBOL_WINDOWS 1024
#define UL_JOB_RING_SIZE NUM_CONCURRENT_UL_SYMBOL_WINDOWS

#define PRACH_JOB_RING_SIZE 1024

typedef struct {
  bool expected;
  bool completed;
  bool unread; // released to the reader and not read yet: the reader owns it until it clears this
  uint64_t start_absolute_symbol;
  uint32_t num_symbols;
  int slot_in_frame;
  int antenna_id;
  int section_id;
  int start_prb;
  int num_prb;
  fh_comp_method_t comp_method;
  uint8_t iq_width;
  int kbar;

  int16_t accumulated_iq[FH_PRACH_NUM_PRBS * 24]; // 24 values per PRB
} prach_job_t;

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
  
  prach_job_t prach_jobs[FH_MAX_SLOTS_PER_FRAME][DU_MAX_UL_ANTENNAS];
  uint64_t prach_window_tail_symbol;
  struct rte_ring *prach_ready_jobs;
  prach_job_t *prach_held_job; // dequeued by du_packet_processor_read_prach_iq_upto() but past its bound
  
  uint32_t Ta4_min_sym_diff;
  uint32_t Ta4_max_sym_diff;
  
  struct xran_eaxcid_config eaxcid_config;
  int prach_eaxc_offset;
  int prach_kbar;
  bool static_comp; // no udCompHdr in the U-Plane
  
  int numerology;
  int num_prb;
  size_t mtu;
  bool fdd_mode;
  
  du_packet_processor_stats_t stats;
  
  uint8_t ul_symbol_bitmask[FH_SYMBOL_BITMASK_SIZE];
  uint16_t symbol_bitmask_length;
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
                               int prach_eaxc_offset,
                               int prach_kbar,
                               struct xran_eaxcid_config eaxcid_config)
{
  du_packet_processor_context_t *ctx = calloc(1, sizeof(*ctx));
  ctx->current_absolute_symbol = 0;
  ctx->num_prb = num_prb;
  ctx->numerology = numerology;
  ctx->mtu = mtu;
  ctx->prach_eaxc_offset = prach_eaxc_offset;
  AssertFatal(prach_kbar >= 0 && prach_kbar + FH_PRACH_NUM_SUBCARRIERS * 2 <= FH_PRACH_NUM_PRBS * FH_VALS_PER_PRB,
              "PRACH kbar %d leaves fewer than %d subcarriers in %d PRBs\n",
              prach_kbar,
              FH_PRACH_NUM_SUBCARRIERS,
              FH_PRACH_NUM_PRBS);
  ctx->prach_kbar = prach_kbar;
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
  
  ctx->prach_ready_jobs = rte_ring_create("du_prach_ready_jobs", PRACH_JOB_RING_SIZE, rte_socket_id(), 0);
  AssertFatal(ctx->prach_ready_jobs != NULL, "Failed to create ring du_prach_ready_jobs\n");
  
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
    if (ctx->prach_ready_jobs) {
      rte_ring_free(ctx->prach_ready_jobs);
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
    ctx->prach_window_tail_symbol = ctx->window_tail_symbol;
  }
  ctx->current_absolute_symbol = absolute_symbol;
  
  if (ctx->current_absolute_symbol >= ctx->Ta4_max_sym_diff) {
    uint64_t window_expiry_symbol = ul_expiry_symbol(ctx);
    release_ul_jobs(ctx);
    
    while (ctx->prach_window_tail_symbol <= window_expiry_symbol) {
      uint64_t sym = ctx->prach_window_tail_symbol;
      int num_slots_per_frame = fh_slots_per_frame(ctx->numerology);
      int slot_idx = (sym / NR_SYMBOLS_PER_SLOT) % num_slots_per_frame;
      int prev_slot_idx = (slot_idx + num_slots_per_frame - 1) % num_slots_per_frame;
      
      for (int s = 0; s < 2; s++) {
        int check_slot = (s == 0) ? slot_idx : prev_slot_idx;
        for (int ant = 0; ant < DU_MAX_UL_ANTENNAS; ant++) {
          prach_job_t *job = &ctx->prach_jobs[check_slot][ant];
          if (job->expected && !job->completed) {
            if (job->start_absolute_symbol + job->num_symbols - 1 == sym) {
              job->completed = true;
              __atomic_store_n(&job->unread, true, __ATOMIC_RELEASE);
              int ret = rte_ring_enqueue(ctx->prach_ready_jobs, (void *)job);
              if (ret != 0) {
                __atomic_store_n(&job->unread, false, __ATOMIC_RELEASE);
                ctx->stats.application_too_slow++;
              }
            }
          }
        }
      }
      ctx->prach_window_tail_symbol++;
    }
  }
}

/* What a U-Plane packet's eCPRI and radio application headers say: its eAxC's ruPortId and OTA symbol */
typedef struct {
  uint8_t ru_port;
  int32_t symbols_since_ota; // how late the packet is, from its symbol's OTA to now
  uint64_t absolute_symbol;
  int slot_in_frame;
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
  hdr->slot_in_frame = sf_slot_sym.slot_id + sf_slot_sym.subframe_id * (1 << ctx->numerology);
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

uint32_t du_packet_processor_get_ul_window_symbols(void *context)
{
  du_packet_processor_context_t *ctx = (du_packet_processor_context_t *)context;
  return ctx->Ta4_max_sym_diff;
}

void du_packet_processor_expect_prach_occasion(void *context, uint64_t start_absolute_symbol, int num_symbols, int slot_in_frame, int ant_id, int section_id, int start_prb, int num_prb, fh_comp_method_t comp_method, uint8_t iq_width)
{
  du_packet_processor_context_t *ctx = (du_packet_processor_context_t *)context;
  if (!ctx)
    return;
  if (slot_in_frame < 0 || slot_in_frame >= FH_MAX_SLOTS_PER_FRAME || ant_id < 0 || ant_id >= DU_MAX_UL_ANTENNAS) {
    ctx->stats.expect_invalid++;
    return;
  }
  // Released at its last symbol: refuse an occasion already past that point, or a frame or more
  // ahead, where it would replace the occasion of the same slot in the current frame
  if (ctx->current_absolute_symbol == 0 || start_absolute_symbol + num_symbols - 1 < ctx->prach_window_tail_symbol
      || start_absolute_symbol >= ctx->current_absolute_symbol + fh_symbols_per_frame(ctx->numerology)) {
    ctx->stats.prach_expect_out_of_window++;
    return;
  }

  prach_job_t *job = &ctx->prach_jobs[slot_in_frame][ant_id];
  // The previous occasion of this slot and antenna is still the reader's
  if (__atomic_load_n(&job->unread, __ATOMIC_ACQUIRE)) {
    ctx->stats.prach_expect_unread++;
    return;
  }
  job->expected = true;
  job->completed = false;
  job->start_absolute_symbol = start_absolute_symbol;
  job->num_symbols = num_symbols;
  job->slot_in_frame = slot_in_frame;
  job->antenna_id = ant_id;
  job->section_id = section_id;
  job->start_prb = start_prb;
  job->num_prb = num_prb;
  job->comp_method = comp_method;
  job->iq_width = iq_width;
  job->kbar = ctx->prach_kbar;
  memset(job->accumulated_iq, 0, sizeof(job->accumulated_iq));
}

void du_packet_processor_handle_prach_uplane_packet(void *context, void *pkt)
{
  du_packet_processor_context_t *ctx = (du_packet_processor_context_t *)context;
  ctx->stats.total_prach_uplane_received++;

  uplane_header_t hdr;
  if (!read_uplane_header(ctx, pkt, &ctx->stats.prach_uplane_hist, &hdr)) {
    rte_pktmbuf_free(pkt);
    return;
  }
  if (hdr.symbols_since_ota < (int32_t)ctx->Ta4_min_sym_diff) {
    ctx->stats.prach_uplane_err_early++;
    rte_pktmbuf_free(pkt);
    return;
  }
  if (hdr.symbols_since_ota > (int32_t)ctx->Ta4_max_sym_diff) {
    ctx->stats.prach_uplane_err_late++;
    rte_pktmbuf_free(pkt);
    return;
  }

  int aarx = hdr.ru_port - ctx->prach_eaxc_offset;
  if (aarx < 0 || aarx >= DU_MAX_UL_ANTENNAS || hdr.slot_in_frame >= FH_MAX_SLOTS_PER_FRAME) {
    rte_pktmbuf_free(pkt);
    return;
  }

  prach_job_t *job = &ctx->prach_jobs[hdr.slot_in_frame][aarx];
  if (!job->expected || job->completed || hdr.absolute_symbol < job->start_absolute_symbol
      || hdr.absolute_symbol >= job->start_absolute_symbol + job->num_symbols) {
    ctx->stats.prach_missing_expect_job++;
    rte_pktmbuf_free(pkt);
    return;
  }

  uint16_t start_prbu, num_prbu, section_id;
  uint32_t iq_len;
  void *iq_data_start = strip_to_iq_data(pkt, job->comp_method != FH_COMP_NONE && !ctx->static_comp, &start_prbu, &num_prbu, &section_id, &iq_len);
  if (!iq_data_start) {
    rte_pktmbuf_free(pkt);
    return;
  }
  if (section_id != job->section_id) {
    ctx->stats.uplane_not_announced++;
    rte_pktmbuf_free(pkt);
    return;
  }
  // Uncompressed, the O-RU sends the 139 subcarriers kbar values in; compressed, all 12 PRBs
  int payload_len_shorts = job->kbar + FH_PRACH_NUM_SUBCARRIERS * 2;
  uint32_t payload_bytes = job->comp_method != FH_COMP_NONE ? FH_PRACH_NUM_PRBS * prb_bytes(job->comp_method, job->iq_width)
                                                            : payload_len_shorts * sizeof(int16_t);
  if (iq_len < payload_bytes) {
    ctx->stats.prach_uplane_truncated++;
    rte_pktmbuf_free(pkt);
    return;
  }

  int16_t tmp_buf[FH_PRACH_NUM_PRBS * FH_VALS_PER_PRB] = {0};
  if (job->comp_method != FH_COMP_NONE) {
    fh_decompress_prbs(job->comp_method, job->iq_width, FH_PRACH_NUM_PRBS, (const int8_t *)iq_data_start, tmp_buf);
  } else {
    const uint16_t *source = (const uint16_t *)iq_data_start;
    uint16_t *destination = (uint16_t *)tmp_buf;
    for (int j = 0; j < payload_len_shorts; j++) {
      destination[j] = rte_bswap16(source[j]);
    }
  }
  
  for (int j = 0; j < FH_PRACH_NUM_PRBS * FH_VALS_PER_PRB; j++) {
    job->accumulated_iq[j] += tmp_buf[j];
  }
  
  rte_pktmbuf_free(pkt);
}

int du_packet_processor_get_ready_prach_job_count(void *context)
{
  du_packet_processor_context_t *ctx = (du_packet_processor_context_t *)context;
  if (ctx == NULL) return 0;
  return rte_ring_count(ctx->prach_ready_jobs) + (ctx->prach_held_job != NULL);
}

static void read_prach_job(du_packet_processor_context_t *ctx, prach_job_t *job, int16_t *rxdata, int *antenna, int *section_id)
{
  if (antenna) *antenna = job->antenna_id;
  if (section_id) *section_id = job->section_id;
  for (int i = 0; i < 139 * 2; i++) {
    rxdata[i] = job->accumulated_iq[job->kbar + i];
  }
  // Hand the job back to the packet processor for the next occasion of its slot and antenna
  __atomic_store_n(&job->unread, false, __ATOMIC_RELEASE);
}

void du_packet_processor_read_prach_iq(void *context, int16_t *rxdata, uint64_t *hyper_frame, int *frame, int *slot, int *antenna, int *section_id)
{
  du_packet_processor_context_t *ctx = (du_packet_processor_context_t *)context;
  if (ctx == NULL) return;
  prach_job_t *job = ctx->prach_held_job;
  ctx->prach_held_job = NULL;
  while (job == NULL) {
    if (rte_ring_dequeue(ctx->prach_ready_jobs, (void **)&job) != 0)
      job = NULL;
    rte_pause();
  }

  uint64_t hf;
  int f, s, sym;
  fh_split_absolute_symbol(ctx->numerology, job->start_absolute_symbol, &hf, &f, &s, &sym);
  if (hyper_frame) *hyper_frame = hf;
  if (frame) *frame = f;
  if (slot) *slot = s;
  read_prach_job(ctx, job, rxdata, antenna, section_id);
}

bool du_packet_processor_read_prach_iq_upto(void *context,
                                            int16_t *rxdata,
                                            uint64_t last_absolute_symbol,
                                            uint64_t *start_absolute_symbol,
                                            int *antenna,
                                            int *section_id)
{
  du_packet_processor_context_t *ctx = (du_packet_processor_context_t *)context;
  prach_job_t *job = ctx->prach_held_job;
  ctx->prach_held_job = NULL;
  if (job == NULL && rte_ring_dequeue(ctx->prach_ready_jobs, (void **)&job) != 0)
    return false;
  if (job->start_absolute_symbol > last_absolute_symbol) {
    ctx->prach_held_job = job;
    return false;
  }
  *start_absolute_symbol = job->start_absolute_symbol;
  read_prach_job(ctx, job, rxdata, antenna, section_id);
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

  LOG_I(HW, "  Total PRACH U-Plane Packets received: %lu\n", ctx->stats.total_prach_uplane_received);
  if (ctx->stats.prach_uplane_err_early > 0)
    LOG_I(HW, "  PRACH Timing Early Errors: %lu\n", ctx->stats.prach_uplane_err_early);
  if (ctx->stats.prach_uplane_err_late > 0)
    LOG_I(HW, "  PRACH Timing Late Errors: %lu\n", ctx->stats.prach_uplane_err_late);
  if (ctx->stats.prach_missing_expect_job > 0)
    LOG_I(HW, "  PRACH Missing Expect Job Errors: %lu\n", ctx->stats.prach_missing_expect_job);
  if (ctx->stats.prach_expect_out_of_window > 0)
    LOG_I(HW, "  PRACH Expectations Outside The Window: %lu\n", ctx->stats.prach_expect_out_of_window);
  if (ctx->stats.prach_expect_unread > 0)
    LOG_I(HW, "  PRACH Expectations Refused, Previous Occasion Unread: %lu\n", ctx->stats.prach_expect_unread);
  if (ctx->stats.prach_uplane_truncated > 0)
    LOG_I(HW, "  PRACH U-Plane Shorter Than Its PRBs: %lu\n", ctx->stats.prach_uplane_truncated);

  fh_histogram_print("UL U-Plane", &ctx->stats.ul_uplane_hist, ctx->Ta4_min_sym_diff, ctx->Ta4_max_sym_diff);
  fh_histogram_print("PRACH U-Plane", &ctx->stats.prach_uplane_hist, ctx->Ta4_min_sym_diff, ctx->Ta4_max_sym_diff);
}

void du_packet_processor_handle_sent_cplane(void *context, const struct rte_mbuf *cplane)
{
  du_packet_processor_context_t *ctx = (du_packet_processor_context_t *)context;
  const size_t min_len = sizeof(struct xran_ecpri_hdr) + sizeof(struct xran_cp_radioapp_section1_header) + sizeof(struct xran_cp_radioapp_section1);
  if (rte_pktmbuf_data_len(cplane) < min_len)
    return;
  const struct xran_ecpri_hdr *ecpri = rte_pktmbuf_mtod(cplane, const struct xran_ecpri_hdr *);
  uint8_t ru_port;
  xran_decompose_cid(ecpri->ecpri_xtc_id, &ctx->eaxcid_config, NULL, NULL, NULL, &ru_port);

  // The common header and the section header are big endian on the wire: read copies
  const struct xran_cp_radioapp_common_header *wire_cmn = (const struct xran_cp_radioapp_common_header *)(ecpri + 1);
  struct xran_cp_radioapp_common_header cmn = *wire_cmn;
  cmn.field.all_bits = rte_be_to_cpu_32(wire_cmn->field.all_bits);
  if (cmn.field.dataDirection != XRAN_DIR_UL)
    return;

  struct xran_radioapp_udComp_header udComp;
  const void *wire_section;
  if (cmn.sectionType == XRAN_CP_SECTIONTYPE_1) {
    const struct xran_cp_radioapp_section1_header *hdr = (const struct xran_cp_radioapp_section1_header *)wire_cmn;
    udComp = hdr->udComp;
    wire_section = hdr + 1;
  } else if (cmn.sectionType == XRAN_CP_SECTIONTYPE_3) {
    const struct xran_cp_radioapp_section3_header *hdr = (const struct xran_cp_radioapp_section3_header *)wire_cmn;
    if (rte_pktmbuf_data_len(cplane) < sizeof(*ecpri) + sizeof(*hdr) + sizeof(struct xran_cp_radioapp_section3))
      return;
    udComp = hdr->udComp;
    wire_section = hdr + 1;
  } else {
    return;
  }
  struct xran_cp_radioapp_section1 section; // the first 8 bytes are common to section types 1 and 3
  memcpy(&section, wire_section, 8);
  xran_swap_be64_inplace(&section);
  const fh_comp_method_t comp_method = (fh_comp_method_t)udComp.udCompMeth;
  const uint8_t iq_width = udComp.udIqWidth == 0 ? 16 : udComp.udIqWidth;
  const int num_prb = section.hdr.u1.common.numPrbc == 0 ? ctx->num_prb : section.hdr.u1.common.numPrbc;
  const int num_symbols = section.hdr.u.s1.numSymbol;

  int32_t diff = fh_header_symbol_diff(ctx->numerology,
                                       ctx->current_absolute_symbol,
                                       cmn.field.frameId,
                                       cmn.field.subframeId,
                                       cmn.field.slotId,
                                       cmn.field.startSymbolId);
  uint64_t start_symbol = ctx->current_absolute_symbol + diff;
  if (cmn.sectionType == XRAN_CP_SECTIONTYPE_1) {
    for (int sym = 0; sym < num_symbols; sym++)
      du_packet_processor_expect_ul_symbol(ctx, start_symbol + sym, ru_port, section.hdr.u1.common.sectionId,
                                           section.hdr.u1.common.startPrbc, num_prb, comp_method, iq_width);
  } else {
    int slot_in_frame = cmn.field.slotId + cmn.field.subframeId * (1 << ctx->numerology);
    du_packet_processor_expect_prach_occasion(ctx, start_symbol, num_symbols, slot_in_frame, ru_port - ctx->prach_eaxc_offset,
                                              section.hdr.u1.common.sectionId, section.hdr.u1.common.startPrbc, num_prb,
                                              comp_method, iq_width);
  }
}
