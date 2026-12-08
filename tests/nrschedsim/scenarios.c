/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "scenarios.h"

#include <stdio.h>
#include <string.h>

#include "common/utils/assertions.h"

double sim_trace_at(const sim_trace_t *t, int slot)
{
  AssertFatal(t->n > 0, "empty SNR trace\n");
  int i = 0;
  while (i + 1 < t->n && slot >= t->p[i + 1].slot)
    i++;
  if (!t->ramp || i + 1 == t->n || slot <= t->p[i].slot)
    return t->p[i].db;
  const double f = (double)(slot - t->p[i].slot) / (t->p[i + 1].slot - t->p[i].slot);
  return t->p[i].db + f * (t->p[i + 1].db - t->p[i].db);
}

/* Slots before the steady state is measured. */
#define WARMUP 7000
#define SLOTS 14000

/* Steady state of one direction in [from, to): the MCS follows the oracle,
 * HARQ recovers what the first transmission loses, and the throughput is close
 * to what the oracle MCS would give. A known failure of the MCS check is
 * reported with `mcs_xfail` as its reason. */
static void check_steady(sim_report_t *rep, const char *dir, const sim_dir_result_t *d, int from, int to, const char *mcs_xfail)
{
  const sim_stats_t s = sim_stats(d, from, to, SIM_MCS_TOL);
  char name[64];
  snprintf(name, sizeof(name), "%s_scheduled", dir);
  sim_check(rep, name, s.new_tbs > 0, "%d TBs", s.new_tbs);
  if (s.new_tbs == 0)
    return;
  snprintf(name, sizeof(name), "%s_mcs_near_oracle", dir);
  sim_check_xfail(rep,
                  name,
                  s.near_oracle >= 0.9 * s.new_tbs,
                  mcs_xfail,
                  "%.0f%% of TBs within %d MCS of the oracle (>= 90%%)",
                  100.0 * s.near_oracle / s.new_tbs,
                  SIM_MCS_TOL);
  snprintf(name, sizeof(name), "%s_residual_bler", dir);
  sim_check(rep, name, s.lost < 0.01 * s.new_tbs, "%d of %d TBs lost (< 1%%)", s.lost, s.new_tbs);
  snprintf(name, sizeof(name), "%s_throughput", dir);
  sim_check(rep, name, s.eff >= 0.9 * s.oracle_eff, "%.2f of the oracle's (>= 0.90)", s.eff / s.oracle_eff);
}

static void check_no_release(sim_report_t *rep, const sim_result_t *r)
{
  sim_check(rep,
            "no_ue_release",
            r->ue_context_release_requests == 0,
            "%d UE context release requests",
            r->ue_context_release_requests);
}

/* From the initial MCS to the oracle's at the start of the run. */
static void check_startup(sim_report_t *rep, const sim_dir_result_t *d, int max_tbs, const char *xfail)
{
  const int n = sim_tbs_to_converge(d, 0, SIM_MCS_TOL, 20);
  sim_check_xfail(rep, "dl_startup", n >= 0 && n <= max_tbs, xfail, "%d TBs to reach the oracle MCS (<= %d)", n, max_tbs);
}

static void check_steady_dl(const sim_scenario_t *s, const sim_result_t *r, sim_report_t *rep)
{
  check_startup(rep, &r->ue[0].dl, s->max_tbs, NULL);
  check_steady(rep, "dl", &r->ue[0].dl, WARMUP, s->slots, NULL);
  check_no_release(rep, r);
}

/* After an SNR step at `slot`: the MCS reaches the oracle within `max_tbs`
 * first transmissions and stays there, and HARQ loses no TB. */
static void check_step(sim_report_t *rep, const sim_dir_result_t *d, int slot, int max_tbs)
{
  const int n = sim_tbs_to_converge(d, slot, SIM_MCS_TOL, 20);
  sim_check(rep, "dl_convergence", n >= 0 && n <= max_tbs, "%d TBs to reach the oracle MCS (<= %d)", n, max_tbs);
  const sim_stats_t s = sim_stats(d, slot, d->n ? d->tx[d->n - 1].slot + 1 : slot, SIM_MCS_TOL);
  sim_check(rep, "dl_residual_bler", s.lost < 0.01 * s.new_tbs, "%d of %d TBs lost (< 1%%)", s.lost, s.new_tbs);
}

#define STEP_SLOT 9000

static void check_step_drop(const sim_scenario_t *s, const sim_result_t *r, sim_report_t *rep)
{
  check_steady(rep, "dl_before", &r->ue[0].dl, WARMUP, STEP_SLOT, NULL);
  check_step(rep, &r->ue[0].dl, STEP_SLOT, s->max_tbs);
  check_no_release(rep, r);
}

