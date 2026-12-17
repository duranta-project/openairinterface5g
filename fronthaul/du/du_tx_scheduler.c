#include "du_tx_scheduler.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <rte_ring.h>
#include <rte_byteorder.h>
#include "log.h"
#include "assertions.h"
#include "fh_symbol.h"

// Producers hand packets to the transmitter through one intake ring of {send symbol, mbuf}; the
// symbol tick files them on its calendar wheel, one bucket per symbol used round robin, and sends
// each bucket on its symbol.
//
// The packets of one call form a batch, queued whole or not at all: the C-Plane messages first,
// then the U-Plane packets they announce. A U-Plane packet goes only after the C-Plane of its eAxC
// in the batch: its send symbol is never before the C-Plane's, in the same bucket it is filed after
// it, and the tick drops it if that C-Plane was dropped.
#define WINDOW_DEPTH DU_TX_WINDOW_SYMBOLS
// Packets one send symbol can hold: in slot timing, the C-Plane of a whole slot next to the U-Plane of a symbol
#define BUCKET_SIZE 128
// U-Plane packets of one symbol of an antenna
#define MAX_UPLANE_PER_ANTENNA 64
// Room for a full bucket on every symbol of 4 slots, far more than producers queue between ticks
#define INTAKE_RING_SIZE 8192
#define MAX_SECTIONS_PER_CALL 64
#define MAX_TX_BURST 64

#define TX_ENTRY_BATCH_START 1 // first packet of a call
#define TX_ENTRY_UPLANE 2 // a U-Plane packet; the batch's C-Plane of the same eAxC precedes it

typedef struct {
  uint64_t send_symbol;
  struct rte_mbuf *mbuf;
  uint8_t flags;
  uint8_t ru_port;
} tx_intake_entry_t;

typedef struct {
  struct rte_mbuf *pkts[BUCKET_SIZE];
  uint32_t count;
} tx_bucket_t;

typedef struct {
  // Any thread enqueues; only the symbol tick dequeues
  struct rte_ring *intake;
  // Owned by the symbol tick: bucket send symbol % WINDOW_DEPTH holds the packets of send symbol
  tx_bucket_t wheel[WINDOW_DEPTH];

  uint64_t current_absolute_symbol; // written by the tick, read by the callers
  uint64_t window_tail_symbol; // next symbol to send
  uint32_t batch_cplane_dropped; // owned by the tick: RU ports whose C-Plane in the batch it takes was dropped

  int numerology;
  int num_prb;
  // Symbols ahead of OTA at which packets are sent
  uint32_t up_advance;
  uint32_t cp_dl_advance;
  uint32_t cp_ul_advance;
  size_t mtu;
  fh_comp_method_t comp_method;
  uint8_t iq_width;
  bool static_comp; // no udCompHdr in the U-Plane
  bool cplane_slot_timing; // T1a of the C-Plane counts from the start of the slot, not from its first symbol
  struct xran_eaxcid_config eaxcid_config;

  du_tx_alloc_func_t alloc_func;
  du_tx_send_func_t send_func;
  void *io_controller;
  du_tx_cplane_sent_func_t cplane_sent_func;
  void *cplane_sent_user_data;

  // eCPRI sequence numbers per eAxC, assigned when a packet is sent so they follow wire order
  uint8_t uplane_seq_id[XRAN_NUM_RU_PORT_IDS];
  uint8_t cplane_seq_id[XRAN_NUM_RU_PORT_IDS];

  du_tx_scheduler_stats_t stats;
} du_tx_scheduler_context_t;

// The earliest symbol start within a T1a window, in symbols ahead of OTA. A tick comes at a symbol start.
static uint32_t send_advance(const char *name, int numerology, uint32_t T1a_min_uS, uint32_t T1a_max_uS)
{
  AssertFatal(T1a_min_uS <= T1a_max_uS, "%s window must have min <= max\n", name);
  // Whole symbols in T1a max, from the exact symbol duration of 1000 / symbols_per_ms uS
  const uint64_t symbols_per_ms = NR_SYMBOLS_PER_SLOT << numerology;
  const uint64_t advance = T1a_max_uS * symbols_per_ms / 1000;
  AssertFatal(advance >= 1 && advance * 1000 >= T1a_min_uS * symbols_per_ms,
              "%s (%u, %u) uS: no symbol starts within this window, the closest is %.1f uS ahead\n",
              name,
              T1a_min_uS,
              T1a_max_uS,
              advance * 1000.0 / symbols_per_ms);
  return advance;
}

