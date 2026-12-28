/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "du_fh.h"
#include "assertions.h"
#include "common/utils/utils.h"
#include "fh_eal.h"
#include "fh_io.h"
#include "fh_timer.h"
#include "nr/nr_common.h"
#include <rte_eal.h>
#include <rte_ethdev.h>
#include "log.h"
#include <semaphore.h>
#include <errno.h>
#include <string.h>
#include <rte_ring.h>

#define SLOT_EVENT_RING_SIZE 64

typedef struct {
  fh_io_t io;
  fh_io_config_t io_config;
  du_fh_config_t cfg;
  void *packet_processor;
  void *tx_scheduler;
  struct xran_eaxcid_config eaxcid_config;
  // One event per OTA slot once its UL receive window has closed; paces the L1 RX loop
  struct rte_ring *slot_events;
  sem_t slot_sem;
  bool stopped; // set by du_fh_stop(); du_fh_wait_slot() then returns -1
  uint32_t ul_window_symbols;
  uint64_t next_slot_event; // absolute slot of the next event; 0 until the first tick
} du_fh_t;

static void slot_sem_post(sem_t *sem)
{
  int ret = sem_post(sem);
  AssertFatal(ret == 0, "sem_post(): ret=%d, errno=%d (%s)\n", ret, errno, strerror(errno));
}

/* POSIX sem_wait(), ERRORS: retry EINTR */
static void slot_sem_wait(sem_t *sem)
{
  int ret;
  do {
    ret = sem_wait(sem);
  } while (ret == -1 && errno == EINTR);
  AssertFatal(ret == 0, "sem_wait(): ret=%d, errno=%d (%s)\n", ret, errno, strerror(errno));
}

static void rx_cb(struct rte_mbuf **pkts, uint16_t n, void *user_data)
{
  du_fh_t *fh = (du_fh_t *)user_data;
  for (int i = 0; i < n; i++) {
    struct rte_mbuf *pkt = pkts[i];
    if (fh_io_ecpri_message_type(pkt) != ECPRI_IQ_DATA) {
      rte_pktmbuf_free(pkt);
      continue;
    }
    struct xran_ecpri_hdr *ecpri_hdr = rte_pktmbuf_mtod(pkt, struct xran_ecpri_hdr *);
    uint8_t ant_id; // ruPortId
    xran_decompose_cid(ecpri_hdr->ecpri_xtc_id, &fh->eaxcid_config, NULL, NULL, NULL, &ant_id);
    if (ant_id >= fh->cfg.prach_eaxc_offset) {
      du_packet_processor_handle_prach_uplane_packet(fh->packet_processor, pkt);
    } else {
      du_packet_processor_handle_uplane_packet(fh->packet_processor, pkt);
    }
  }
}

static void timer_cb(uint64_t s_abs, void *user_data)
{
  du_fh_t *fh = (du_fh_t *)user_data;
  du_packet_processor_handle_absolute_symbol_tick(fh->packet_processor, s_abs);
  du_tx_handle_absolute_symbol_tick(fh->tx_scheduler, s_abs);

  if (s_abs < fh->ul_window_symbols)
    return;
  uint64_t closed_symbol = s_abs - fh->ul_window_symbols; // last symbol whose UL window has closed
  if (fh->next_slot_event == 0)
    fh->next_slot_event = closed_symbol / NR_SYMBOLS_PER_SLOT + 1;
  while ((fh->next_slot_event + 1) * NR_SYMBOLS_PER_SLOT - 1 <= closed_symbol) {
    if (rte_ring_enqueue(fh->slot_events, (void *)(uintptr_t)fh->next_slot_event) == 0)
      slot_sem_post(&fh->slot_sem);
    fh->next_slot_event++;
  }
}

