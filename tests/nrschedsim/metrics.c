/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "metrics.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "common/utils/assertions.h"
#include "common/utils/utils.h"
#include "model.h"

static int cmp_int(const void *a, const void *b)
{
  return *(const int *)a - *(const int *)b;
}

/* Latency from arrival to delivery of the packets of `n` lists that arrived
 * in [from, to). */
static sim_latency_t latency(const sim_packet_list_t *const *l, int n, int from, int to, double slot_ms)
{
  sim_latency_t lat = {0};
  int total = 1;
  for (int j = 0; j < n; j++)
    total += l[j]->n;
  int *d = malloc_or_fail(total * sizeof(*d));
  double sum = 0;
  for (int j = 0; j < n; j++)
    for (int i = 0; i < l[j]->n; i++) {
      const sim_packet_t *p = &l[j]->p[i];
      if (p->arrival < from || p->arrival >= to)
        continue;
      if (p->delivered < 0) {
        lat.undelivered++;
        continue;
      }
      d[lat.packets++] = p->delivered - p->arrival;
      sum += p->delivered - p->arrival;
    }
  if (lat.packets > 0) {
    qsort(d, lat.packets, sizeof(*d), cmp_int);
    lat.mean_ms = sum / lat.packets * slot_ms;
    lat.p95_ms = d[(int)ceil(0.95 * lat.packets) - 1] * slot_ms;
    lat.max_ms = d[lat.packets - 1] * slot_ms;
  }
  free(d);
  return lat;
}

/* Transmission-based metrics of one direction of a UE in [from, to). */
static sim_dir_metrics_t dir_metrics(const sim_dir_result_t *d, int from, int to, double duration_s)
{
  sim_dir_metrics_t m = {0};
  double mcs = 0;
  double layers = 0;
  double eff = 0;
  double oracle = 0;
  int first_fail = 0;
  for (int i = 0; i < d->n; i++) {
    const sim_tx_t *t = &d->tx[i];
    if (t->slot < from || t->slot >= to)
      continue;
    m.tx_bytes += t->tbs;
    m.re += (uint64_t)t->rbs * 12 * t->symbols;
    m.energy_j += t->energy_j;
    m.mu_tx += t->mu_ues > 0;
    m.lost += t->lost;
    oracle += t->oracle_eff;
    if (!t->fail) {
      m.tb_bytes += t->tbs;
      m.delivered_bytes += t->payload_bytes;
      eff += sim_mcs_efficiency(t->table, t->mcs) * t->layers * t->rbs;
    }
    if (t->round > 0) {
      m.retx++;
      continue;
    }
    m.new_tbs++;
    first_fail += t->fail;
    mcs += t->mcs;
    layers += t->layers;
  }
  if (m.new_tbs > 0) {
    m.first_bler = (double)first_fail / m.new_tbs;
    m.residual_bler = (double)m.lost / m.new_tbs;
    m.mean_mcs = mcs / m.new_tbs;
    m.mean_layers = layers / m.new_tbs;
  }
  m.oracle_ratio = oracle > 0 ? eff / oracle : 0;
  m.throughput_mbps = duration_s > 0 ? m.delivered_bytes * 8 / duration_s / 1e6 : 0;
  m.bits_per_re = m.re > 0 ? m.delivered_bytes * 8.0 / m.re : 0;
  return m;
}

static void finish_energy(sim_dir_metrics_t *m)
{
  m->energy_nj_per_bit = m->delivered_bytes > 0 ? m->energy_j / (m->delivered_bytes * 8.0) * 1e9 : 0;
}

static void add_dir(sim_dir_metrics_t *sum, const sim_dir_metrics_t *m)
{
  sum->offered_bytes += m->offered_bytes;
  sum->delivered_bytes += m->delivered_bytes;
  sum->tb_bytes += m->tb_bytes;
  sum->tx_bytes += m->tx_bytes;
  sum->new_tbs += m->new_tbs;
  sum->retx += m->retx;
  sum->lost += m->lost;
  sum->re += m->re;
  sum->energy_j += m->energy_j;
  sum->mu_tx += m->mu_tx;
  /* weighted by first transmissions, divided in finish_sum() */
  sum->first_bler += m->first_bler * m->new_tbs;
  sum->mean_mcs += m->mean_mcs * m->new_tbs;
  sum->mean_layers += m->mean_layers * m->new_tbs;
  sum->throughput_mbps += m->throughput_mbps;
}

static void finish_sum(sim_dir_metrics_t *sum, double oracle_eff, double eff)
{
  if (sum->new_tbs > 0) {
    sum->first_bler /= sum->new_tbs;
    sum->mean_mcs /= sum->new_tbs;
    sum->mean_layers /= sum->new_tbs;
    sum->residual_bler = (double)sum->lost / sum->new_tbs;
  }
  sum->oracle_ratio = oracle_eff > 0 ? eff / oracle_eff : 0;
  sum->bits_per_re = sum->re > 0 ? sum->delivered_bytes * 8.0 / sum->re : 0;
  finish_energy(sum);
}

