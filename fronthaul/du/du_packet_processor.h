#pragma once

#include "fh_compression.h"
#include "fh_histogram.h"
#include "xran_pkt_api.h"
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
  uint64_t total_uplane_received;
  uint64_t uplane_err_early;
  uint64_t uplane_err_late;
  uint64_t ul_tdd_mismatch;
  uint64_t uplane_not_announced; // eAxC, section or PRBs no UL C-Plane message announced
  uint64_t uplane_truncated; // shorter than the PRBs its section header claims
  uint64_t uplane_too_many_fragments; // more packets for one antenna and symbol than are kept
  uint64_t application_too_slow;
  uint64_t out_of_mbufs;
  uint64_t expect_out_of_window; // UL expectation for a symbol already released, or too far ahead
  uint64_t expect_invalid; // UL expectation for an antenna out of range, PRBs beyond the carrier, or too many sections
  fh_histogram_t ul_uplane_hist;
} du_packet_processor_stats_t;

// Creates a packet processor. Ta4_min_uS/Ta4_max_uS bound how long after OTA a UL U-Plane packet is
// accepted. The TDD pattern repeats every tdd_pattern_length_slots slots and ends with num_ul_slots
// UL slots, preceded by num_ul_symbols UL symbols; in FDD every symbol is UL and the pattern is
// ignored. Returns the context.
void *init_du_packet_processor(int numerology,
                               int num_prb,
                               uint32_t Ta4_min_uS,
                               uint32_t Ta4_max_uS,
                               int num_ul_slots,
                               int num_ul_symbols,
                               int tdd_pattern_length_slots,
                               bool fdd_mode,
                               size_t mtu,
                               struct xran_eaxcid_config eaxcid_config);

// Static U-Plane compression, an M-Plane setting of the O-RU: the U-Plane carries no udCompHdr. Call it before the first use.
void du_packet_processor_set_static_compression(void *context);

// Frees the context.
void cleanup_du_packet_processor(void *context);

// Advances the clock to absolute_symbol. Releases, in symbol order, every UL symbol job whose Ta4
// window has closed, and an empty job for every UL symbol nothing was expected for once its OTA
// has passed. Called once per symbol from the fronthaul timer.
void du_packet_processor_handle_absolute_symbol_tick(void *context, uint64_t absolute_symbol);

// Takes a UL U-Plane packet (mbuf starting at the eCPRI header). Keeps it if it arrives inside Ta4
// for a symbol and antenna announced with du_packet_processor_expect_ul_symbol(), otherwise frees
// it and counts why. A job is released early once all expected PRBs have arrived and every
// earlier UL symbol has been released, so jobs always come out in symbol order.
void du_packet_processor_handle_uplane_packet(void *context, void *pkt);

// Announces that section section_id, num_prb PRBs from start_prb, of UL U-Plane will arrive for
// absolute_symbol on antenna ant_id, compressed with comp_method and iq_width; call it before the
// symbol's Ta4 window opens. U-Plane packets outside the announced sections are dropped. Up to
// MAX_UL_SECTIONS sections per antenna and symbol; a symbol already released, too far ahead, or not
// UL is refused and counted. The first call for a symbol sets its compression.
void du_packet_processor_expect_ul_symbol(void *context, uint64_t absolute_symbol, int ant_id, int section_id, int start_prb, int num_prb, fh_comp_method_t comp_method, uint8_t iq_width);

// Number of UL symbol jobs ready to be read.
int du_packet_processor_get_ready_ul_job_count(void *context);

// Reads the next ready UL symbol job into rxdataF (nb_rx antennas, num_prb PRBs each, zero where
// nothing arrived) and returns its time. Blocks until a job is ready.
void du_packet_processor_read_ul_iq(void *context, uint32_t **rxdataF, int nb_rx, uint64_t *hyper_frame, int *frame, int *slot, int *symbol);

// Like du_packet_processor_read_ul_iq(), but never blocks and only reads a job at or before
// last_absolute_symbol. Returns false if no job is ready or the next one is later; that job is
// kept for the next call.
bool du_packet_processor_read_ul_iq_upto(void *context, uint32_t **rxdataF, int nb_rx, uint64_t last_absolute_symbol, uint64_t *absolute_symbol);

// Copies the stats.
void du_packet_processor_get_stats(void *context, du_packet_processor_stats_t *out);

// Logs the stats and the receive timing histograms, then clears the histograms.
void du_packet_processor_print_stats(void *context);

#ifdef __cplusplus
}
#endif
