/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "scenarios.h"

#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "common/utils/assertions.h"
#include "metrics.h"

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

/* ---- cell range: a UE moving to the cell edge and back ---- */

/* Path loss grows by EDGE_DB from slot EDGE_OUT to EDGE_IN, holds until
 * EDGE_BACK and is back at EDGE_HOME: the DL SNR and the UE's power headroom
 * fall by EDGE_DB. The UL SNR without closed-loop adjustment does not: the
 * MAC configures PUSCH power control with alpha 1, which compensates the
 * path loss in full until the UE runs out of power. */
#define EDGE_OUT 8000
#define EDGE_IN 12000
#define EDGE_BACK 14000
#define EDGE_HOME 18000
#define EDGE_SLOTS 24000
#define EDGE_DB 22
#define EDGE_TRACE(db_)             \
  {                                 \
    .n = 5, .ramp = true, .p = {    \
      {0, (db_)},                   \
      {EDGE_OUT, (db_)},            \
      {EDGE_IN, (db_) - EDGE_DB},   \
      {EDGE_BACK, (db_) - EDGE_DB}, \
      {EDGE_HOME, (db_)}            \
    }                               \
  }

/* MCS within `tol` of the oracle's for at least `share` of the first
 * transmissions in [from, to). */
static void check_tracking(sim_report_t *rep,
                           const char *name,
                           const sim_dir_result_t *d,
                           int from,
                           int to,
                           int tol,
                           double share,
                           const char *xfail)
{
  const sim_stats_t s = sim_stats(d, from, to, tol);
  sim_check_xfail(rep,
                  name,
                  s.new_tbs > 0 && s.near_oracle >= share * s.new_tbs,
                  xfail,
                  "%.0f%% of %d TBs within %d MCS of the oracle (>= %.0f%%)",
                  s.new_tbs ? 100.0 * s.near_oracle / s.new_tbs : 0,
                  s.new_tbs,
                  tol,
                  100 * share);
}

/* The UE stays connected and served all the way to the edge and back: link
 * adaptation follows the SNR down and up, power control and the MAC's use
 * of the PHR keep the PUSCH within the UE's power, HARQ delivers every TB,
 * and at home the UE is back in the steady state. */
static void check_cell_edge(const sim_scenario_t *s, const sim_result_t *r, sim_report_t *rep)
{
  const sim_ue_result_t *u = &r->ue[0];
  check_steady(rep, "dl_home", &u->dl, WARMUP, EDGE_OUT, NULL);
  const sim_stats_t dl_edge = sim_stats(&u->dl, EDGE_IN, EDGE_BACK, SIM_MCS_TOL);
  const sim_stats_t ul_edge = sim_stats(&u->ul, EDGE_IN, EDGE_BACK, SIM_MCS_TOL);
  sim_check(rep, "dl_served_at_edge", dl_edge.new_tbs > 0, "%d TBs", dl_edge.new_tbs);
  sim_check(rep, "ul_served_at_edge", ul_edge.new_tbs > 0, "%d TBs", ul_edge.new_tbs);
  check_tracking(rep, "dl_tracks_outbound", &u->dl, EDGE_OUT, EDGE_IN, 2, 0.9, NULL);
  check_tracking(rep, "dl_tracks_at_edge", &u->dl, EDGE_IN, EDGE_BACK, SIM_MCS_TOL, 0.9, NULL);
  check_tracking(rep, "dl_tracks_inbound", &u->dl, EDGE_BACK, EDGE_HOME, 2, 0.9, s->dl_xfail);
  /* At the edge the UE cannot reach the PUSCH SNR target even on the
   * fewest RBs: it sends at maximum power, and the MCS has to follow the SNR
   * it reaches. */
  check_tracking(rep, "ul_tracks_at_edge", &u->ul, EDGE_IN, EDGE_BACK, 2, 0.9, s->ul_xfail);
  sim_check_xfail(rep,
                  "ul_edge_throughput",
                  ul_edge.eff >= 0.9 * ul_edge.oracle_eff,
                  s->ul_xfail,
                  "%.2f of the oracle's at the edge (>= 0.90)",
                  ul_edge.oracle_eff > 0 ? ul_edge.eff / ul_edge.oracle_eff : 0);
  check_residual_bler(rep, "dl", &u->dl, 0, s->slots);
  check_residual_bler(rep, "ul", &u->ul, 0, s->slots);
  const int n = sim_tbs_to_converge(&u->dl, EDGE_HOME, SIM_MCS_TOL, 20);
  sim_check(rep, "dl_back_home", n >= 0 && n <= s->max_tbs, "%d TBs to reach the oracle MCS at home (<= %d)", n, s->max_tbs);
  check_no_release(rep, r);
}

