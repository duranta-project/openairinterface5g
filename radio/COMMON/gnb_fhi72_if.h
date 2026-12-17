/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#ifndef GNB_FHI72_IF_H
#define GNB_FHI72_IF_H

#include "common/utils/time_meas.h" // time_stats_t
#include "radio/COMMON/common_lib.h" // duplex_mode_t
#include "common/utils/threadPool/thread-pool.h" // tpool_t
#include "openair1/PHY/impl_defs_nr.h" // NR_DOWNLINK_SLOT, NR_UPLINK_SLOT, NR_MIXED_SLOT
#include "common/platform_types.h" // c16_t

struct PHY_VARS_gNB_s;

// C-plane sections of a symbol: a slot of an eAxC carries at most 32 (XRAN_MAX_SECTIONS_PER_SLOT) anyway
#define CP_MAX_SECTIONS_PER_SYMBOL 32

/*! PRBs [start_prb, start_prb + num_prb) of a symbol of an eAxC, with their beam: what one C-plane section describes */
typedef struct {
  uint16_t start_prb;
  uint16_t num_prb;
  uint16_t beam; // beamId = 0: no beamforming
} cp_section_t;

/*! the C-plane sections of one symbol of an eAxC */
typedef struct {
  int num_secs;
  cp_section_t sec[CP_MAX_SECTIONS_PER_SYMBOL];
} cp_section_list_t;

/*! \brief Split 7.2 configuration */
typedef struct split7_config {
  /*! duplexing mode */
  duplex_mode_t duplex_mode;
  /*! number of downlink resource blocks */
  int num_rb_dl;
  /*! number of L1 TX baseband ports (txdataF buffers), <= RU TX antennas: one DL eAxC each */
  int num_tx_bb;
  /*! number of L1 RX baseband ports (rxdataF buffers), <= RU RX antennas: one UL eAxC each */
  int num_rx_bb;
  /*! number of distributed radio-units */
  int num_distributed_ru;
  /*! TX/RX bandwidth in Hz */
  double tx_bw;
  double rx_bw;
  /*! TX/RX center frequency in Hz, of every eAxC */
  double tx_freq;
  double rx_freq;
  /*! TX gain in dB, of every eAxC */
  double tx_gain;
  /*! Common numerology */
  int mu;
  /*! number of slots per frame */
  int slots_per_frame;
  /*! number of slots TX is processed ahead of RX */
  int sl_ahead;
  /*! direction of each slot in a frame, as nr_slot_select(): NR_DOWNLINK_SLOT, NR_UPLINK_SLOT or NR_MIXED_SLOT (FDD: all) */
  uint8_t slot_dir[160];
  /*! frequency-domain RX buffers, index: [0..num_rx_bb[; points to RU_t common.rxdataF */
  int32_t **rxdataF;
  /*! RU thread pool for per-antenna U-plane (de)compression; NULL: inline. Points to RU_t threadPool */
  tpool_t *tpool;
  /*! PRACH index used for PRACH */
  int prach_index;
  /*! PRACH frequency start, from RRC's msg1-FrequencyStart */
  int prach_freq_start;
  /*! PRACH sequence offset in the PRACH PRBs, in int16 (2 per subcarrier): 2 * k_bar of TS 38.211 Table 6.3.3.2-1 */
  int prach_kbar;
  /*! the RU takes C-plane symInc as +1 symbol, also after a multi-symbol section (O-RAN CUS §7.5.3.3: after its last) */
  bool symInc_one_symbol;
  /*! the TDD period length, if TDD indicated */
  int n_tdd_period;
  /*! TDD frame structure, if TDD indicated */
  struct {
    symbol_direction_t sym_dir[14];
  } slot_dirs[160];
  /*! this is the exponent in 2^X for the FFT size */
  uint16_t fftSize;

  /*! this is the ceil of the exponent in 2^X for the prach FFT size */
  uint16_t prach_fftSize;
  // M-plane related parameters
  uint16_t dl_k0[5];
  uint16_t ul_k0[5];
  uint16_t cp_prefix0;
  uint16_t cp_prefix_other;

  time_stats_t dl_cp;
  time_stats_t dl_up;
  time_stats_t ul_cp;
  time_stats_t ul_up;

} split7_config_t;

/* split 7.2 fronthaul callbacks used by the gNB TX path (tx_func()) */
typedef struct fhi72_transport_s {
  split7_config_t s7cfg;
  pthread_t pthread;
  void (*dl_up)(split7_config_t *s7cfg, c16_t **txdataF, int frame, int slot);
  void (*ul_cp)(split7_config_t *s7cfg, uint16_t **beam_id, int frame, int slot);
  void (*dl_cp)(split7_config_t *s7cfg, uint16_t **beam_id, int frame, int slot);
  void (*prach_cp)(split7_config_t *s7cfg, uint16_t **beam_id, int frame, int slot);
} fhi72_transport_t;

typedef int (*fhi72_init_t)(struct PHY_VARS_gNB_s *gNB);

#endif /* GNB_FHI72_IF_H */
