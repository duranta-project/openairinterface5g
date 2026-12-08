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
  SIM_TRAFFIC_FULL_BUFFER,
} sim_traffic_t;

/* Failures not caused by the SNR: a first transmission whose air slot is in
 * [from, to) fails with probability p, whatever the SNR. to = 0: no end. */
typedef struct {
  double p;
  int from;
  int to;
} sim_forced_loss_t;

typedef struct {
  sim_trace_t dl_snr;
  sim_trace_t ul_snr;
  sim_traffic_t dl_traffic;
  sim_traffic_t ul_traffic;
  sim_forced_loss_t dl_first_tx_loss;
  sim_forced_loss_t ul_first_tx_loss;
  /* SS-RSRP reported in SSB-RSRP CSI reports, dBm */
  int rsrp_dbm;
} sim_ue_cfg_t;

typedef struct sim_scenario {
  const char *name;
  const char *description;
  int slots;
  uint64_t seed;
  int num_ues;
  sim_ue_cfg_t ue[SIM_MAX_UES];
  /* Convergence bound of the scenario's check, in new transmissions */
  int max_tbs;
  /* Report the scenario's checks on the results of a run. */
  void (*check)(const struct sim_scenario *s, const sim_result_t *r, sim_report_t *rep);
} sim_scenario_t;

const sim_scenario_t *sim_find_scenario(const char *name);
void sim_list_scenarios(void);

#endif