void *init_du_tx_scheduler(int numerology,
                           int num_prb,
                           uint32_t T1a_up_min_uS,
                           uint32_t T1a_up_max_uS,
                           uint32_t T1a_cp_dl_min_uS,
                           uint32_t T1a_cp_dl_max_uS,
                           uint32_t T1a_cp_ul_min_uS,
                           uint32_t T1a_cp_ul_max_uS,
                           size_t mtu,
                           fh_comp_method_t comp_method,
                           uint8_t iq_width,
                           struct xran_eaxcid_config eaxcid_config,
                           du_tx_alloc_func_t alloc_func,
                           du_tx_send_func_t send_func,
                           void *io_controller,
                           du_tx_cplane_sent_func_t cplane_sent_func,
                           void *cplane_sent_user_data)
{
  du_tx_scheduler_context_t *ctx = calloc(1, sizeof(*ctx));
  ctx->numerology = numerology;
  ctx->num_prb = num_prb;
  ctx->mtu = mtu;
  ctx->comp_method = comp_method;
  ctx->iq_width = (iq_width == 0) ? 16 : iq_width;
  ctx->eaxcid_config = eaxcid_config;
  ctx->alloc_func = alloc_func;
  ctx->send_func = send_func;
  ctx->io_controller = io_controller;
  ctx->cplane_sent_func = cplane_sent_func;
  ctx->cplane_sent_user_data = cplane_sent_user_data;

  ctx->up_advance = send_advance("T1a_up", numerology, T1a_up_min_uS, T1a_up_max_uS);
  ctx->cp_dl_advance = send_advance("T1a_cp_dl", numerology, T1a_cp_dl_min_uS, T1a_cp_dl_max_uS);
  ctx->cp_ul_advance = send_advance("T1a_cp_ul", numerology, T1a_cp_ul_min_uS, T1a_cp_ul_max_uS);
  size_t uplane_overhead = sizeof(struct rte_ether_hdr) + sizeof(struct xran_ecpri_hdr) + sizeof(struct radio_app_common_hdr)
                           + sizeof(struct data_section_hdr) + sizeof(struct data_section_compression_hdr);
  size_t max_prb_bytes = comp_method != FH_COMP_NONE ? FH_COMP_PRB_BYTES(ctx->iq_width) : NR_NB_SC_PER_RB * sizeof(int32_t);
  AssertFatal(mtu >= uplane_overhead + max_prb_bytes, "MTU %zu does not fit one PRB of U-Plane\n", mtu);

  ctx->intake = rte_ring_create_elem("du_tx_intake", sizeof(tx_intake_entry_t), INTAKE_RING_SIZE, rte_socket_id(), RING_F_SC_DEQ);
  AssertFatal(ctx->intake != NULL, "Failed to create ring du_tx_intake\n");
  return ctx;
}

void du_tx_scheduler_set_static_compression(void *context)
{
  ((du_tx_scheduler_context_t *)context)->static_comp = true;
}

void du_tx_scheduler_set_cplane_slot_timing(void *context)
{
  ((du_tx_scheduler_context_t *)context)->cplane_slot_timing = true;
}

void cleanup_du_tx_scheduler(void *context)
{
  du_tx_scheduler_context_t *ctx = (du_tx_scheduler_context_t *)context;
  if (!ctx)
    return;
  tx_intake_entry_t entry;
  while (rte_ring_dequeue_elem(ctx->intake, &entry, sizeof(entry)) == 0)
    rte_pktmbuf_free(entry.mbuf);
  rte_ring_free(ctx->intake);
  for (int i = 0; i < WINDOW_DEPTH; i++)
    for (uint32_t j = 0; j < ctx->wheel[i].count; j++)
      rte_pktmbuf_free(ctx->wheel[i].pkts[j]);
  free(ctx);
}