double sim_jain(const double *x, int n)
{
  if (n < 2)
    return 1;
  double s = 0, s2 = 0;
  for (int i = 0; i < n; i++) {
    s += x[i];
    s2 += x[i] * x[i];
  }
  return s2 > 0 ? s * s / (n * s2) : 1;
}

void sim_compute_metrics(const sim_result_t *r, uint32_t full_buffer_dl, uint32_t full_buffer_ul, sim_metrics_t *m)
{
  memset(m, 0, sizeof(*m));
  const int from = r->metrics_from;
  const int to = r->slots;
  const double slot_ms = 1.0 / (1 << r->mu);
  m->slots = to - from;
  m->duration_s = m->slots * slot_ms / 1000;
  m->bandwidth_hz = r->n_rb * 12.0 * (15e3 * (1 << r->mu));
  m->num_ues = r->num_ues;

  double dl_eff = 0, dl_oracle = 0, ul_eff = 0, ul_oracle = 0;
  double dl_tput[SIM_MAX_UES], ul_tput[SIM_MAX_UES];
  int n_dl = 0, n_ul = 0;
  const sim_packet_list_t *all_dl[SIM_MAX_UES], *all_ul[SIM_MAX_UES];
  for (int i = 0; i < r->num_ues; i++) {
    const sim_ue_result_t *u = &r->ue[i];
    sim_ue_metrics_t *um = &m->ue[i];
    um->rnti = u->rnti;
    um->dl = dir_metrics(&u->dl, from, to, m->duration_s);
    um->ul = dir_metrics(&u->ul, from, to, m->duration_s);
    um->dl.offered_bytes = u->c.dl_offered_bytes;
    um->ul.offered_bytes = u->c.ul_offered_bytes;
    um->ul.energy_j += u->c.pucch_energy_j;
    const sim_packet_list_t *dl_packets = &u->dl_packets, *ul_packets = &u->ul_packets;
    um->dl.latency = latency(&dl_packets, 1, from, to, slot_ms);
    um->ul.latency = latency(&ul_packets, 1, from, to, slot_ms);
    all_dl[i] = dl_packets;
    all_ul[i] = ul_packets;
    finish_energy(&um->dl);
    finish_energy(&um->ul);
    um->pucch = u->c.pucch;
    um->sr = u->c.sr;
    um->csi_reports = u->c.csi_reports;
    um->phr = u->c.phr;
    add_dir(&m->dl, &um->dl);
    add_dir(&m->ul, &um->ul);
    const sim_stats_t dls = sim_stats(&u->dl, from, to, 0);
    const sim_stats_t uls = sim_stats(&u->ul, from, to, 0);
    dl_eff += dls.eff;
    dl_oracle += dls.oracle_eff;
    ul_eff += uls.eff;
    ul_oracle += uls.oracle_eff;
    if (full_buffer_dl & (1u << i))
      dl_tput[n_dl++] = um->dl.throughput_mbps;
    if (full_buffer_ul & (1u << i))
      ul_tput[n_ul++] = um->ul.throughput_mbps;
  }
  finish_sum(&m->dl, dl_oracle, dl_eff);
  finish_sum(&m->ul, ul_oracle, ul_eff);
  m->dl.latency = latency(all_dl, r->num_ues, from, to, slot_ms);
  m->ul.latency = latency(all_ul, r->num_ues, from, to, slot_ms);
  m->dl_fairness = sim_jain(dl_tput, n_dl);
  m->ul_fairness = sim_jain(ul_tput, n_ul);

  const sim_cell_counters_t *c = &r->c;
  const double bw_t = m->bandwidth_hz * m->duration_s;
  m->dl_spectral_efficiency = bw_t > 0 ? m->dl.delivered_bytes * 8 / bw_t : 0;
  m->ul_spectral_efficiency = bw_t > 0 ? m->ul.delivered_bytes * 8 / bw_t : 0;
  m->dl_bits_per_available_re = c->dl_re_avail ? m->dl.delivered_bytes * 8.0 / c->dl_re_avail : 0;
  m->ul_bits_per_available_re = c->ul_re_avail ? m->ul.delivered_bytes * 8.0 / c->ul_re_avail : 0;
  m->dl_utilization = c->dl_re_avail ? (double)c->re_pdsch / c->dl_re_avail : 0;
  m->ul_utilization = c->ul_re_avail ? (double)c->re_pusch / c->ul_re_avail : 0;
  m->gnb_energy_j = c->gnb_energy_j;
  m->gnb_power_w = m->duration_s > 0 ? c->gnb_energy_j / m->duration_s : 0;
  m->gnb_energy_nj_per_bit = m->dl.delivered_bytes ? c->gnb_energy_j / (m->dl.delivered_bytes * 8.0) * 1e9 : 0;
  m->ue_energy_j = m->ul.energy_j;
  m->ue_energy_nj_per_bit = m->ul.energy_nj_per_bit;
  m->dl_dci = c->dl_dci;
  m->ul_dci = c->ul_dci;
  m->cces = c->cces;
  const double dl_re = (double)(c->re_pdsch + c->re_pdcch + c->re_ssb + c->re_csirs);
  m->pdcch_re_share = dl_re > 0 ? c->re_pdcch / dl_re : 0;
  m->ssb_re_share = dl_re > 0 ? c->re_ssb / dl_re : 0;
  m->csirs_re_share = dl_re > 0 ? c->re_csirs / dl_re : 0;
  m->pdsch_mu = c->pdsch_mu;
  m->pusch_mu = c->pusch_mu;
  m->mu_same_beam = c->mu_same_beam;
}