void *du_fh_init(du_fh_config_t *cfg)
{
  AssertFatal(cfg->comp_type < FH_COMP_NUM_METHODS,
              "comp_type %d out of range [0..%d]\n", cfg->comp_type, FH_COMP_NUM_METHODS - 1);
  // PRACH antennas take the RU ports from prach_eaxc_offset on, after the UL ones
  AssertFatal(cfg->prach_eaxc_offset > 0 && cfg->prach_eaxc_offset < XRAN_NUM_RU_PORT_IDS,
              "prach_eaxc_offset %d out of range [1..%d]\n", cfg->prach_eaxc_offset, XRAN_NUM_RU_PORT_IDS - 1);

  uint16_t port_ids[FH_IO_MAX_PORTS];
  if (fh_eal_init("du_fh", &cfg->dpdk_conf, cfg->worker_core, port_ids) < 0)
    return NULL;

  du_fh_t *fh = (du_fh_t *)malloc_or_fail(sizeof(du_fh_t));
  memset(fh, 0, sizeof(du_fh_t));
  fh->cfg = *cfg;
  fh->eaxcid_config = (struct xran_eaxcid_config)XRAN_EAXCID_CONFIG_OAI;
  fh->io_config.name = "du";
  fh->io_config.numerology = cfg->numerology;
  fh->io_config.num_ports = cfg->dpdk_conf.num_dpdk_devices;
  memcpy(fh->io_config.port_ids, port_ids, sizeof(port_ids));

  fh->io_config.num_macs = cfg->num_ru_mac_addrs;
  for (int i = 0; i < cfg->num_ru_mac_addrs; i++) {
    if (rte_ether_unformat_addr(cfg->ru_mac_addrs[i], &fh->io_config.peer_macs[i]) < 0) {
      fprintf(stderr, "Invalid MAC address: %s\n", cfg->ru_mac_addrs[i]);
      free(fh);
      return NULL;
    }
  }

  fh->io_config.rx_cb = rx_cb;
  fh->io_config.rx_user_data = fh;
  fh->io_config.timer_cb = timer_cb;
  fh->io_config.timer_user_data = fh;

  uint16_t header_size = sizeof(struct xran_up_pkt_hdr);
  uint16_t payload_size = cfg->num_prbs * 12 * 4;
  uint16_t required_mtu = header_size + payload_size;

  fh->io_config.mbuf_data_room = required_mtu + RTE_ETHER_HDR_LEN + RTE_ETHER_CRC_LEN + RTE_PKTMBUF_HEADROOM;
  fh->io_config.mbuf_count = 8192;
  fh->io_config.mtu = cfg->mtu;
  fh->io_config.retry_refused = true;
  fh->io_config.worker_rt_priority = cfg->worker_rt_priority;

  if (fh_io_init(&fh->io, &fh->io_config) < 0) {
    fh_io_cleanup(&fh->io); // frees the pools of a partial setup, so that a retry can create them
    free(fh);
    return NULL;
  }

  fh->packet_processor = init_du_packet_processor(cfg->numerology,
                                                  cfg->num_prbs,
                                                  cfg->Ta4_min_uS,
                                                  cfg->Ta4_max_uS,
                                                  cfg->tdd_pattern.num_ul_slots,
                                                  cfg->tdd_pattern.num_ul_symbols,
                                                  cfg->tdd_pattern.tdd_pattern_length_slots,
                                                  cfg->fdd_mode,
                                                  cfg->mtu,
                                                  cfg->prach_eaxc_offset,
                                                  cfg->prach_kbar,
                                                  fh->eaxcid_config);

  fh->tx_scheduler = init_du_tx_scheduler(cfg->numerology,
                                          cfg->num_prbs,
                                          cfg->T1a_up_min_uS,
                                          cfg->T1a_up_max_uS,
                                          cfg->T1a_cp_dl_min_uS,
                                          cfg->T1a_cp_dl_max_uS,
                                          cfg->T1a_cp_ul_min_uS,
                                          cfg->T1a_cp_ul_max_uS,
                                          cfg->mtu,
                                          cfg->comp_type,
                                          cfg->iq_width,
                                          fh->eaxcid_config,
                                          (du_tx_alloc_func_t)fh_io_get_sendbuf,
                                          (du_tx_send_func_t)fh_io_send,
                                          &fh->io,
                                          du_packet_processor_handle_sent_cplane,
                                          fh->packet_processor);
  if (cfg->comp_hdr_type == FH_COMP_HDR_STATIC) {
    du_packet_processor_set_static_compression(fh->packet_processor);
    du_tx_scheduler_set_static_compression(fh->tx_scheduler);
  }
  if (!cfg->cplane_per_symbol)
    du_tx_scheduler_set_cplane_slot_timing(fh->tx_scheduler);
  fh->ul_window_symbols = du_packet_processor_get_ul_window_symbols(fh->packet_processor);
  fh->slot_events = rte_ring_create("du_slot_events", SLOT_EVENT_RING_SIZE, rte_socket_id(), RING_F_SP_ENQ | RING_F_SC_DEQ);
  AssertFatal(fh->slot_events != NULL, "could not create du_slot_events ring\n");
  int ret = sem_init(&fh->slot_sem, 0, 0);
  AssertFatal(ret == 0, "sem_init(): ret=%d, errno=%d (%s)\n", ret, errno, strerror(errno));

  return fh;
}