/* ---- several UEs ---- */

/* REs of the transmissions in [from, to). */
static double dir_re(const sim_dir_result_t *d, int from, int to)
{
  double re = 0;
  for (int i = 0; i < d->n; i++)
    if (d->tx[i].slot >= from && d->tx[i].slot < to)
      re += (double)d->tx[i].rbs * 12 * d->tx[i].symbols;
  return re;
}

/* Every UE gets a first transmission in each `window` slots of [from, to). */
static void check_no_starvation(sim_report_t *rep, const char *dir, const sim_result_t *r, bool ul, int from, int to, int window)
{
  int starved = 0;
  for (int i = 0; i < r->num_ues; i++) {
    const sim_dir_result_t *d = ul ? &r->ue[i].ul : &r->ue[i].dl;
    for (int w = from; w + window <= to; w += window)
      starved += sim_stats(d, w, w + window, 0).new_tbs == 0;
  }
  char name[64];
  snprintf(name, sizeof(name), "%s_no_starvation", dir);
  sim_check(rep, name, starved == 0, "%d windows of %d slots in which a UE got nothing", starved, window);
}

/* With full buffers, proportional fair scheduling gives each UE about the
 * same share of the resources, and in DL more throughput to the UEs with a
 * better channel. Not in UL: a UE short of power gets fewer RBs in more slots,
 * as many REs and about the throughput of the others. */
static void check_pf(sim_report_t *rep, const char *dir, const sim_result_t *r, const sim_scenario_t *s, bool ul, int from, int to)
{
  double share[SIM_MAX_UES];
  double tput[SIM_MAX_UES];
  int lost = 0, tbs = 0;
  for (int i = 0; i < r->num_ues; i++) {
    const sim_dir_result_t *d = ul ? &r->ue[i].ul : &r->ue[i].dl;
    share[i] = dir_re(d, from, to);
    const sim_stats_t st = sim_stats(d, from, to, 0);
    tput[i] = st.payload_bytes;
    lost += st.lost;
    tbs += st.new_tbs;
  }
  char name[64];
  snprintf(name, sizeof(name), "%s_resource_fairness", dir);
  const double fairness = sim_jain(share, r->num_ues);
  sim_check(rep, name, fairness >= 0.9, "Jain index of the UEs' REs %.3f (>= 0.9)", fairness);
  if (!ul) {
    /* higher SNR, at least 95 % of the throughput of the UE below */
    int inversions = 0;
    for (int i = 0; i < r->num_ues; i++)
      for (int j = 0; j < r->num_ues; j++)
        inversions += sim_trace_at(&s->ue[i].dl_snr, from) > sim_trace_at(&s->ue[j].dl_snr, from) + 1 && tput[i] < 0.95 * tput[j];
    sim_check(rep, "dl_throughput_order", inversions == 0, "%d UE pairs with more SNR and less throughput", inversions);
  }
  snprintf(name, sizeof(name), "%s_residual_bler", dir);
  sim_check(rep, name, lost < 0.01 * tbs, "%d of %d TBs lost (< 1%%)", lost, tbs);
}

