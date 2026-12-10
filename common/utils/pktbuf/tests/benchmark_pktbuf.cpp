/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include <benchmark/benchmark.h>
#include <cstdlib>
#include <sched.h>
extern "C" {
#include "pktbuf.h"
#include "common/utils/ds/spsc_q.h"
}

static const pktbuf_class_cfg_t cfg[] = {{256, 8192}, {2048, 16384}};
static pktbuf_pool_t *pool = pktbuf_pool_create("bench", cfg, 2);

static void BM_pkt_same_thread(benchmark::State &state)
{
  for (auto _ : state) {
    pkt_t *p = pkt_alloc(pool, PKTBUF_HEADROOM, state.range(0));
    benchmark::DoNotOptimize(p);
    pkt_free(p);
  }
}
BENCHMARK(BM_pkt_same_thread)->Arg(40)->Arg(1500);

static void BM_malloc_same_thread(benchmark::State &state)
{
  for (auto _ : state) {
    void *p = malloc(PKTBUF_HEADROOM + state.range(0) + PKTBUF_TAILROOM);
    benchmark::DoNotOptimize(p);
    free(p);
  }
}
BENCHMARK(BM_malloc_same_thread)->Arg(40)->Arg(1500);

/* thread 0 takes, thread 1 frees */
static spsc_q_t handover;

template <bool use_pkt>
static void BM_cross_thread(benchmark::State &state)
{
  if (state.thread_index() == 0)
    spsc_q_alloc(&handover, 1024, sizeof(void *));
  for (auto _ : state) {
    void *p;
    if (state.thread_index() == 0) {
      p = use_pkt ? (void *)pkt_alloc(pool, PKTBUF_HEADROOM, 1500) : malloc(PKTBUF_HEADROOM + 1500 + PKTBUF_TAILROOM);
      while (!spsc_q_put(&handover, &p, sizeof(p)))
        sched_yield();
    } else {
      while (!spsc_q_get(&handover, &p, sizeof(p)))
        sched_yield();
      if (use_pkt)
        pkt_free((pkt_t *)p);
      else
        free(p);
    }
  }
}
BENCHMARK(BM_cross_thread<true>)->Threads(2)->UseRealTime();
BENCHMARK(BM_cross_thread<false>)->Threads(2)->UseRealTime();

BENCHMARK_MAIN();