// The send symbol of a C-Plane message for symbols from ota_symbol on
static uint64_t cplane_send_symbol(const du_tx_scheduler_context_t *ctx, uint64_t ota_symbol, uint32_t advance)
{
  uint64_t reference = ctx->cplane_slot_timing ? ota_symbol - ota_symbol % NR_SYMBOLS_PER_SLOT : ota_symbol;
  return reference - advance;
}

// True if packets for send_at_symbol can be queued. Counts work queued too far ahead; the caller
// counts work that is already late. The symbol tick checks lateness again when it takes them.
static bool can_queue(du_tx_scheduler_context_t *ctx, uint64_t send_at_symbol, bool *late)
{
  uint64_t now = __atomic_load_n(&ctx->current_absolute_symbol, __ATOMIC_ACQUIRE);
  *late = now == 0 || send_at_symbol <= now;
  if (*late)
    return false;
  if (send_at_symbol - now >= WINDOW_DEPTH) {
    ctx->stats.too_far_ahead++;
    return false;
  }
  return true;
}

// Queues the packets of one call whole, or frees them all
static bool queue_batch(du_tx_scheduler_context_t *ctx, tx_intake_entry_t *entries, uint32_t num_entries)
{
  if (num_entries == 0)
    return false;
  entries[0].flags |= TX_ENTRY_BATCH_START;
  if (rte_ring_enqueue_bulk_elem(ctx->intake, entries, sizeof(entries[0]), num_entries, NULL) == num_entries)
    return true;
  for (uint32_t i = 0; i < num_entries; i++)
    rte_pktmbuf_free(entries[i].mbuf);
  ctx->stats.intake_full += num_entries;
  return false;
}

static void add_entries(tx_intake_entry_t *entries, uint32_t *num_entries, uint64_t send_symbol, struct rte_mbuf **mbufs, uint32_t num_mbufs, uint8_t flags, uint8_t ru_port)
{
  for (uint32_t i = 0; i < num_mbufs; i++)
    entries[(*num_entries)++] = (tx_intake_entry_t){.send_symbol = send_symbol, .mbuf = mbufs[i], .flags = flags, .ru_port = ru_port};
}

static void free_entries(tx_intake_entry_t *entries, uint32_t num_entries)
{
  for (uint32_t i = 0; i < num_entries; i++)
    rte_pktmbuf_free(entries[i].mbuf);
}

static void free_packets(struct rte_mbuf **mbufs, uint32_t num_mbufs)
{
  for (uint32_t i = 0; i < num_mbufs; i++)
    rte_pktmbuf_free(mbufs[i]);
}

// PRBs within the carrier; more than 255 only as the whole carrier, which numPrbc 0 stands for
static bool sections_valid(const du_tx_scheduler_context_t *ctx, const du_tx_dl_section_t *sections, int num_sections)
{
  for (int s = 0; s < num_sections; s++) {
    const du_tx_dl_section_t *sec = &sections[s];
    if (sec->num_prb == 0 || sec->start_prb + sec->num_prb > ctx->num_prb)
      return false;
    if (sec->num_prb > 255 && !(sec->start_prb == 0 && sec->num_prb == ctx->num_prb))
      return false;
  }
  return true;
}

// At least one symbol, and none beyond the slot of the first: a C-Plane message describes one slot
static bool symbols_valid(uint64_t ota_symbol, int num_symbols)
{
  return num_symbols > 0 && ota_symbol % NR_SYMBOLS_PER_SLOT + num_symbols <= NR_SYMBOLS_PER_SLOT;
}

