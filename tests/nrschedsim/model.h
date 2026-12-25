/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/* Link model of nr_schedsim: random numbers, the decoding model and the oracle
 * MCS. Everything here is test-local on purpose: an oracle that shares tables
 * with the scheduler under test would agree with it by construction. */

#ifndef NR_SCHEDSIM_MODEL_H
#define NR_SCHEDSIM_MODEL_H

#include <stdbool.h>
#include <stdint.h>

/* MCS tables as signalled in FAPI (mcsTable / mcs_table). */
enum { SIM_MCS_TABLE_QAM64 = 0, SIM_MCS_TABLE_QAM256 = 1 };

/* BLER the oracle MCS targets: the gNB's default link adaptation target. */
#define SIM_TARGET_BLER 0.1

typedef struct {
  uint64_t state;
} sim_rng_t;

void sim_rng_seed(sim_rng_t *rng, uint64_t seed);
/* Uniform in [0, 1). */
double sim_uniform(sim_rng_t *rng);

typedef struct {
  /* Width of the BLER waterfall, dB. */
  double slope_db;
} sim_link_model_t;

/* Highest MCS index of an MCS table. */
int sim_max_mcs(int table);
/* Spectral efficiency (bit/s/Hz per layer) of an MCS, TS 38.214 Tables 5.1.3.1-1/2. */
double sim_mcs_efficiency(int table, int mcs);
/* SNR (dB) at which the first transmission of `mcs` has 10 % BLER. */
double sim_threshold_db(int table, int mcs, int layers);
/* Probability that transmission number `round` (0 = first) of a TB fails at
 * `snr_db`, with Chase combining of all rounds at the same SNR. */
double sim_fail_probability(const sim_link_model_t *m, int table, int mcs, int layers, double snr_db, int round);
/* Effective SNR of transmission number `round`, Chase combining. */
double sim_effective_snr(double snr_db, int round);
/* Largest MCS whose first transmission has at most SIM_TARGET_BLER BLER. */
int sim_oracle_mcs(const sim_link_model_t *m, int table, int layers, double snr_db);
/* Wideband CQI a UE reports (TS 38.214 5.2.2.1): the highest CQI whose
 * efficiency decodes with BLER <= SIM_TARGET_BLER, 0 if none. `cqi_table` is
 * the RRC enumeration (0 = table 1). */
int sim_cqi(const sim_link_model_t *m, int cqi_table, int layers, double snr_db);
/* Spectral efficiency of a CQI (1..15) per layer, 0 for CQI 0. */
double sim_cqi_efficiency(int cqi_table, int cqi);

#endif