void du_fh_cleanup(void *handle)
{
  if (!handle) return;
  du_fh_t *fh = (du_fh_t *)handle;
  if (fh->packet_processor) cleanup_du_packet_processor(fh->packet_processor);
  if (fh->tx_scheduler) cleanup_du_tx_scheduler(fh->tx_scheduler);
  if (fh->slot_events) {
    rte_ring_free(fh->slot_events);
    int ret = sem_destroy(&fh->slot_sem);
    AssertFatal(ret == 0, "sem_destroy(): ret=%d, errno=%d (%s)\n", ret, errno, strerror(errno));
  }
  fh_io_cleanup(&fh->io);
  free(fh);
}

int du_fh_start(void *handle)
{
  if (!handle) return -1;
  du_fh_t *fh = (du_fh_t *)handle;
  // Start the TX scheduler's clock now, so work can be queued before the worker's first tick;
  // fh_io_run() restarts the timer from the clock, so that tick is later still
  du_tx_handle_absolute_symbol_tick(fh->tx_scheduler, fh_timer_get_current_symbol(&fh->io.timer));
  return fh_io_run(&fh->io, fh->cfg.worker_core);
}

void du_fh_stop(void *handle)
{
  if (!handle) return;
  du_fh_t *fh = (du_fh_t *)handle;
  fh_io_stop(&fh->io);

  if (fh->cfg.worker_core != -1 && fh->cfg.worker_core != RTE_MAX_LCORE)
    rte_eal_wait_lcore(fh->cfg.worker_core);
  du_fh_print_stats(handle); // the worker has stopped counting

  // No more slot events will come; wake a thread blocked in du_fh_wait_slot()
  __atomic_store_n(&fh->stopped, true, __ATOMIC_RELEASE);
  slot_sem_post(&fh->slot_sem);
}

bool du_fh_schedule_dl(void *handle, uint32_t **txdataF, int nb_tx, uint64_t absolute_symbol, int num_symbols, const du_tx_dl_section_t *sections, int num_sections)
{
  du_fh_t *fh = (du_fh_t *)handle;
  return du_tx_schedule_dl(fh->tx_scheduler, txdataF, nb_tx, absolute_symbol, num_symbols, sections, num_sections);
}

bool du_fh_schedule_ul(void *handle, uint64_t absolute_symbol, int num_symbols, int ant_id, const du_tx_dl_section_t *sections, int num_sections)
{
  du_fh_t *fh = (du_fh_t *)handle;
  return du_tx_schedule_ul(fh->tx_scheduler, absolute_symbol, num_symbols, ant_id, sections, num_sections);
}