// Builds one section type 1 C-Plane message per section, for num_symbols symbols from ota_symbol on;
// the sequence number is set when sent.
static uint32_t build_cplane_section1(du_tx_scheduler_context_t *ctx,
                                      struct rte_mbuf **mbufs,
                                      uint8_t direction,
                                      uint64_t ota_symbol,
                                      int num_symbols,
                                      int ru_port,
                                      const du_tx_dl_section_t *sections,
                                      int num_sections)
{
  uint64_t hyper_frame;
  int frame, slot, start_symbol;
  fh_split_absolute_symbol(ctx->numerology, ota_symbol, &hyper_frame, &frame, &slot, &start_symbol);
  // The O-RU compresses UL U-Plane as the C-Plane's udCompHdr says
  struct xran_radioapp_udComp_header udComp = {.udCompMeth = ctx->comp_method, .udIqWidth = XRAN_CONVERT_IQWIDTH(ctx->iq_width)};
  int slots_per_subframe = 1 << ctx->numerology;
  uint32_t num_mbufs = 0;
  for (int s = 0; s < num_sections; s++) {
    struct rte_mbuf *pkt = ctx->alloc_func(ctx->io_controller);
    if (pkt == NULL) {
      ctx->stats.out_of_mbufs++;
      free_packets(mbufs, num_mbufs);
      return 0;
    }
    fill_cplane_section1(pkt, &ctx->eaxcid_config,
                         direction, frame, slot / slots_per_subframe, slot % slots_per_subframe, start_symbol,
                         0, udComp,
                         0, ru_port, 0,
                         sections[s].section_id, sections[s].beam_id, num_symbols,
                         sections[s].start_prb, sections[s].num_prb, 0xFFF, 0, 0);
    mbufs[num_mbufs++] = pkt;
  }
  return num_mbufs;
}

// Builds the DL U-Plane packets of one symbol and antenna, split to fit the MTU; the sequence
// numbers are set when sent.
static uint32_t build_dl_uplane(du_tx_scheduler_context_t *ctx,
                                struct rte_mbuf **mbufs,
                                uint32_t max_mbufs,
                                const uint32_t *txdataF,
                                uint64_t ota_symbol,
                                int aatx,
                                const du_tx_dl_section_t *sections,
                                int num_sections)
{
  uint64_t hyper_frame;
  int frame, slot, symbol;
  fh_split_absolute_symbol(ctx->numerology, ota_symbol, &hyper_frame, &frame, &slot, &symbol);
  bool use_comp = (ctx->comp_method != FH_COMP_NONE);
  bool has_comp_hdr = use_comp && !ctx->static_comp;
  size_t header_length = sizeof(struct xran_ecpri_hdr) + sizeof(struct radio_app_common_hdr) + sizeof(struct data_section_hdr);
  if (has_comp_hdr)
    header_length += sizeof(struct data_section_compression_hdr);
  const size_t prb_bytes = use_comp ? (size_t)FH_COMP_PRB_BYTES(ctx->iq_width) : (size_t)(NR_NB_SC_PER_RB * sizeof(int32_t));
  int max_prb_per_packet = (int)((ctx->mtu - sizeof(struct rte_ether_hdr) - header_length) / prb_bytes);

  uint32_t num_mbufs = 0;
  for (int s = 0; s < num_sections; s++) {
    for (int rbs_sent = 0; rbs_sent < sections[s].num_prb;) {
      int num_rbs = sections[s].num_prb - rbs_sent;
      if (num_rbs > max_prb_per_packet)
        num_rbs = max_prb_per_packet;
      int start_prb = sections[s].start_prb + rbs_sent;
      // numPrbu 0 stands for the whole carrier: a part of it larger than 255 PRBs goes in two packets
      if (num_rbs > 255 && !(start_prb == 0 && num_rbs == ctx->num_prb))
        num_rbs = 255;

      if (num_mbufs == max_mbufs) {
        ctx->stats.send_queue_full++;
        free_packets(mbufs, num_mbufs);
        return 0;
      }
      struct rte_mbuf *pkt = ctx->alloc_func(ctx->io_controller);
      size_t data_len = use_comp ? prb_bytes * num_rbs : (size_t)num_rbs * NR_NB_SC_PER_RB * sizeof(int32_t);
      char *buf = pkt ? rte_pktmbuf_append(pkt, (uint16_t)(header_length + data_len)) : NULL;
      if (buf == NULL) {
        if (pkt)
          rte_pktmbuf_free(pkt);
        ctx->stats.out_of_mbufs++;
        free_packets(mbufs, num_mbufs);
        return 0;
      }
      mbufs[num_mbufs++] = pkt;

      struct xran_ecpri_hdr *ecpri_header = (struct xran_ecpri_hdr *)buf;
      fill_ecpri_header(ecpri_header, ECPRI_IQ_DATA, (uint16_t)(header_length - 4 + data_len), rte_be_to_cpu_16(xran_compose_cid(&ctx->eaxcid_config, 0, 0, 0, aatx)), 0);
      struct radio_app_common_hdr *radio_app_header = (struct radio_app_common_hdr *)(ecpri_header + 1);
      fill_radio_app_header(radio_app_header, 0, XRAN_DIR_DL, frame, slot, symbol, ctx->numerology);
      struct data_section_hdr *data_section_header = (struct data_section_hdr *)(radio_app_header + 1);
      fill_data_section_header(data_section_header, num_rbs, start_prb, sections[s].section_id);

      uint8_t *iq_data_start;
      if (has_comp_hdr) {
        struct data_section_compression_hdr *compression_header = (struct data_section_compression_hdr *)(data_section_header + 1);
        compression_header->ud_comp_hdr.ud_comp_meth = ctx->comp_method;
        compression_header->ud_comp_hdr.ud_iq_width = XRAN_CONVERT_IQWIDTH(ctx->iq_width);
        compression_header->rsrvd = 0;
        iq_data_start = (uint8_t *)(compression_header + 1);
      } else {
        iq_data_start = (uint8_t *)(data_section_header + 1);
      }

      // txdataF holds one packed I/Q pair per uint32_t
      const int16_t *src = (const int16_t *)&txdataF[start_prb * NR_NB_SC_PER_RB];
      if (use_comp) {
        fh_compress_prbs(ctx->comp_method, ctx->iq_width, num_rbs, src, (int8_t *)iq_data_start);
      } else {
        const uint16_t *raw = (const uint16_t *)src;
        uint16_t *dst = (uint16_t *)iq_data_start;
        for (int i = 0; i < num_rbs * NR_NB_SC_PER_RB * 2; i++)
          dst[i] = rte_cpu_to_be_16(raw[i]);
      }
      rbs_sent += num_rbs;
    }
  }
  return num_mbufs;
}