static void print_dir(FILE *f, const char *name, const sim_dir_metrics_t *d)
{
  fprintf(f,
          "    %s: %.2f Mbit/s, %llu of %llu bytes offered delivered, %d TBs, %d retx, %d lost, BLER %.3f first / %.4f residual, "
          "MCS %.1f, layers %.2f, %.2f of oracle, %.2f bit/RE, %.4g J (%.4g nJ/bit)",
          name,
          d->throughput_mbps,
          (unsigned long long)d->delivered_bytes,
          (unsigned long long)d->offered_bytes,
          d->new_tbs,
          d->retx,
          d->lost,
          d->first_bler,
          d->residual_bler,
          d->mean_mcs,
          d->mean_layers,
          d->oracle_ratio,
          d->bits_per_re,
          d->energy_j,
          d->energy_nj_per_bit);
  if (d->mu_tx)
    fprintf(f, ", %d MU-MIMO", d->mu_tx);
  if (d->latency.packets || d->latency.undelivered)
    fprintf(f,
            ", latency %.1f/%.1f/%.1f ms mean/p95/max, %d undelivered",
            d->latency.mean_ms,
            d->latency.p95_ms,
            d->latency.max_ms,
            d->latency.undelivered);
  fprintf(f, "\n");
}

void sim_print_metrics(const sim_metrics_t *m, FILE *f)
{
  fprintf(f, "  metrics over %d slots (%.2f s):\n", m->slots, m->duration_s);
  for (int i = 0; i < m->num_ues; i++) {
    const sim_ue_metrics_t *u = &m->ue[i];
    fprintf(f, "  UE %04x: %d PUCCH, %d SR, %d CSI reports, %d PHR\n", u->rnti, u->pucch, u->sr, u->csi_reports, u->phr);
    print_dir(f, "DL", &u->dl);
    print_dir(f, "UL", &u->ul);
  }
  fprintf(f, "  cell:\n");
  print_dir(f, "DL", &m->dl);
  print_dir(f, "UL", &m->ul);
  fprintf(f,
          "    spectral efficiency DL %.3f UL %.3f bit/s/Hz; bits per available RE DL %.3f UL %.3f; utilization DL %.3f UL %.3f\n",
          m->dl_spectral_efficiency,
          m->ul_spectral_efficiency,
          m->dl_bits_per_available_re,
          m->ul_bits_per_available_re,
          m->dl_utilization,
          m->ul_utilization);
  fprintf(f, "    fairness (Jain) DL %.3f UL %.3f\n", m->dl_fairness, m->ul_fairness);
  fprintf(f,
          "    gNB %.4g J radiated, %.4g W average, %.4g nJ/bit; UEs %.4g J, %.4g nJ/bit\n",
          m->gnb_energy_j,
          m->gnb_power_w,
          m->gnb_energy_nj_per_bit,
          m->ue_energy_j,
          m->ue_energy_nj_per_bit);
  fprintf(f,
          "    control: %d DL DCIs, %d UL DCIs, %d CCEs; DL RE share PDCCH %.3f SSB %.3f CSI-RS %.3f; MU-MIMO PDSCH %d PUSCH %d, "
          "%d in the same beam\n",
          m->dl_dci,
          m->ul_dci,
          m->cces,
          m->pdcch_re_share,
          m->ssb_re_share,
          m->csirs_re_share,
          m->pdsch_mu,
          m->pusch_mu,
          m->mu_same_beam);
}

