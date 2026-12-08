/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "scenarios.h"

#include <limits.h>
#include <math.h>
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

static void check_steady_dl_ul(const sim_scenario_t *s, const sim_result_t *r, sim_report_t *rep)
{
  check_startup(rep, &r->ue[0].dl, s->max_tbs, NULL);
  check_steady(rep, "dl", &r->ue[0].dl, WARMUP, s->slots, NULL);
  check_steady(rep, "ul", &r->ue[0].ul, WARMUP, s->slots, NULL);
  check_no_release(rep, r);
}

static void check_residual_bler(sim_report_t *rep, const char *dir, const sim_dir_result_t *d, int from, int to)
{
  const sim_stats_t s = sim_stats(d, from, to, SIM_MCS_TOL);
  char name[64];
  snprintf(name, sizeof(name), "%s_residual_bler", dir);
  sim_check(rep, name, s.lost < 0.01 * s.new_tbs, "%d of %d TBs lost (< 1%%)", s.lost, s.new_tbs);
}

/* After an SNR step at `slot`: the MCS reaches the oracle within `max_tbs`
 * first transmissions and stays there, and HARQ loses no TB. */
static void check_step(sim_report_t *rep, const sim_dir_result_t *d, int slot, int max_tbs)
{
  const int n = sim_tbs_to_converge(d, slot, SIM_MCS_TOL, 20);
  sim_check(rep, "dl_convergence", n >= 0 && n <= max_tbs, "%d TBs to reach the oracle MCS (<= %d)", n, max_tbs);
  check_residual_bler(rep, "dl", d, slot, INT_MAX);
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
static void check_first_tx_loss_dir(const sim_scenario_t *s, sim_report_t *rep, const char *dir, const sim_dir_result_t *d)
{
  char name[64];
  snprintf(name, sizeof(name), "%s_before", dir);
  check_steady(rep, name, d, WARMUP, STEP_SLOT, NULL);
  const int mcs_before = sim_mcs_before(d, STEP_SLOT);
  const sim_stats_t after = sim_stats(d, STEP_SLOT + 1000, s->slots, SIM_MCS_TOL);
  snprintf(name, sizeof(name), "%s_mcs_reacts", dir);
  sim_check(rep,
            name,
            after.new_tbs > 0 && after.max_mcs < mcs_before,
            "MCS %d before, %d..%d after",
            mcs_before,
            after.min_mcs,
            after.max_mcs);
  check_residual_bler(rep, dir, d, STEP_SLOT, s->slots);
}

static void check_first_tx_loss(const sim_scenario_t *s, const sim_result_t *r, sim_report_t *rep)
{
  check_first_tx_loss_dir(s, rep, "dl", &r->ue[0].dl);
  check_no_release(rep, r);
}

static void check_ul_first_tx_loss(const sim_scenario_t *s, const sim_result_t *r, sim_report_t *rep)
{
  check_first_tx_loss_dir(s, rep, "ul", &r->ue[0].ul);
  check_no_release(rep, r);
}

/* Slots from `slot` until the PUSCH SNR is within 1 dB of the gNB's target for
 * 20 transmissions in a row. -1 if it never is. */
static int slots_to_target_snr(const sim_dir_result_t *d, int slot)
{
  int run = 0;
  int start = -1;
  for (int i = 0; i < d->n; i++) {
    const sim_tx_t *t = &d->tx[i];
    if (t->slot < slot)
      continue;
    if (fabs(t->snr_db - SIM_PUSCH_TARGET_DB) > 1.0) {
      run = 0;
      continue;
    }
    if (run++ == 0)
      start = t->slot;
    if (run == 20)
      return start - slot;
  }
  return -1;
}

/* The UL SNR drops by 10 dB with headroom to spare: closed-loop power control
 * brings the PUSCH SNR back to the target within `max_slots`, and the MCS
 * returns to the oracle's within `max_tbs` first transmissions.
 *
 * UL link adaptation follows the NACKs down at 0.2 dB each, but nothing raises
 * it back as power control restores the SNR: the MAC does not use the PUSCH
 * SNR, and the outer loop gains 0.2 dB / 9 per ACK. */
#define UL_LA_NO_SNR_XFAIL "UL link adaptation does not follow the PUSCH SNR, it regains 0.02 dB per ACK"

static void check_ul_step_drop(const sim_scenario_t *s, const sim_result_t *r, sim_report_t *rep)
{
  const sim_dir_result_t *d = &r->ue[0].ul;
  check_steady(rep, "ul_before", d, WARMUP, STEP_SLOT, NULL);
  const int n = slots_to_target_snr(d, STEP_SLOT);
  sim_check(rep, "ul_power_control", n >= 0 && n <= s->max_slots, "%d slots to the PUSCH SNR target (<= %d)", n, s->max_slots);
  const int tbs = sim_tbs_to_converge(d, STEP_SLOT, SIM_MCS_TOL, 20);
  sim_check_xfail(rep,
                  "ul_convergence",
                  tbs >= 0 && tbs <= s->max_tbs,
                  UL_LA_NO_SNR_XFAIL,
                  "%d TBs to reach the oracle MCS (<= %d)",
                  tbs,
                  s->max_tbs);
  check_residual_bler(rep, "ul", d, STEP_SLOT, s->slots);
  check_no_release(rep, r);
}

#define RAMP_END 11000

/* The headroom shrinks until the UE cannot reach the SNR target on the whole
 * carrier: the MAC has to use its power headroom reports to schedule fewer
 * RBs, so that the UE does not run out of power, and link adaptation has to
 * follow the SNR the UE can reach. */
static void check_ul_power_limited(const sim_scenario_t *s, const sim_result_t *r, sim_report_t *rep)
{
  /* A retransmission scheduled in the mixed slot, which has fewer UL symbols,
   * gets more RBs to carry its TBS, without regard to the headroom. It fails
   * in every round. */
  const char *retx_xfail = "a retransmission moved to the mixed slot takes more RBs than the headroom allows";
  const sim_dir_result_t *d = &r->ue[0].ul;
  check_steady(rep, "ul_before", d, WARMUP, STEP_SLOT, NULL);
  const sim_stats_t limited = sim_stats(d, RAMP_END, s->slots, SIM_MCS_TOL);
  sim_check_xfail(rep,
                  "ul_within_headroom",
                  limited.tx > 0 && limited.power_limited <= 0.01 * limited.tx,
                  retx_xfail,
                  "%d of %d PUSCHs lack more than 1 dB of power (<= 1%%)",
                  limited.power_limited,
                  limited.tx);
  sim_check(rep, "ul_limited_scheduled", limited.new_tbs > 0, "%d TBs", limited.new_tbs);
  sim_check(rep,
            "ul_limited_mcs_near_oracle",
            limited.near_oracle >= 0.9 * limited.new_tbs,
            "%.0f%% of TBs within %d MCS of the oracle (>= 90%%)",
            100.0 * limited.near_oracle / limited.new_tbs,
            SIM_MCS_TOL);
  check_residual_bler(rep, "ul_limited", d, RAMP_END, s->slots);
  sim_check_xfail(rep,
                  "ul_limited_throughput",
                  limited.eff >= 0.9 * limited.oracle_eff,
                  retx_xfail,
                  "%.2f of the oracle's (>= 0.90)",
                  limited.eff / limited.oracle_eff);
  check_no_release(rep, r);
}

/* Small UL packets with idle time in between: each one triggers an SR, which
 * the MAC answers with a grant, unless a grant comes first. Every packet is
 * sent, within `max_slots` slots of its arrival. */
static void check_ul_sr(const sim_scenario_t *s, const sim_result_t *r, sim_report_t *rep)
{
  const sim_ue_result_t *u = &r->ue[0];
  int unsent = 0;
  int worst = 0;
  int n = 0;
  for (int i = 0; i < u->ul_packets.n; i++) {
    const sim_packet_t *p = &u->ul_packets.p[i];
    if (p->arrival >= s->slots - s->max_slots)
      continue; /* may legitimately still be queued */
    n++;
    if (p->sent < 0)
      unsent++;
    else if (p->sent - p->arrival > worst)
      worst = p->sent - p->arrival;
  }
  sim_check(rep, "ul_sr_sent", u->sr_sent > 0, "%d positive SRs", u->sr_sent);
  sim_check(rep, "ul_packets_sent", n > 0 && unsent == 0, "%d of %d packets not sent", unsent, n);
  sim_check(rep, "ul_packet_latency", worst <= s->max_slots, "%d slots worst latency (<= %d)", worst, s->max_slots);
  check_residual_bler(rep, "ul", &u->ul, 0, s->slots);
  check_no_release(rep, r);
}

#define DL_FULL_BUFFER(dl_)                                               \
  {                                                                       \
    .dl_snr = dl_, .ul_snr = SIM_CONST(20), .dl_traffic = SIM_FULL_BUFFER \
  }
#define UL_FULL_BUFFER(ul_)                                               \
  {                                                                       \
    .dl_snr = SIM_CONST(25), .ul_snr = ul_, .ul_traffic = SIM_FULL_BUFFER \
  }
#define FULL_BUFFER(dl_, ul_)                                                                  \
  {                                                                                            \
    .dl_snr = dl_, .ul_snr = ul_, .dl_traffic = SIM_FULL_BUFFER, .ul_traffic = SIM_FULL_BUFFER \
  }

static const sim_scenario_t scenarios[] = {
    {
        .name = "steady_hi",
        .description = "1 UE, DL and UL full buffer, DL 25 dB, UL 20 dB",
        .slots = SLOTS,
        .seed = 1,
        .num_ues = 1,
        .ue = {FULL_BUFFER(SIM_CONST(25), SIM_CONST(20))},
        .max_tbs = 30, /* 20 */
        .check = check_steady_dl_ul,
    },
    {
        .name = "steady_mid",
        .description = "1 UE, DL and UL full buffer, DL 12 dB, UL 10 dB",
        .slots = SLOTS,
        .seed = 2,
        .num_ues = 1,
        .ue = {FULL_BUFFER(SIM_CONST(12), SIM_CONST(10))},
        .max_tbs = 500, /* 140: link adaptation starts from the 20 dB UL SNR */
        .check = check_steady_dl_ul,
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
            .dl_traffic = SIM_FULL_BUFFER,
            .dl_first_tx_loss = {.p = 1.0, .from = STEP_SLOT},
        }},
        .check = check_first_tx_loss,
    },
    {
        .name = "ul_step_drop",
        .description = "1 UE, UL full buffer, UL 20 dB then 10 dB from slot 9000",
        .slots = SLOTS,
        .seed = 6,
        .num_ues = 1,
        .ue = {UL_FULL_BUFFER(SIM_STEP(20, STEP_SLOT, 10))},
        .max_slots = 410, /* 327: the MAC averages the PUSCH SNR over about 40 PUSCHs */
        .max_tbs = 60, /* 122; 44 with the BLER window link adaptation it replaced */
        .check = check_ul_step_drop,
    },
    {
        .name = "ul_first_tx_loss",
        .description = "1 UE, UL full buffer, 20 dB, every first transmission lost from slot 9000",
        .slots = SLOTS,
        .seed = 7,
        .num_ues = 1,
        .ue = {{
            .dl_snr = SIM_CONST(25),
            .ul_snr = SIM_CONST(20),
            .ul_traffic = SIM_FULL_BUFFER,
            .ul_first_tx_loss = {.p = 1.0, .from = STEP_SLOT},
        }},
        .check = check_ul_first_tx_loss,
    },
    {
        .name = "ul_power_limited",
        .description = "1 UE, UL full buffer, UL 10 dB, headroom 40 dB falling to 25 dB from slot 9000 to 11000",
        .slots = SLOTS,
        .seed = 8,
        .num_ues = 1,
        .ue = {{
            .dl_snr = SIM_CONST(25),
            .ul_snr = SIM_CONST(10),
            .ul_headroom = {.n = 3, .ramp = true, .p = {{0, 40}, {STEP_SLOT, 40}, {RAMP_END, 25}}},
            .ul_traffic = SIM_FULL_BUFFER,
        }},
        .check = check_ul_power_limited,
    },
    {
        .name = "ul_sr",
        .description = "1 UE, a 1000-byte UL packet every 20 slots, UL 20 dB",
        .slots = SLOTS,
        .seed = 9,
        .num_ues = 1,
        .ue = {{
            .dl_snr = SIM_CONST(25),
            .ul_snr = SIM_CONST(20),
            .ul_traffic = SIM_PERIODIC(1000, 20),
        }},
        .max_slots = 85, /* 67: 27 for most packets, a TDD period more when a grant is too small */
        .check = check_ul_sr,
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