bool du_tx_schedule_dl(void *context,
                       uint32_t **txdataF,
                       int nb_tx,
                       uint64_t ota_symbol,
                       int num_symbols,
                       const du_tx_dl_section_t *sections,
                       int num_sections)
{
  du_tx_scheduler_context_t *ctx = (du_tx_scheduler_context_t *)context;
  if (!ctx || num_sections <= 0 || num_sections > MAX_SECTIONS_PER_CALL || nb_tx <= 0 || nb_tx > XRAN_NUM_RU_PORT_IDS)
    return false;
  if (!symbols_valid(ota_symbol, num_symbols) || !sections_valid(ctx, sections, num_sections)) {
    ctx->stats.invalid_request++;
    return false;
  }
  uint64_t cp_send_at = cplane_send_symbol(ctx, ota_symbol, ctx->cp_dl_advance);
  uint64_t up_send_at = ota_symbol - ctx->up_advance;
  if (up_send_at < cp_send_at)
    up_send_at = cp_send_at; // never before the C-Plane
  bool late;
  if (!can_queue(ctx, cp_send_at, &late) || !can_queue(ctx, up_send_at + num_symbols - 1, &late)) {
    if (late)
      ctx->stats.dl_cplane_too_late += num_symbols;
    return false;
  }

  tx_intake_entry_t entries[nb_tx * (num_sections + num_symbols * MAX_UPLANE_PER_ANTENNA)];
  uint32_t num_entries = 0;
  struct rte_mbuf *mbufs[MAX_UPLANE_PER_ANTENNA > MAX_SECTIONS_PER_CALL ? MAX_UPLANE_PER_ANTENNA : MAX_SECTIONS_PER_CALL];
  for (int ant = 0; ant < nb_tx; ant++) {
    uint32_t n = build_cplane_section1(ctx, mbufs, XRAN_DIR_DL, ota_symbol, num_symbols, ant, sections, num_sections);
    if (n == 0) {
      free_entries(entries, num_entries);
      return false;
    }
    add_entries(entries, &num_entries, cp_send_at, mbufs, n, 0, ant);
  }
  for (int sym = 0; sym < num_symbols; sym++) {
    for (int ant = 0; ant < nb_tx; ant++) {
      uint32_t n = build_dl_uplane(ctx, mbufs, MAX_UPLANE_PER_ANTENNA, txdataF[sym * nb_tx + ant], ota_symbol + sym, ant, sections, num_sections);
      if (n == 0) {
        free_entries(entries, num_entries);
        return false;
      }
      add_entries(entries, &num_entries, up_send_at + sym, mbufs, n, TX_ENTRY_UPLANE, ant);
    }
  }
  if (!queue_batch(ctx, entries, num_entries))
    return false;
  ctx->stats.total_dl_scheduled += num_symbols;
  return true;
}

