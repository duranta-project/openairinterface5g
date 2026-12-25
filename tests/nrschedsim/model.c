/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "model.h"

#include <math.h>

#include "common/utils/assertions.h"

void sim_rng_seed(sim_rng_t *rng, uint64_t seed)
{
  /* splitmix64 of the seed, so that nearby seeds give unrelated streams */
  uint64_t z = seed + 0x9e3779b97f4a7c15ULL;
  z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
  z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
  rng->state = (z ^ (z >> 31)) | 1;
}

double sim_uniform(sim_rng_t *rng)
{
  /* xorshift64* */
  uint64_t x = rng->state;
  x ^= x >> 12;
  x ^= x << 25;
  x ^= x >> 27;
  rng->state = x;
  return ((x * 0x2545f4914f6cdd1dULL) >> 11) * 0x1.0p-53;
}

/* (Qm, R x 1024) of TS 38.214 Table 5.1.3.1-1 (64QAM) and 5.1.3.1-2 (256QAM). */
static const struct {
  int qm;
  double r;
} mcs_qam64[29] = {
    {2, 120}, {2, 157}, {2, 193}, {2, 251}, {2, 308}, {2, 379}, {2, 449}, {2, 526}, {2, 602}, {2, 679},
    {4, 340}, {4, 378}, {4, 434}, {4, 490}, {4, 553}, {4, 616}, {4, 658}, {6, 438}, {6, 466}, {6, 517},
    {6, 567}, {6, 616}, {6, 666}, {6, 719}, {6, 772}, {6, 822}, {6, 873}, {6, 910}, {6, 948},
};
static const struct {
  int qm;
  double r;
} mcs_qam256[28] = {
    {2, 120},   {2, 193}, {2, 308}, {2, 449}, {2, 602}, {4, 378}, {4, 434},   {4, 490}, {4, 553}, {4, 616},
    {4, 658},   {6, 466}, {6, 517}, {6, 567}, {6, 616}, {6, 666}, {6, 719},   {6, 772}, {6, 822}, {6, 873},
    {8, 682.5}, {8, 711}, {8, 754}, {8, 797}, {8, 841}, {8, 885}, {8, 916.5}, {8, 948},
};

/* SNR (dB x 10) for 10^-3 BLER per 64QAM MCS from nr_dlsim on AWGN, 25 PRBs
 * (nr_dlsim -n 10000 -m 0 -R 25 -b 25 -e MCS -s START_SNR -t 99.99). A copy:
 * the scheduler has the same numbers, and must not be the oracle's source. */
static const int snrx10_bler1e3_qam64[29] = {
    -10, -4,  6,   16,  24,  34,  42,  50,  56,  62,  86,  92,  98,  104, 112,
    118, 124, 140, 146, 154, 162, 170, 178, 186, 194, 202, 212, 220, 245,
};
/* From 10^-3 to 10^-1 BLER on the LDPC waterfall. */
static const double bler1e3_to_1e1_db = 1.0;
/* Above the last 64QAM point (efficiency 5.55), extrapolate with the slope of
 * MCS 20..27 of the 64QAM table, in dB per bit/s/Hz. */
static const double extrapolation_db_per_eff = 3.6;

int sim_max_mcs(int table)
{
  AssertFatal(table == SIM_MCS_TABLE_QAM64 || table == SIM_MCS_TABLE_QAM256, "MCS table %d not modelled\n", table);
  return table == SIM_MCS_TABLE_QAM64 ? 28 : 27;
}

double sim_mcs_efficiency(int table, int mcs)
{
  AssertFatal(mcs >= 0 && mcs <= sim_max_mcs(table), "MCS %d out of range of table %d\n", mcs, table);
  if (table == SIM_MCS_TABLE_QAM64)
    return mcs_qam64[mcs].qm * mcs_qam64[mcs].r / 1024.0;
  return mcs_qam256[mcs].qm * mcs_qam256[mcs].r / 1024.0;
}

/* 10 % BLER threshold for one layer as a function of spectral efficiency:
 * piecewise linear through the 64QAM points, extrapolated above. */
