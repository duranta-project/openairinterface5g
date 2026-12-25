/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "results.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

#include "common/utils/assertions.h"
#include "model.h"

void sim_record_tx(sim_dir_result_t *d, const sim_tx_t *tx)
{
  if (d->n == d->cap) {
    d->cap = d->cap ? 2 * d->cap : 1024;
    d->tx = realloc(d->tx, d->cap * sizeof(*d->tx));
    AssertFatal(d->tx != NULL, "out of memory\n");
  }
  d->tx[d->n++] = *tx;
}

int sim_record_packet(sim_packet_list_t *l, int arrival)
{
  if (l->n == l->cap) {
    l->cap = l->cap ? 2 * l->cap : 256;
    l->p = realloc(l->p, l->cap * sizeof(*l->p));
    AssertFatal(l->p != NULL, "out of memory\n");
  }
  l->p[l->n] = (sim_packet_t){.arrival = arrival, .sent = -1, .delivered = -1};
  return l->n++;
}

sim_stats_t sim_stats(const sim_dir_result_t *d, int from, int to, int tol)
{
  sim_stats_t s = {.min_mcs = -1, .max_mcs = -1};
  for (int i = 0; i < d->n; i++) {
    const sim_tx_t *t = &d->tx[i];
    if (t->slot < from || t->slot >= to)
      continue;
    s.tx++;
    s.power_limited += t->power_lack_db > 1.0;
    s.oracle_eff += t->oracle_eff;
    s.lost += t->lost;
    if (!t->fail) {
      s.eff += sim_mcs_efficiency(t->table, t->mcs) * t->layers * t->rbs;
      s.payload_bytes += t->payload_bytes;
    }
    if (t->round != 0)
      continue;
    s.new_tbs++;
    s.first_fail += t->fail;
    s.near_oracle += abs(t->mcs - t->oracle_mcs) <= tol;
    if (s.min_mcs < 0 || t->mcs < s.min_mcs)
      s.min_mcs = t->mcs;
    if (t->mcs > s.max_mcs)
      s.max_mcs = t->mcs;
  }
  return s;
}

int sim_tbs_to_converge(const sim_dir_result_t *d, int from, int tol, int hold)
{
  int count = 0; /* first transmissions since `from` */
  int run = 0; /* consecutive first transmissions near the oracle */
  for (int i = 0; i < d->n; i++) {
    const sim_tx_t *t = &d->tx[i];
    if (t->slot < from || t->round != 0)
      continue;
    count++;
    run = abs(t->mcs - t->oracle_mcs) <= tol ? run + 1 : 0;
    if (run == hold)
      return count - hold;
  }
  return -1;
}

int sim_mcs_before(const sim_dir_result_t *d, int slot)
{
  int mcs = -1;
  for (int i = 0; i < d->n && d->tx[i].slot < slot; i++)
    if (d->tx[i].round == 0)
      mcs = d->tx[i].mcs;
  return mcs;
}

static void report(const char *verdict, const char *name, const char *reason, const char *fmt, va_list ap)
{
  printf("  %-5s %-28s ", verdict, name);
  vprintf(fmt, ap);
  if (reason)
    printf(" [expected failure: %s]", reason);
  printf("\n");
}

void sim_check(sim_report_t *rep, const char *name, bool ok, const char *fmt, ...)
{
  va_list ap;
  va_start(ap, fmt);
  report(ok ? "PASS" : "FAIL", name, NULL, fmt, ap);
  va_end(ap);
  rep->failed += !ok;
}

void sim_check_xfail(sim_report_t *rep, const char *name, bool ok, const char *reason, const char *fmt, ...)
{
  va_list ap;
  va_start(ap, fmt);
  if (reason) {
    report(ok ? "XPASS" : "XFAIL", name, reason, fmt, ap);
    rep->failed += ok;
  } else {
    report(ok ? "PASS" : "FAIL", name, NULL, fmt, ap);
    rep->failed += !ok;
  }
  va_end(ap);
}