bool du_tx_schedule_ul(void *context, uint64_t ota_symbol, int num_symbols, int ru_port, const du_tx_dl_section_t *sections, int num_sections)
{
  du_tx_scheduler_context_t *ctx = (du_tx_scheduler_context_t *)context;
  if (!ctx || num_sections <= 0 || num_sections > MAX_SECTIONS_PER_CALL)
    return false;
  if (ru_port < 0 || ru_port >= XRAN_NUM_RU_PORT_IDS || !symbols_valid(ota_symbol, num_symbols)
      || !sections_valid(ctx, sections, num_sections)) {
    ctx->stats.invalid_request++;
    return false;
  }
  uint64_t cp_send_at = cplane_send_symbol(ctx, ota_symbol, ctx->cp_ul_advance);
  bool late;
  if (!can_queue(ctx, cp_send_at, &late)) {
    if (late)
      ctx->stats.ul_grant_too_late++;
    return false;
  }
  struct rte_mbuf *mbufs[MAX_SECTIONS_PER_CALL];
  uint32_t n = build_cplane_section1(ctx, mbufs, XRAN_DIR_UL, ota_symbol, num_symbols, ru_port, sections, num_sections);
  tx_intake_entry_t entries[MAX_SECTIONS_PER_CALL];
  uint32_t num_entries = 0;
  add_entries(entries, &num_entries, cp_send_at, mbufs, n, 0, ru_port);
  return queue_batch(ctx, entries, num_entries);
}

bool du_tx_schedule_prach(void *context, uint64_t ota_symbol, int ru_port, const du_tx_prach_section_t *prach)
{
  du_tx_scheduler_context_t *ctx = (du_tx_scheduler_context_t *)context;
  if (!ctx)
    return false;
  if (ru_port < 0 || ru_port >= XRAN_NUM_RU_PORT_IDS) {
    ctx->stats.invalid_request++;
    return false;
  }
  uint64_t cp_send_at = cplane_send_symbol(ctx, ota_symbol, ctx->cp_ul_advance);
  bool late;
  if (!can_queue(ctx, cp_send_at, &late)) {
    if (late)
      ctx->stats.ul_grant_too_late++;
    return false;
  }
  struct rte_mbuf *pkt = ctx->alloc_func(ctx->io_controller);
  if (pkt == NULL) {
    ctx->stats.out_of_mbufs++;
    return false;
  }
  uint64_t hyper_frame;
  int frame, slot, start_symbol;
  fh_split_absolute_symbol(ctx->numerology, ota_symbol, &hyper_frame, &frame, &slot, &start_symbol);
  struct xran_radioapp_udComp_header udComp = {.udCompMeth = ctx->comp_method, .udIqWidth = XRAN_CONVERT_IQWIDTH(ctx->iq_width)};
  int slots_per_subframe = 1 << ctx->numerology;
  fill_cplane_section3(pkt, &ctx->eaxcid_config,
                       frame, slot / slots_per_subframe, slot % slots_per_subframe, start_symbol,
                       prach->filter_index, prach->time_offset, prach->scs, prach->fft_size,
                       0, udComp,
                       0, ru_port, 0,
                       prach->section_id, prach->beam_id, prach->num_symbol,
                       prach->start_prb, prach->num_prb, (uint32_t)prach->freq_offset);
  tx_intake_entry_t entry = {.send_symbol = cp_send_at, .mbuf = pkt, .ru_port = ru_port};
  return queue_batch(ctx, &entry, 1);
}

