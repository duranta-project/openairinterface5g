/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#ifndef NR_SCHEDSIM_SCENARIOS_H
#define NR_SCHEDSIM_SCENARIOS_H

#include <stdbool.h>
#include <stdint.h>

#include "results.h"

#define SIM_MAX_POINTS 8

/* MCS distance from the oracle that counts as converged */
#define SIM_MCS_TOL 1

/* SNR over time: p[i].db holds from slot p[i].slot until the next point, or
 * ramps linearly towards it if `ramp`. */
typedef struct {
  int n;
  bool ramp;
  struct {
    int slot;
    double db;
  } p[SIM_MAX_POINTS];
} sim_trace_t;

#define SIM_CONST(db_)          \
  {                             \
    .n = 1, .p = { {0, (db_)} } \
  }
#define SIM_STEP(db0_, slot_, db1_)                 \
  {                                                 \
    .n = 2, .p = { {0, (db0_)}, {(slot_), (db1_)} } \
  }

double sim_trace_at(const sim_trace_t *t, int slot);

typedef enum {
  SIM_TRAFFIC_NONE,
  SIM_TRAFFIC_FULL_BUFFER, /* always more data than the scheduler can serve */
  SIM_TRAFFIC_PERIODIC, /* a packet of `bytes` every `period` slots */
} sim_traffic_kind_t;

typedef struct {
  sim_traffic_kind_t kind;
  uint32_t bytes;
  int period;
} sim_traffic_t;

#define SIM_FULL_BUFFER             \
  {                                 \
    .kind = SIM_TRAFFIC_FULL_BUFFER \
  }
#define SIM_PERIODIC(bytes_, period_)                                    \
  {                                                                      \
    .kind = SIM_TRAFFIC_PERIODIC, .bytes = (bytes_), .period = (period_) \
  }

/* Failures not caused by the SNR: a first transmission whose air slot is in
 * [from, to) fails with probability p, whatever the SNR. to = 0: no end. */
typedef struct {
  double p;
  int from;
  int to;
} sim_forced_loss_t;

/* PUSCH SNR target of the gNB configuration, dB */
#define SIM_PUSCH_TARGET_DB 20

/* Power headroom of a UE whose scenario gives none, dB */
#define SIM_DEFAULT_HEADROOM_DB 40.0

#define SIM_DEFAULT_MU_ISOLATION_DB 20.0

typedef struct {
  sim_trace_t dl_snr;
  /* UL SNR of a PUSCH sent without closed-loop power control adjustment */
  sim_trace_t ul_snr;
  /* Power headroom, dB, of a PUSCH over one 15 kHz RB without closed-loop
   * adjustment: the UE cannot raise the power of a PUSCH over M RBs at SCS
   * 15 kHz x 2^mu by more than ul_headroom - 10 log10(M 2^mu). No points:
   * SIM_DEFAULT_HEADROOM_DB. */
  sim_trace_t ul_headroom;
  sim_traffic_t dl_traffic;
  sim_traffic_t ul_traffic;
  sim_forced_loss_t dl_first_tx_loss;
  sim_forced_loss_t ul_first_tx_loss;
  /* SS-RSRP reported in SSB-RSRP CSI reports, dBm */
  int rsrp_dbm;
  /* Rank of the DL channel: a PDSCH with more layers does not decode.
   * 0: 1. */
  int rank;
  /* Spatial direction of the UE, reported as the PMI. Two UEs co-scheduled
   * on the same RBs (MU-MIMO) interfere fully in the same direction and are
   * isolated by sim_scenario_t.mu_isolation_db in different ones. */
  int beam;
} sim_ue_cfg_t;

/* Cell configuration of a scenario. Zero: the defaults. */
typedef struct {
  int dl_ports; /* PDSCH antenna ports (XP, cross-polarized), 1 or 2; 0: 1 */
  int max_layers; /* maxMIMO_layers; 0: 1 */
} sim_cell_cfg_t;

typedef struct sim_scenario {
  const char *name;
  const char *description;
  int slots;
  uint64_t seed;
  sim_cell_cfg_t cell;
  int num_ues;
  sim_ue_cfg_t ue[SIM_MAX_UES];
  /* Isolation between UEs of different beams co-scheduled on the same RBs,
   * dB. 0: SIM_DEFAULT_MU_ISOLATION_DB. */
  double mu_isolation_db;
  /* First slot of the metrics window, after the initial convergence */
  int metrics_from;
  /* Bounds of the scenario's convergence or latency checks */
  int max_slots;
  int max_tbs;
  /* Known failures of the scenario's checks, NULL if none */
  const char *dl_xfail;
  const char *ul_xfail;
  /* Report the scenario's checks on the results of a run. */
  void (*check)(const struct sim_scenario *s, const sim_result_t *r, sim_report_t *rep);
} sim_scenario_t;

const sim_scenario_t *sim_find_scenario(const char *name);
void sim_list_scenarios(void);

#endif