bool du_fh_schedule_prach(void *handle, uint64_t start_absolute_symbol, int ant_id, const du_tx_prach_section_t *prach)
{
  du_fh_t *fh = (du_fh_t *)handle;
  return du_tx_schedule_prach(fh->tx_scheduler, start_absolute_symbol, fh->cfg.prach_eaxc_offset + ant_id, prach);
}

int du_fh_wait_slot(void *handle, uint64_t *absolute_slot)
{
  du_fh_t *fh = (du_fh_t *)handle;
  void *ev;
  int skipped = -1;
  // Behind: skip the oldest slots until fewer than DU_FH_MAX_SLOT_BACKLOG are left pending
  do {
    slot_sem_wait(&fh->slot_sem);
    if (__atomic_load_n(&fh->stopped, __ATOMIC_ACQUIRE)) {
      slot_sem_post(&fh->slot_sem); // so that later calls return too
      return -1;
    }
    AssertFatal(rte_ring_dequeue(fh->slot_events, &ev) == 0, "slot event semaphore/ring mismatch\n");
    skipped++;
  } while (rte_ring_count(fh->slot_events) >= DU_FH_MAX_SLOT_BACKLOG);
  *absolute_slot = (uint64_t)(uintptr_t)ev;
  return skipped;
}

bool du_fh_read_ul_iq_upto(void *handle, uint32_t **rxdataF, int nb_rx, uint64_t last_absolute_symbol, uint64_t *absolute_symbol)
{
  du_fh_t *fh = (du_fh_t *)handle;
  return du_packet_processor_read_ul_iq_upto(fh->packet_processor, rxdataF, nb_rx, last_absolute_symbol, absolute_symbol);
}

bool du_fh_read_prach_iq_upto(void *handle,
                              int16_t *rxdata,
                              uint64_t last_absolute_symbol,
                              uint64_t *start_absolute_symbol,
                              int *antenna,
                              int *section_id)
{
  du_fh_t *fh = (du_fh_t *)handle;
  return du_packet_processor_read_prach_iq_upto(fh->packet_processor, rxdata, last_absolute_symbol, start_absolute_symbol, antenna, section_id);
}

int du_fh_get_utc_anchor_point(void *handle, uint64_t *hyper_frame, uint32_t *frame, uint32_t *slot, struct timespec *ts)
{
  if (!handle) return -1;
  du_fh_t *fh = (du_fh_t *)handle;
  return fh_timer_get_utc_anchor_point(&fh->io.timer, hyper_frame, frame, slot, ts);
}

void du_fh_get_stats(void *handle, du_packet_processor_stats_t *rx_stats, du_tx_scheduler_stats_t *tx_stats)
{
  du_fh_t *fh = (du_fh_t *)handle;
  if (rx_stats) du_packet_processor_get_stats(fh->packet_processor, rx_stats);
  if (tx_stats) du_tx_get_stats(fh->tx_scheduler, tx_stats);
}

void du_fh_print_stats(void *handle)
{
  if (!handle) return;
  du_fh_t *fh = (du_fh_t *)handle;
  du_packet_processor_print_stats(fh->packet_processor);
  du_tx_print_stats(fh->tx_scheduler);
  uint64_t sent_later = 0;
  uint64_t backlog_full = 0;
  for (int i = 0; i < fh->io_config.num_ports; i++) {
    sent_later += fh->io.send[i].backlog_queued - fh->io.send[i].backlog_count;
    backlog_full += fh->io.send[i].backlog_full;
  }
  if (sent_later > 0)
    LOG_I(HW, "  NIC Refused, Sent Later: %lu\n", sent_later);
  if (backlog_full > 0)
    LOG_I(HW, "  NIC Refused, Backlog Full Drops: %lu\n", backlog_full);
}