// Sets the eCPRI sequence number of a packet about to be sent and counts it
static void stamp_packet(du_tx_scheduler_context_t *ctx, struct rte_mbuf *m)
{
  struct xran_ecpri_hdr *ecpri = rte_pktmbuf_mtod(m, struct xran_ecpri_hdr *);
  uint8_t cu_port_id, band_sector_id, cc_id, ru_port_id;
  xran_decompose_cid(ecpri->ecpri_xtc_id, &ctx->eaxcid_config, &cu_port_id, &band_sector_id, &cc_id, &ru_port_id);
  ru_port_id &= XRAN_NUM_RU_PORT_IDS - 1;
  if (ecpri->cmnhdr.bits.ecpri_mesg_type == ECPRI_IQ_DATA) {
    ecpri->ecpri_seq_id.bits.seq_id = ctx->uplane_seq_id[ru_port_id]++;
    ctx->stats.total_dl_sent++;
  } else {
    ecpri->ecpri_seq_id.bits.seq_id = ctx->cplane_seq_id[ru_port_id]++;
    struct radio_app_common_hdr *app = (struct radio_app_common_hdr *)(ecpri + 1);
    if (app->data_feature.data_direction == XRAN_DIR_DL) {
      ctx->stats.total_cplane_dl_sent++;
    } else {
      ctx->stats.total_cplane_ul_sent++;
      // The receive side expects what is sent: let it read the message before it leaves
      if (ctx->cplane_sent_func)
        ctx->cplane_sent_func(ctx->cplane_sent_user_data, m);
    }
  }
}

static void send_packets(du_tx_scheduler_context_t *ctx, struct rte_mbuf **pkts, uint32_t num_pkts)
{
  for (uint32_t i = 0; i < num_pkts; i++)
    stamp_packet(ctx, pkts[i]);
  for (uint32_t sent = 0; sent < num_pkts; sent += MAX_TX_BURST) {
    uint32_t n = num_pkts - sent < MAX_TX_BURST ? num_pkts - sent : MAX_TX_BURST;
    ctx->send_func(ctx->io_controller, &pkts[sent], n);
  }
}

// Files one intake entry: a packet whose bucket was sent on an earlier tick is late, one due by
// now goes to due[], a later one on the wheel. A U-Plane packet whose C-Plane was dropped is dropped.
static void take_entry(du_tx_scheduler_context_t *ctx, tx_intake_entry_t *e, uint64_t first_due, uint64_t now, struct rte_mbuf **due, uint32_t *num_due)
{
  if (e->flags & TX_ENTRY_BATCH_START)
    ctx->batch_cplane_dropped = 0;
  uint32_t port_bit = 1u << (e->ru_port % XRAN_NUM_RU_PORT_IDS);
  bool uplane = e->flags & TX_ENTRY_UPLANE;
  if (uplane && (ctx->batch_cplane_dropped & port_bit)) {
    rte_pktmbuf_free(e->mbuf);
    ctx->stats.uplane_without_cplane++;
    return;
  }
  bool taken = true;
  if (e->send_symbol < first_due) {
    rte_pktmbuf_free(e->mbuf);
    ctx->stats.tx_late++;
    taken = false;
  } else if (e->send_symbol <= now) {
    due[(*num_due)++] = e->mbuf;
  } else {
    // can_queue() keeps send symbols less than WINDOW_DEPTH after the current one
    AssertFatal(e->send_symbol < now + WINDOW_DEPTH, "send symbol %lu beyond the wheel at %lu\n", e->send_symbol, now);
    tx_bucket_t *bucket = &ctx->wheel[e->send_symbol % WINDOW_DEPTH];
    if (bucket->count == BUCKET_SIZE) {
      rte_pktmbuf_free(e->mbuf);
      ctx->stats.send_queue_full++;
      taken = false;
    } else {
      bucket->pkts[bucket->count++] = e->mbuf;
    }
  }
  if (!taken && !uplane)
    ctx->batch_cplane_dropped |= port_bit;
}

