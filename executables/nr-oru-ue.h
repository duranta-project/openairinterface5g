/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/*
 * O-RU south side with FD-UEs instead of a radio, on an FD channel (fd_channel.h). Each UE's
 * REs pass through its channel model, with no DFT, cyclic prefix or rotation. Per UE and RE,
 * H is ue_nb_rx x nb_txru. The O-RU's digital beamforming is folded into it: port p sends with
 * weights W[p] on the TXRUs and receives with weights V[p], so the UE sees G = H W per port in DL
 * (y_r = sum_p G[r][p] x_p) and the O-RU UL port p gets sum_u sum_t (H_u V[p])[t] x_u,t. The
 * per-RE cost scales with the ports in use, not with the TXRUs.
 */

#ifndef NR_ORU_UE_H
#define NR_ORU_UE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "PHY/defs_nr_common.h"
#include "PHY/impl_defs_nr.h"
#include "executables/fd_channel.h"

typedef enum {
  ORU_UE_CHANNEL_MODEL_FLAT,
  ORU_UE_CHANNEL_MODEL_CDL_A, ///< TR 38.901, B..E follow
  ORU_UE_CHANNEL_MODEL_CDL_B,
  ORU_UE_CHANNEL_MODEL_CDL_C,
  ORU_UE_CHANNEL_MODEL_CDL_D,
  ORU_UE_CHANNEL_MODEL_CDL_E,
} oru_ue_channel_model_type_t;

typedef struct {
  oru_ue_channel_model_type_t type;
  double delay_spread_ns;
  double speed_mps;
  double gain_db;
  uint64_t seed;
} oru_ue_channel_model_t;

/// The O-RU's beamforming ports. dl[p][t], ul[p][t]: Q15 weights of port p on TXRU t; NULL:
/// port p is TXRU p (nb_ports = nb_txru).
typedef struct {
  int nb_ports;
  const c16_t *dl; ///< [nb_ports][nb_txru]
  const c16_t *ul; ///< [nb_ports][nb_txru]
} oru_ue_ports_t;

/// DL REs [re, re + len) of port's stream, len a multiple of 4 and iq 16-byte aligned.
typedef struct {
  int port;
  int re;
  int len;
  const c16_t *iq;
} oru_ue_run_t;

typedef struct {
  const char *channel_name; ///< shared memory name of the FD channel
  int num_ues;
  int ue_nb_rx;
  int ue_nb_tx;
  bool dl_publish_air; ///< publish DL at air time, not as soon as assembled
  const oru_ue_channel_model_t *models; ///< [num_ues]
  int txru_rows; ///< CDL TXRU array, spacings in wavelengths; cols 0: nb_txru / rows
  int txru_cols;
  double txru_dv;
  double txru_dh;
  /// cross-polarized TXRUs: the upper half of the rows at +45 degrees, the lower half at -45 degrees on
  /// the same positions; the UE antennas alternate 0 and 90 degrees
  bool cross_pol;
  oru_ue_ports_t ports;
} oru_ue_config_t;

typedef struct oru_ue oru_ue_t;

/// nb_txru: the O-RU's TX = RX antennas.
oru_ue_t *oru_ue_create(const oru_ue_config_t *cfg, const NR_DL_FRAME_PARMS *fp, int nb_txru);
void oru_ue_destroy(oru_ue_t *ues);

/// True once UE ue's channel model is built: until then its DL is silent and its UL and PRACH
/// dropped.
bool oru_ue_channel_ready(oru_ue_t *ues, int ue);

/// Creates the FD channel, its current symbol at first_symbol (3GPP symbols).
void oru_ue_start(oru_ue_t *ues, uint64_t first_symbol);

/// DL symbol: the DU's PRB runs, port by port. Thread safe for distinct symbols.
void oru_ue_dl_symbol(oru_ue_t *ues, uint64_t symbol, const oru_ue_run_t *runs, int nb_runs);

/// Publishes the symbols below end: the UEs read their DL, their UL is final. Thread safe.
void oru_ue_dl_publish(oru_ue_t *ues, uint64_t end);

/// Samples of an UL symbol as oru_ue_ul_read() stores it.
size_t oru_ue_ul_samples(const oru_ue_t *ues);

/// Reads the UEs' published UL symbol (frame % 1024, slot, symbol) into ul, 16-byte aligned.
/// Read once. False before oru_ue_start().
bool oru_ue_ul_read(oru_ue_t *ues, int frame, int slot, int symbol, c16_t *ul);

/// UL port's REs [re, re + len) of a symbol from oru_ue_ul_read(), len a multiple of 4 and out
/// 16-byte aligned.
void oru_ue_ul_port(oru_ue_t *ues, const c16_t *ul, int port, int re, int len, c16_t *out);

/// PRACH of published slot (frame % 1024, slot) at UL port ports[i] into rxsigF[i] (ports[i] < 0:
/// silent): n_zc bins from bin k of a dftlen-point DFT.
void oru_ue_prach(oru_ue_t *ues,
                  int frame,
                  int slot,
                  int k,
                  int dftlen,
                  int n_zc,
                  int nb_out,
                  const int *ports,
                  c16_t (*rxsigF)[NR_PRACH_SEQ_LEN_L]);

#endif