static void check_multi_ue_pf(const sim_scenario_t *s, const sim_result_t *r, sim_report_t *rep)
{
  check_no_starvation(rep, "dl", r, false, WARMUP, s->slots, 1000);
  check_no_starvation(rep, "ul", r, true, WARMUP, s->slots, 1000);
  check_pf(rep, "dl", r, s, false, WARMUP, s->slots);
  check_pf(rep, "ul", r, s, true, WARMUP, s->slots);
  double eff = 0, oracle = 0;
  for (int i = 0; i < r->num_ues; i++) {
    const sim_stats_t st = sim_stats(&r->ue[i].dl, WARMUP, s->slots, 0);
    eff += st.eff;
    oracle += st.oracle_eff;
  }
  sim_check_xfail(rep,
                  "dl_efficiency",
                  eff >= 0.9 * oracle,
                  s->dl_xfail,
                  "%.2f of the oracle's on the RBs used (>= 0.90)",
                  eff / oracle);
  check_no_release(rep, r);
}

/* Three UEs with the same channel: DL only, UL only, and both. Traffic in
 * the other direction must not cost a UE throughput: the bidirectional UE
 * gets the DL throughput of the DL-only one, and the UL throughput of the
 * UL-only one, within 10 %. */
static void check_bidir(const sim_scenario_t *s, const sim_result_t *r, sim_report_t *rep)
{
  const double dl_only = sim_stats(&r->ue[0].dl, WARMUP, s->slots, 0).payload_bytes;
  const double ul_only = sim_stats(&r->ue[1].ul, WARMUP, s->slots, 0).payload_bytes;
  const double dl_bi = sim_stats(&r->ue[2].dl, WARMUP, s->slots, 0).payload_bytes;
  const double ul_bi = sim_stats(&r->ue[2].ul, WARMUP, s->slots, 0).payload_bytes;
  sim_check_xfail(rep,
                  "dl_bidir_vs_unidir",
                  dl_only > 0 && fabs(dl_bi / dl_only - 1) <= 0.1,
                  s->dl_xfail,
                  "DL throughput of the bidirectional UE %.2f of the DL-only UE's (0.90..1.10)",
                  dl_only > 0 ? dl_bi / dl_only : 0);
  sim_check_xfail(rep,
                  "ul_bidir_vs_unidir",
                  ul_only > 0 && fabs(ul_bi / ul_only - 1) <= 0.1,
                  s->ul_xfail,
                  "UL throughput of the bidirectional UE %.2f of the UL-only UE's (0.90..1.10)",
                  ul_only > 0 ? ul_bi / ul_only : 0);
  for (int i = 0; i < r->num_ues; i++) {
    char name[64];
    snprintf(name, sizeof(name), "ue%d_dl", i);
    check_residual_bler(rep, name, &r->ue[i].dl, WARMUP, s->slots);
    snprintf(name, sizeof(name), "ue%d_ul", i);
    check_residual_bler(rep, name, &r->ue[i].ul, WARMUP, s->slots);
  }
  check_no_release(rep, r);
}

/* UE of multi_ue_pf: DL SNR dl_; UL power control reaches 20 dB, but the
 * headroom hr_ caps it on the whole carrier (23 dB) at 20 + hr_ - 23 dB */
#define PF_UE(dl_, hr_)                                                                                              \
  {                                                                                                                  \
    .dl_snr = SIM_CONST(dl_), .ul_snr = SIM_CONST(20), .ul_headroom = SIM_CONST(hr_), .dl_traffic = SIM_FULL_BUFFER, \
    .ul_traffic = SIM_FULL_BUFFER                                                                                    \
  }

/* Many UEs, 2 DL ports and up to 2 layers; half the UEs have a rank-2
 * channel. SU-MIMO: a UE gets 2 layers when its channel has rank 2 and the
 * oracle prefers 2 layers, never beyond its channel's rank. MU-MIMO: the
 * scheduler co-schedules UEs, only UEs of different beams, and their TBs
 * decode. */
