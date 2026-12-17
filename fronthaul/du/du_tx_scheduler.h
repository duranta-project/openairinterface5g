#pragma once

#include "fh_compression.h"
#include "xran_pkt_api.h"
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <rte_mbuf.h>

#ifdef __cplusplus
extern "C" {
#endif

// One PRB group within a DL symbol, with its own beam. A symbol may have several.
// Packets are queued less than this many symbols before their send symbol
#define DU_TX_WINDOW_SYMBOLS 256

typedef struct {
  uint16_t beam_id;
  uint16_t start_prb;
  uint16_t num_prb;
  uint16_t section_id;
} du_tx_dl_section_t;

// Section type 3 (PRACH) C-Plane fields, O-RAN CUS 7.5.2
typedef struct {
  uint8_t filter_index;
  uint16_t time_offset;
  uint8_t fft_size; // exponent of 2
  uint8_t scs;
  uint16_t section_id;
  uint16_t beam_id;
  uint8_t num_symbol;
  uint16_t start_prb;
  uint8_t num_prb;
  int32_t freq_offset; // in half PRACH subcarriers relative to the channel center
} du_tx_prach_section_t;

typedef void *(*du_tx_alloc_func_t)(void *io_controller);
typedef void (*du_tx_send_func_t)(void *io_controller, struct rte_mbuf **mbufs, uint32_t num_mbufs);
// Called on the symbol tick with each UL C-Plane message just before it is sent, eCPRI header
// first; the message must not be changed.
typedef void (*du_tx_cplane_sent_func_t)(void *user_data, const struct rte_mbuf *cplane);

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
                           void *cplane_sent_user_data);

// Static U-Plane compression, an M-Plane setting of the O-RU: the U-Plane carries no udCompHdr. Call it before the first use.
void du_tx_scheduler_set_static_compression(void *context);

// Send the C-Plane T1a before the slot it describes instead of before its first symbol. Call it before the first use.
void du_tx_scheduler_set_cplane_slot_timing(void *context);

void cleanup_du_tx_scheduler(void *context);

// Called from fh_timer's per-symbol callback (fh_timer_register_cb): files the packets queued
// since the last tick on the send wheel and transmits the ones due by this symbol. The only
// consumer of the intake ring: call it from one thread.
void du_tx_handle_absolute_symbol_tick(void *context, uint64_t absolute_symbol);

// All symbols are absolute OTA symbols counted from the GPS epoch (fh_absolute_symbol()). The calls
// build the packets on the calling thread and queue them for their T1a send symbols; the symbol tick
// only transmits them. They return false, and count why, when nothing was queued.

// The DL C-Plane and U-Plane packets of num_symbols symbols of a slot from ota_symbol on, as one batch:
// one C-Plane message per section and antenna covers all symbols, and every U-Plane packet goes after
// the C-Plane of its antenna, or not at all.
// txdataF: [symbol * nb_tx + antenna], each buffer the full num_prb worth of frequency-domain IQ.
// sections: the PRB-group/beam list, the same for every symbol and antenna.
bool du_tx_schedule_dl(void *context,
                       uint32_t **txdataF,
                       int nb_tx,
                       uint64_t ota_symbol,
                       int num_symbols,
                       const du_tx_dl_section_t *sections,
                       int num_sections);

// A UL grant (one section type 1 C-Plane message per section) for num_symbols symbols of a slot from
// ota_symbol on, of eAxC RU port ru_port.
bool du_tx_schedule_ul(void *context, uint64_t ota_symbol, int num_symbols, int ru_port, const du_tx_dl_section_t *sections, int num_sections);

// A PRACH (section type 3) C-Plane message for the occasion starting at ota_symbol.
bool du_tx_schedule_prach(void *context, uint64_t ota_symbol, int ru_port, const du_tx_prach_section_t *prach);

// TX scheduler stats
typedef struct {
  uint64_t total_dl_scheduled;
  uint64_t total_dl_sent;
  uint64_t out_of_mbufs;
  uint64_t total_cplane_dl_sent;
  uint64_t total_cplane_ul_sent;
  uint64_t dl_cplane_too_late; // DL symbols refused: their C-Plane send symbol had passed
  uint64_t ul_grant_too_late;
  uint64_t too_far_ahead; // send symbol beyond the wheel's look-ahead
  uint64_t tx_late; // reached the transmitter after its send symbol had been sent
  uint64_t send_queue_full; // send symbol's bucket full
  uint64_t intake_full; // intake ring full
  uint64_t uplane_without_cplane; // U-Plane dropped because the C-Plane announcing it was
  uint64_t invalid_request; // RU port out of range, PRBs beyond the carrier or symbols beyond the slot
} du_tx_scheduler_stats_t;

void du_tx_get_stats(void *context, du_tx_scheduler_stats_t *out);
void du_tx_print_stats(void *context);

#ifdef __cplusplus
}
#endif
