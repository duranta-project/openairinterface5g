/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#ifndef __NR_ORU_H__
#define __NR_ORU_H__
#include "openair1/PHY/defs_RU.h"
#include <pthread.h>
#include "oru_fh.h"
#include "common/utils/symbol_reorder/symbol_reorder.h"
#include "openair2/LAYER2/NR_MAC_COMMON/nr_prach_config.h"
#include "openair1/PHY/defs_gNB.h"
#include "oru_beamforming.h"
#include "common/utils/ds/work_q.h"

#define MAX_DL_READ_THREADS 8
#define MAX_DL_HELPERS_PER_READER 7 // a reader and 7 helpers: 8 chunks of 8 antennas at ORU_CODEBOOK_MAX_NB_TX (64)
#define MAX_ORU_UL_WORKERS 8

struct dl_split_s;

typedef struct {
  RU_t *ru;
  /// tx carrier
  uint64_t carrier_freq_tx[MAX_BANDS_PER_RRU];
  /// rx carrier
  uint64_t carrier_freq_rx[MAX_BANDS_PER_RRU];
  /// tx BW in PRBs
  int bw_tx[MAX_BANDS_PER_RRU];
  /// rx BW in PRBs
  int bw_rx[MAX_BANDS_PER_RRU];
  /// 3GPP FRAME Type FDD/TDD
  int frame_type;
  /// 3GPP PRACH configuration index
  int prach_config_index;
  /// 3GPP MSG1 Start frequency
  int prach_msg1_freq;
  /// 3GPP TDD periodicity (0.5 ms, 1 0.625ms, 2 1ms, 3 1.25ms, 4 2ms,5 2.5ms, 6 5ms, 7 10ms, 8 3ms, 9 4ms
  int tdd_period;
  /// number of DL slots
  int num_DL_slots;
  /// number of UL slots
  int num_UL_slots;
  /// number of DL symbols
  int num_DL_symbols;
  /// number of UL symbols
  int num_UL_symbols;
  int numerology;

  int north_cores[MAX_DL_READ_THREADS]; ///< affinity for DL reader i (-1 = unpinned); length sets num_dl_read_threads
  /// affinity of helper h of DL reader i at [i * num_dl_helpers + h]
  int north_helper_cores[MAX_DL_READ_THREADS * MAX_DL_HELPERS_PER_READER];
  int num_dl_helpers; ///< helpers per DL reader: each symbol's antennas are split over the reader and its helpers
  int south_core;
  int ul_worker_cores[MAX_ORU_UL_WORKERS];
  int num_ul_worker_cores;

  int num_dl_read_threads;
  pthread_t dl_read_threads[MAX_DL_READ_THREADS];
  pthread_t dl_helper_threads[MAX_DL_READ_THREADS * MAX_DL_HELPERS_PER_READER];
  struct dl_split_s *dl_split[MAX_DL_READ_THREADS];
  // UL work queues: their items are in flight on the UL pool, so they live until the pool is stopped
  work_q_t ul_beam_queue;
  work_q_t ul_fft_queue;
  work_q_t prach_queue;
  pthread_t south_read_thread;
  pthread_t south_write_thread;

  // South (Split 8) write thread: CPU affinity, and the mutex/cond pair used by the DL reader
  // threads to publish the shared TX timing anchor to oru_south_write_thread() at startup.
  struct {
    int core;
    pthread_mutex_t mutex;
    pthread_cond_t cond;
    int64_t start_timestamp;
    uint64_t start_hyper_frame;
    uint64_t start_symbol_index;
    bool initialized;
  } tx_write;

  symbol_reorder_t *dl_reorder;
  oru_fh_config_t fh_config;
  void *fronthaul;

  // PRACH related
  nr_prach_info_t prach_info;
  time_stats_t rx_prach;
  time_stats_t rx;
  prach_item_t prach_item;
  oru_codebook_t codebook;
  // UL Rx combine weights (PUSCH, PRACH): ul_codebook_weights if set, else a copy of codebook
  oru_codebook_t ul_codebook;
  bool threequarter_fs;

  // Real-time Self-diagnosis metrics
  uint64_t dl_packed_stats; // upper 32 bits: count, lower 32 bits: total_time_us in SQ4
  uint64_t dl_symbol_time_max_us; // in SQ4

  uint64_t ul_packed_stats; // upper 32 bits: count, lower 32 bits: total_time_us in SQ4
  uint64_t ul_ant_time_max_us; // in SQ4
  uint64_t ul_dropped_jobs;
  uint64_t prach_dropped; ///< PRACH symbols dropped because the PRACH queue was full
  uint64_t ul_symbols_missed;
  uint64_t ul_cal_overflow_dropped; // calendar symbol entry full (UL_CAL_JOBS_PER_SYMBOL)
  uint64_t ul_cal_horizon_dropped;  // job declared > UL_CAL_SLOTS slots ahead (beyond calendar ring)
} ORU_t;

int get_oru_options(ORU_t *oru);
void oru_init_frame_parms(ORU_t *oru);
// Argument of oru_north_read_worker(): DL reader idx uses dl_split[idx] and its helpers
typedef struct {
  ORU_t *oru;
  int idx;
} oru_dl_reader_arg_t;

void *oru_north_read_worker(void *arg);
void oru_start_dl_helpers(ORU_t *oru);
void oru_stop_dl_helpers(ORU_t *oru);
void oru_alloc_ul_queues(ORU_t *oru);
void oru_free_ul_queues(ORU_t *oru);
void *oru_south_read_thread(void *arg);
void *oru_south_write_thread(void *arg);
void prepare_prach_item(ORU_t *oru);
void oru_self_diagnosis(ORU_t *oru);

#endif