// Sends the buckets due by absolute_symbol, then takes the intake: a packet whose bucket was sent
// on an earlier tick is late, one due by now is sent at once, a later one is filed on the wheel.
void du_tx_handle_absolute_symbol_tick(void *context, uint64_t absolute_symbol)
{
  du_tx_scheduler_context_t *ctx = (du_tx_scheduler_context_t *)context;
  if (ctx->current_absolute_symbol == 0)
    ctx->window_tail_symbol = absolute_symbol;
  __atomic_store_n(&ctx->current_absolute_symbol, absolute_symbol, __ATOMIC_RELEASE);

  uint64_t first_due = ctx->window_tail_symbol;
  for (; ctx->window_tail_symbol <= absolute_symbol; ctx->window_tail_symbol++) {
    tx_bucket_t *bucket = &ctx->wheel[ctx->window_tail_symbol % WINDOW_DEPTH];
    send_packets(ctx, bucket->pkts, bucket->count);
    bucket->count = 0;
  }

  tx_intake_entry_t entries[MAX_TX_BURST];
  struct rte_mbuf *due[MAX_TX_BURST];
  unsigned n;
  while ((n = rte_ring_dequeue_burst_elem(ctx->intake, entries, sizeof(entries[0]), MAX_TX_BURST, NULL)) > 0) {
    uint32_t num_due = 0;
    for (unsigned i = 0; i < n; i++)
      take_entry(ctx, &entries[i], first_due, absolute_symbol, due, &num_due);
    send_packets(ctx, due, num_due);
  }
}

void du_tx_get_stats(void *context, du_tx_scheduler_stats_t *out)
{
  du_tx_scheduler_context_t *ctx = (du_tx_scheduler_context_t *)context;
  if (ctx && out) {
    *out = ctx->stats;
  }
}

void du_tx_print_stats(void *context)
{
  du_tx_scheduler_context_t *ctx = (du_tx_scheduler_context_t *)context;
  if (ctx == NULL) return;
  LOG_I(HW, "ODU TX Scheduler Stats:\n");
  LOG_I(HW, "  Total DL U-Plane Symbols Scheduled: %lu\n", ctx->stats.total_dl_scheduled);
  LOG_I(HW, "  Total DL U-Plane Packets Sent: %lu\n", ctx->stats.total_dl_sent);
  LOG_I(HW, "  Total C-Plane DL Packets Sent: %lu\n", ctx->stats.total_cplane_dl_sent);
  LOG_I(HW, "  Total C-Plane UL Packets Sent: %lu\n", ctx->stats.total_cplane_ul_sent);
  if (ctx->stats.dl_cplane_too_late > 0)
    LOG_I(HW, "  DL Symbol Too Late Drops: %lu\n", ctx->stats.dl_cplane_too_late);
  if (ctx->stats.ul_grant_too_late > 0)
    LOG_I(HW, "  UL Grant Too Late Drops: %lu\n", ctx->stats.ul_grant_too_late);
  if (ctx->stats.too_far_ahead > 0)
    LOG_I(HW, "  Queued Too Far Ahead Drops: %lu\n", ctx->stats.too_far_ahead);
  if (ctx->stats.tx_late > 0)
    LOG_I(HW, "  Missed Send Symbol Drops: %lu\n", ctx->stats.tx_late);
  if (ctx->stats.send_queue_full > 0)
    LOG_I(HW, "  Send Bucket Full Drops: %lu\n", ctx->stats.send_queue_full);
  if (ctx->stats.intake_full > 0)
    LOG_I(HW, "  Intake Full Drops: %lu\n", ctx->stats.intake_full);
  if (ctx->stats.uplane_without_cplane > 0)
    LOG_I(HW, "  U-Plane Dropped With Its C-Plane: %lu\n", ctx->stats.uplane_without_cplane);
  if (ctx->stats.invalid_request > 0)
    LOG_I(HW, "  Invalid Requests (RU Port, PRBs Or Symbols): %lu\n", ctx->stats.invalid_request);
  if (ctx->stats.out_of_mbufs > 0)
    LOG_I(HW, "  Out Of Mbufs Errors: %lu\n", ctx->stats.out_of_mbufs);
}