static void check_many_ue_mimo(const sim_scenario_t *s, const sim_result_t *r, sim_report_t *rep)
{
  int rank2_tbs = 0, rank2_two = 0, rank1_tbs = 0, rank1_two = 0;
  int mu = 0, mu_lost = 0;
  for (int i = 0; i < r->num_ues; i++) {
    const sim_dir_result_t *d = &r->ue[i].dl;
    for (int k = 0; k < d->n; k++) {
      const sim_tx_t *t = &d->tx[k];
      if (t->slot < WARMUP)
        continue;
      mu += t->mu_ues > 0;
      mu_lost += t->mu_ues > 0 && t->lost;
      if (t->round != 0)
        continue;
      if (s->ue[i].rank >= 2 && t->oracle_layers == 2) {
        rank2_tbs++;
        rank2_two += t->layers == 2;
      } else if (s->ue[i].rank <= 1) {
        rank1_tbs++;
        rank1_two += t->layers > 1;
      }
    }
  }
  sim_check(rep,
            "su_mimo_rank2",
            rank2_tbs > 0 && rank2_two >= 0.9 * rank2_tbs,
            "%d of %d TBs of rank-2 UEs with 2 layers where the oracle uses 2 (>= 90%%)",
            rank2_two,
            rank2_tbs);
  sim_check(rep,
            "su_mimo_rank1",
            rank1_tbs > 0 && rank1_two == 0,
            "%d of %d TBs of rank-1 UEs with 2 layers",
            rank1_two,
            rank1_tbs);
  /* without MU-MIMO PDSCHs the MU checks would pass with nothing checked */
  sim_check_xfail(rep, "mu_mimo_used", mu > 0, s->dl_xfail, "%d MU-MIMO PDSCHs", mu);
  sim_check_xfail(rep,
                  "mu_mimo_beams",
                  mu > 0 && r->c.mu_same_beam == 0,
                  s->dl_xfail,
                  "%d of %d MU-MIMO PDSCHs/PUSCHs share a beam",
                  r->c.mu_same_beam,
                  mu);
  sim_check_xfail(rep,
                  "mu_mimo_residual_bler",
                  mu > 0 && mu_lost <= 0.01 * mu,
                  s->dl_xfail,
                  "%d of %d MU-MIMO PDSCHs lost",
                  mu_lost,
                  mu);
  check_no_starvation(rep, "dl", r, false, WARMUP, s->slots, 1000);
  double eff = 0, oracle = 0;
  int lost = 0, tbs = 0;
  for (int i = 0; i < r->num_ues; i++) {
    const sim_stats_t st = sim_stats(&r->ue[i].dl, WARMUP, s->slots, 0);
    eff += st.eff;
    oracle += st.oracle_eff;
    lost += st.lost;
    tbs += st.new_tbs;
  }
  sim_check(rep, "dl_residual_bler", lost < 0.01 * tbs, "%d of %d TBs lost (< 1%%)", lost, tbs);
  sim_check(rep, "dl_efficiency", eff >= 0.9 * oracle, "%.2f of the oracle's best rank on the RBs used (>= 0.90)", eff / oracle);
  int unsent = 0, n = 0;
  for (int i = 0; i < r->num_ues; i++)
    for (int k = 0; k < r->ue[i].ul_packets.n; k++) {
      const sim_packet_t *p = &r->ue[i].ul_packets.p[k];
      if (p->arrival >= s->slots - 200)
        continue;
      n++;
      unsent += p->sent < 0;
    }
  sim_check(rep, "ul_packets_sent", n > 0 && unsent == 0, "%d of %d packets not sent", unsent, n);
  check_no_release(rep, r);
}