static void json_dir(FILE *f, const char *name, const sim_dir_metrics_t *d, const char *indent)
{
  fprintf(f,
          "%s\"%s\": {\"offered_bytes\": %llu, \"delivered_bytes\": %llu, \"tb_bytes\": %llu, \"tx_bytes\": %llu, "
          "\"new_tbs\": %d, \"retx\": %d, \"lost\": %d, \"first_bler\": %.5f, \"residual_bler\": %.5f, "
          "\"throughput_mbps\": %.4f, \"mean_mcs\": %.3f, \"mean_layers\": %.3f, \"oracle_ratio\": %.4f, "
          "\"re\": %llu, \"bits_per_re\": %.4f, \"energy_j\": %.6f, \"energy_nj_per_bit\": %.3f, \"mu_tx\": %d, "
          "\"latency\": {\"packets\": %d, \"undelivered\": %d, \"mean_ms\": %.3f, \"p95_ms\": %.3f, \"max_ms\": %.3f}}",
          indent,
          name,
          (unsigned long long)d->offered_bytes,
          (unsigned long long)d->delivered_bytes,
          (unsigned long long)d->tb_bytes,
          (unsigned long long)d->tx_bytes,
          d->new_tbs,
          d->retx,
          d->lost,
          d->first_bler,
          d->residual_bler,
          d->throughput_mbps,
          d->mean_mcs,
          d->mean_layers,
          d->oracle_ratio,
          (unsigned long long)d->re,
          d->bits_per_re,
          d->energy_j,
          d->energy_nj_per_bit,
          d->mu_tx,
          d->latency.packets,
          d->latency.undelivered,
          d->latency.mean_ms,
          d->latency.p95_ms,
          d->latency.max_ms);
}

void sim_write_metrics_json(const sim_metrics_t *m, const char *scenario, uint64_t seed, FILE *f)
{
  fprintf(f, "{\n  \"scenario\": \"%s\",\n  \"seed\": %llu,\n", scenario, (unsigned long long)seed);
  fprintf(f, "  \"slots\": %d,\n  \"duration_s\": %.4f,\n  \"bandwidth_hz\": %.0f,\n", m->slots, m->duration_s, m->bandwidth_hz);
  fprintf(f, "  \"cell\": {\n");
  json_dir(f, "dl", &m->dl, "    ");
  fprintf(f, ",\n");
  json_dir(f, "ul", &m->ul, "    ");
  fprintf(f,
          ",\n    \"dl_spectral_efficiency\": %.5f, \"ul_spectral_efficiency\": %.5f,\n"
          "    \"dl_bits_per_available_re\": %.5f, \"ul_bits_per_available_re\": %.5f,\n"
          "    \"dl_utilization\": %.5f, \"ul_utilization\": %.5f,\n"
          "    \"dl_fairness\": %.5f, \"ul_fairness\": %.5f,\n"
          "    \"gnb_energy_j\": %.6f, \"gnb_power_w\": %.4f, \"gnb_energy_nj_per_bit\": %.4f,\n"
          "    \"ue_energy_j\": %.6f, \"ue_energy_nj_per_bit\": %.4f,\n"
          "    \"dl_dci\": %d, \"ul_dci\": %d, \"cces\": %d,\n"
          "    \"pdcch_re_share\": %.5f, \"ssb_re_share\": %.5f, \"csirs_re_share\": %.5f,\n"
          "    \"pdsch_mu\": %d, \"pusch_mu\": %d, \"mu_same_beam\": %d\n  },\n",
          m->dl_spectral_efficiency,
          m->ul_spectral_efficiency,
          m->dl_bits_per_available_re,
          m->ul_bits_per_available_re,
          m->dl_utilization,
          m->ul_utilization,
          m->dl_fairness,
          m->ul_fairness,
          m->gnb_energy_j,
          m->gnb_power_w,
          m->gnb_energy_nj_per_bit,
          m->ue_energy_j,
          m->ue_energy_nj_per_bit,
          m->dl_dci,
          m->ul_dci,
          m->cces,
          m->pdcch_re_share,
          m->ssb_re_share,
          m->csirs_re_share,
          m->pdsch_mu,
          m->pusch_mu,
          m->mu_same_beam);
  fprintf(f, "  \"ue\": [\n");
  for (int i = 0; i < m->num_ues; i++) {
    const sim_ue_metrics_t *u = &m->ue[i];
    fprintf(f,
            "    {\"rnti\": \"%04x\", \"pucch\": %d, \"sr\": %d, \"csi_reports\": %d, \"phr\": %d,\n",
            u->rnti,
            u->pucch,
            u->sr,
            u->csi_reports,
            u->phr);
    json_dir(f, "dl", &u->dl, "     ");
    fprintf(f, ",\n");
    json_dir(f, "ul", &u->ul, "     ");
    fprintf(f, "}%s\n", i + 1 < m->num_ues ? "," : "");
  }
  fprintf(f, "  ]\n}\n");
}