static double threshold_from_efficiency(double eff)
{
  const int top = 28;
  for (int i = 0; i < top; i++) {
    const double e0 = sim_mcs_efficiency(SIM_MCS_TABLE_QAM64, i);
    const double e1 = sim_mcs_efficiency(SIM_MCS_TABLE_QAM64, i + 1);
    if (eff <= e1) {
      const double t0 = snrx10_bler1e3_qam64[i] / 10.0;
      const double t1 = snrx10_bler1e3_qam64[i + 1] / 10.0;
      const double t = eff <= e0 ? t0 : t0 + (t1 - t0) * (eff - e0) / (e1 - e0);
      return t - bler1e3_to_1e1_db;
    }
  }
  const double e_top = sim_mcs_efficiency(SIM_MCS_TABLE_QAM64, top);
  return snrx10_bler1e3_qam64[top] / 10.0 - bler1e3_to_1e1_db + (eff - e_top) * extrapolation_db_per_eff;
}

double sim_threshold_db(int table, int mcs, int layers)
{
  const double layer_penalty_db = layers >= 4 ? 6.0 : layers >= 2 ? 3.0 : 0.0;
  return threshold_from_efficiency(sim_mcs_efficiency(table, mcs)) + layer_penalty_db;
}

double sim_effective_snr(double snr_db, int round)
{
  return snr_db + 10.0 * log10(round + 1.0);
}

double sim_fail_probability(const sim_link_model_t *m, int table, int mcs, int layers, double snr_db, int round)
{
  /* Logistic waterfall with P = 0.1 at the threshold. */
  const double midpoint = sim_threshold_db(table, mcs, layers) - m->slope_db * log(9.0);
  return 1.0 / (1.0 + exp((sim_effective_snr(snr_db, round) - midpoint) / m->slope_db));
}

int sim_oracle_mcs(const sim_link_model_t *m, int table, int layers, double snr_db)
{
  int best = 0;
  for (int mcs = 0; mcs <= sim_max_mcs(table); mcs++)
    if (sim_fail_probability(m, table, mcs, layers, snr_db, 0) <= SIM_TARGET_BLER)
      best = mcs;
  return best;
}

/* TS 38.214 Tables 5.2.2.1-2 (table 1) and 5.2.2.1-3 (table 2): efficiency of
 * CQI 1..15, bit/s/Hz. */
static const double cqi_efficiency[2][15] = {
    {0.1523, 0.2344, 0.3770, 0.6016, 0.8770, 1.1758, 1.4766, 1.9141, 2.4063, 2.7305, 3.3223, 3.9023, 4.5234, 5.1152, 5.5547},
    {0.1523, 0.3770, 0.8770, 1.4766, 1.9141, 2.4063, 2.7305, 3.3223, 3.9023, 4.5234, 5.1152, 5.5547, 6.2266, 6.9141, 7.4063},
};

int sim_cqi(const sim_link_model_t *m, int cqi_table, int layers, double snr_db)
{
  AssertFatal(cqi_table == 0 || cqi_table == 1, "CQI table %d not modelled\n", cqi_table + 1);
  const double layer_penalty_db = layers >= 4 ? 6.0 : layers >= 2 ? 3.0 : 0.0;
  int cqi = 0;
  for (int i = 0; i < 15; i++) {
    const double midpoint = threshold_from_efficiency(cqi_efficiency[cqi_table][i]) + layer_penalty_db - m->slope_db * log(9.0);
    if (1.0 / (1.0 + exp((snr_db - midpoint) / m->slope_db)) <= SIM_TARGET_BLER)
      cqi = i + 1;
  }
  return cqi;
}

double sim_cqi_efficiency(int cqi_table, int cqi)
{
  AssertFatal(cqi_table == 0 || cqi_table == 1, "CQI table %d not modelled\n", cqi_table + 1);
  AssertFatal(cqi >= 0 && cqi <= 15, "CQI %d\n", cqi);
  return cqi == 0 ? 0 : cqi_efficiency[cqi_table][cqi - 1];
}