/* UE i of many_ue_mimo: DL SNR 5 + 1.5 i dB, rank 2 for odd i, beam i % 4 */
#define MIMO_UE(i_)                                                                              \
  {                                                                                              \
    .dl_snr = SIM_CONST(5 + 1.5 * (i_)), .ul_snr = SIM_CONST(15), .dl_traffic = SIM_FULL_BUFFER, \
    .ul_traffic = SIM_PERIODIC(500, 40), .rank = 1 + ((i_) & 1), .beam = (i_) % 4                \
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
    {
        .name = "cell_edge",
        .description = "1 UE, DL and UL full buffer, DL 25 dB, UL 20 dB, headroom 28 dB; path loss +22 dB from slot 8000 to 12000, "
                       "back from 14000 to 18000",
        .slots = EDGE_SLOTS,
        .seed = 10,
        .num_ues = 1,
        .ue = {{
            .dl_snr = EDGE_TRACE(25),
            .ul_snr = SIM_CONST(20),
            .ul_headroom = EDGE_TRACE(28),
            .dl_traffic = SIM_FULL_BUFFER,
            .ul_traffic = SIM_FULL_BUFFER,
        }},
        .metrics_from = WARMUP,
        .max_tbs = 50, /* 0: the MCS follows the SNR on the way back */
        /* nr_ul_check_phr(): without deltaMCS, the MCS does not change the
         * power the UE needs, but the MAC lowers it to 0 when the UE lacks
         * power on min_grant_prb RBs */
        .ul_xfail = "a UE short of power on the fewest RBs gets MCS 0, though without deltaMCS the MCS does not change its power",
        .check = check_cell_edge,
    },
    {
        .name = "multi_ue_pf",
        .description = "8 UEs, DL and UL full buffer, DL 4..25 dB, UL 20 dB with headroom 12..19 dB",
        .slots = SLOTS,
        .seed = 11,
        .num_ues = 8,
        .ue =
            {PF_UE(4, 12), PF_UE(7, 13), PF_UE(10, 14), PF_UE(13, 15), PF_UE(16, 16), PF_UE(19, 17), PF_UE(22, 18), PF_UE(25, 19)},
        .metrics_from = WARMUP,
        .check = check_multi_ue_pf,
    },
    {
        .name = "bidir_vs_unidir",
        .description = "3 UEs, DL 20 dB, UL 15 dB, full buffer: DL only, UL only, both",
        .slots = SLOTS,
        .seed = 12,
        .num_ues = 3,
        .ue = {{.dl_snr = SIM_CONST(20), .ul_snr = SIM_CONST(15), .dl_traffic = SIM_FULL_BUFFER},
               {.dl_snr = SIM_CONST(20), .ul_snr = SIM_CONST(15), .ul_traffic = SIM_FULL_BUFFER},
               FULL_BUFFER(SIM_CONST(20), SIM_CONST(15))},
        .metrics_from = WARMUP,
        .check = check_bidir,
    },
    {
        .name = "many_ue_mimo",
        .description =
            "16 UEs, 2 DL ports, up to 2 layers, DL full buffer 5..27.5 dB, every other UE rank 2, 4 beams, small UL packets",
        .slots = SLOTS,
        .seed = 13,
        .cell = {.dl_ports = 2, .max_layers = 2},
        .num_ues = 16,
        .ue = {MIMO_UE(0),
               MIMO_UE(1),
               MIMO_UE(2),
               MIMO_UE(3),
               MIMO_UE(4),
               MIMO_UE(5),
               MIMO_UE(6),
               MIMO_UE(7),
               MIMO_UE(8),
               MIMO_UE(9),
               MIMO_UE(10),
               MIMO_UE(11),
               MIMO_UE(12),
               MIMO_UE(13),
               MIMO_UE(14),
               MIMO_UE(15)},
        .metrics_from = WARMUP,
        /* the DL and UL preprocessors set dmrsPorts to (1 << layers) - 1 */
        .dl_xfail = "the MAC never co-schedules UEs on the same RBs: it always uses the DMRS ports from 0",
        .check = check_many_ue_mimo,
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