static void check_step_rise(const sim_scenario_t *s, const sim_result_t *r, sim_report_t *rep)
{
  check_steady(rep, "dl_before", &r->ue[0].dl, WARMUP, STEP_SLOT, NULL);
  check_step(rep, &r->ue[0].dl, STEP_SLOT, s->max_tbs);
  check_no_release(rep, r);
}

/* Every first transmission fails from STEP_SLOT on, whatever the MCS, and
 * every retransmission succeeds (the PR #265 hardware CI case). Link
 * adaptation cannot fix this, but it must react: the MCS has to leave the
 * value it had when the failures started. HARQ delivers every TB. */
static void check_first_tx_loss(const sim_scenario_t *s, const sim_result_t *r, sim_report_t *rep)
{
  const sim_dir_result_t *d = &r->ue[0].dl;
  check_steady(rep, "dl_before", d, WARMUP, STEP_SLOT, NULL);
  const int mcs_before = sim_mcs_before(d, STEP_SLOT);
  const sim_stats_t after = sim_stats(d, STEP_SLOT + 1000, s->slots, SIM_MCS_TOL);
  sim_check(rep,
            "dl_mcs_reacts",
            after.new_tbs > 0 && after.max_mcs < mcs_before,
            "MCS %d before, %d..%d after",
            mcs_before,
            after.min_mcs,
            after.max_mcs);
  const sim_stats_t all = sim_stats(d, STEP_SLOT, s->slots, SIM_MCS_TOL);
  sim_check(rep, "dl_residual_bler", all.lost < 0.01 * all.new_tbs, "%d of %d TBs lost (< 1%%)", all.lost, all.new_tbs);
  check_no_release(rep, r);
}

#define DL_FULL_BUFFER(dl_)                                                        \
  {                                                                                \
    .dl_snr = dl_, .ul_snr = SIM_CONST(20), .dl_traffic = SIM_TRAFFIC_FULL_BUFFER, \
  }

static const sim_scenario_t scenarios[] = {
    {
        .name = "steady_hi",
        .description = "1 UE, DL full buffer, 25 dB",
        .slots = SLOTS,
        .seed = 1,
        .num_ues = 1,
        .ue = {DL_FULL_BUFFER(SIM_CONST(25))},
        .max_tbs = 30, /* 20 */
        .check = check_steady_dl,
    },
    {
        .name = "steady_mid",
        .description = "1 UE, DL full buffer, 12 dB",
        .slots = SLOTS,
        .seed = 2,
        .num_ues = 1,
        .ue = {DL_FULL_BUFFER(SIM_CONST(12))},
        .max_tbs = 500, /* 390: link adaptation starts from the 20 dB UL SNR */
        .check = check_steady_dl,
    },
    {
        .name = "step_drop",
        .description = "1 UE, DL full buffer, 25 dB then 15 dB from slot 9000",
        .slots = SLOTS,
        .seed = 3,
        .num_ues = 1,
        .ue = {DL_FULL_BUFFER(SIM_STEP(25, STEP_SLOT, 15))},
        .max_tbs = 40, /* 29 */
        .check = check_step_drop,
    },
    {
        .name = "step_rise",
        .description = "1 UE, DL full buffer, 15 dB then 25 dB from slot 9000",
        .slots = SLOTS,
        .seed = 4,
        .num_ues = 1,
        .ue = {DL_FULL_BUFFER(SIM_STEP(15, STEP_SLOT, 25))},
        .max_tbs = 310, /* 249 */
        .check = check_step_rise,
    },
    {
        .name = "first_tx_loss",
        .description = "1 UE, DL full buffer, 22 dB, every first transmission lost from slot 9000",
        .slots = SLOTS,
        .seed = 5,
        .num_ues = 1,
        .ue = {{
            .dl_snr = SIM_CONST(22),
            .ul_snr = SIM_CONST(20),
            .dl_traffic = SIM_TRAFFIC_FULL_BUFFER,
            .dl_first_tx_loss = {.p = 1.0, .from = STEP_SLOT},
        }},
        .check = check_first_tx_loss,
    },
};

const sim_scenario_t *sim_find_scenario(const char *name)
{
  for (size_t i = 0; i < sizeof(scenarios) / sizeof(scenarios[0]); i++)
    if (strcmp(scenarios[i].name, name) == 0)
      return &scenarios[i];
  return NULL;
}

void sim_list_scenarios(void)
{
  for (size_t i = 0; i < sizeof(scenarios) / sizeof(scenarios[0]); i++)
    printf("%-18s %s\n", scenarios[i].name, scenarios[i].description);
}
