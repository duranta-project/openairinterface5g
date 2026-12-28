/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#ifndef __DU_FH_H__
#define __DU_FH_H__

#include <stdint.h>
#include <stdbool.h>
#include "fh_compression.h"
#include "fh_eal.h"
#include "fh_io.h"
#include "fh_symbol.h"
#include "du_packet_processor.h"
#include "du_tx_scheduler.h"

/**
 * DU Fronthaul Configuration
 */
typedef struct {
  fh_comp_method_t comp_type;
  fh_comp_hdr_type_t comp_hdr_type;
  uint8_t iq_width; // 0 defaults to 16 (uncompressed); set explicitly when comp_type != FH_COMP_NONE
  bool cplane_per_symbol; // the caller schedules symbol by symbol: T1a of the C-Plane counts from the symbol, not from its slot
  int numerology;
  uint16_t num_prbs;
  uint16_t mtu;
  char *ru_mac_addrs[FH_IO_MAX_PORTS];
  int num_ru_mac_addrs;
  fh_dpdk_config_t dpdk_conf;
  int worker_core;
  int worker_rt_priority; // SCHED_FIFO priority of the worker, 0 for normal scheduling
  bool fdd_mode;
  fh_tdd_pattern_t tdd_pattern;
  uint32_t T1a_cp_dl_min_uS;
  uint32_t T1a_cp_dl_max_uS;
  uint32_t T1a_cp_ul_min_uS;
  uint32_t T1a_cp_ul_max_uS;
  uint32_t T1a_up_min_uS;
  uint32_t T1a_up_max_uS;
  uint32_t Ta4_min_uS;
  uint32_t Ta4_max_uS;
  int prach_eaxc_offset;
  int prach_kbar;
} du_fh_config_t;

/**
 * @brief Initialize the O-DU Fronthaul interface.
 *
 * @param cfg Pointer to the fronthaul configuration structure.
 * @return void* Pointer to the initialized fronthaul handle, or NULL on failure.
 */
void *du_fh_init(du_fh_config_t *cfg);

/**
 * @brief Clean up and release resources used by the O-DU Fronthaul interface.
 *
 * @param handle Pointer to the fronthaul handle.
 */
void du_fh_cleanup(void *handle);

/**
 * @brief Start the O-DU Fronthaul processing threads and loops.
 *
 * @param handle Pointer to the fronthaul handle.
 * @return int 0 on success, negative on error.
 */
int du_fh_start(void *handle);

/**
 * @brief Stop the O-DU Fronthaul processing.
 *
 * @param handle Pointer to the fronthaul handle.
 */
void du_fh_stop(void *handle);

/*
 * Every symbol and slot of this API is absolute: counted from the GPS epoch, as fh_absolute_symbol()
 * gives it. Antennas are indexes from 0; the library maps them to eAxC RU ports.
 *
 * The C-Plane drives both directions. In DL, a symbol's U-Plane goes after its C-Plane, or not at
 * all. In UL, the receive side expects exactly what the C-Plane messages announced when they were
 * sent: their symbols, PRBs and compression.
 */

/**
 * @brief Schedule the DL C-Plane and U-Plane of num_symbols consecutive symbols of a slot. One
 *        C-Plane message per section and antenna covers them all.
 *
 * @param txdataF Frequency-domain IQ, [symbol * nb_tx + antenna], each buffer num_prbs wide.
 * @param absolute_symbol The first symbol.
 * @param sections PRB-group/beam sections, the same for every symbol and antenna.
 * @return false if nothing was queued (too late, too far ahead, or out of buffers).
 */
bool du_fh_schedule_dl(void *handle, uint32_t **txdataF, int nb_tx, uint64_t absolute_symbol, int num_symbols, const du_tx_dl_section_t *sections, int num_sections);

/**
 * @brief Schedule a UL grant (section type 1 C-Plane) for num_symbols consecutive symbols of a slot
 *        of an antenna, from absolute_symbol on: one message per section. When it is sent, the
 *        symbols' U-Plane is expected as it describes.
 *
 * @return false if the grant was not queued; then no U-Plane is expected either.
 */
bool du_fh_schedule_ul(void *handle, uint64_t absolute_symbol, int num_symbols, int ant_id, const du_tx_dl_section_t *sections, int num_sections);

/**
 * @brief Schedule a PRACH (section type 3) C-Plane message for the occasion of an antenna starting
 *        at start_absolute_symbol. When the message is sent, the occasion's U-Plane is expected as
 *        it describes, on the antenna's PRACH eAxC.
 *
 * @return false if the message was not queued; then no PRACH U-Plane is expected either.
 */
bool du_fh_schedule_prach(void *handle, uint64_t start_absolute_symbol, int ant_id, const du_tx_prach_section_t *prach);

#define DU_FH_MAX_SLOT_BACKLOG 2

/**
 * @brief Block until the next OTA slot's UL receive window has closed.
 *
 * One event is produced per slot (DL or UL) from the fronthaul timer, so this is the L1 RX loop's
 * real-time clock. Older events are skipped until fewer than DU_FH_MAX_SLOT_BACKLOG are left pending.
 *
 * @param absolute_slot Set to the slot number counted from the GPS epoch.
 * @return Number of skipped slots, or -1 once du_fh_stop() has been called.
 */
int du_fh_wait_slot(void *handle, uint64_t *absolute_slot);

/**
 * @brief Non-blocking read of the next ready UL symbol, only if it is at or before last_absolute_symbol.
 */
bool du_fh_read_ul_iq_upto(void *handle, uint32_t **rxdataF, int nb_rx, uint64_t last_absolute_symbol, uint64_t *absolute_symbol);

/**
 * @brief Non-blocking read of the next ready PRACH job, only if its occasion starts at or before
 *        last_absolute_symbol. A later job is kept for the next call.
 *
 * @return true if a job was read.
 */
bool du_fh_read_prach_iq_upto(void *handle,
                              int16_t *rxdata,
                              uint64_t last_absolute_symbol,
                              uint64_t *start_absolute_symbol,
                              int *antenna,
                              int *section_id);

/**
 * @brief Get the UTC anchor point mapping between 5G time and system time.
 *
 * @param handle Pointer to the fronthaul handle.
 * @param hyper_frame Pointer to store the reference hyperframe number (1024 frames each)
 * @param frame Pointer to store the reference frame number.
 * @param slot Pointer to store the reference slot number.
 * @param ts Pointer to a timespec structure to store the corresponding system time.
 * @return 0 on success, negative on error.
 */
int du_fh_get_utc_anchor_point(void *handle, uint64_t *hyper_frame, uint32_t *frame, uint32_t *slot, struct timespec *ts);

/**
 * @brief Get statistics for both RX (packet processor) and TX (scheduler).
 *
 * @param handle Pointer to the fronthaul handle.
 * @param rx_stats Pointer to store RX stats.
 * @param tx_stats Pointer to store TX stats.
 */
void du_fh_get_stats(void *handle, du_packet_processor_stats_t *rx_stats, du_tx_scheduler_stats_t *tx_stats);

/**
 * @brief Print statistics to stdout.
 *
 * @param handle Pointer to the fronthaul handle.
 */
void du_fh_print_stats(void *handle);

#endif
