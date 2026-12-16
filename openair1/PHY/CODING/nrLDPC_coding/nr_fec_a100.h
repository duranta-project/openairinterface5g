/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/*!
 * \file nr_fec_a100.h
 * \brief Offload the LDPC decode of the UL chain to the K3 A100 cluster.
 *
 * Why: on the K3 the A100 cluster (cpu8-15) has a 1024-bit vector unit and, per
 * core pair, two near TCM banks -- the aligned layered TCM decoder runs ~1.4x
 * faster there than the same code on X100, and it does not compete with the DL
 * for the X100 cores.  The X100 chain keeps everything else (FEP, channel
 * estimation, demodulation); only nrLDPC_coding_decoder() moves.
 *
 * Design rules that this file enforces:
 *   * the handoff is issued from the *dedicated* L1 RX thread and it waits
 *     there.  It is never issued from a thread-pool task: holding a pool worker
 *     while waiting for A100 would be worse than decoding in place.
 *   * each worker writes its own TID to /proc/set_ai_thread *before* touching
 *     any vector code (the VLEN switch is per thread and must precede the first
 *     vsetvl in that thread's stack frame), then pins itself to its core.
 *   * the segment tasks of the decoder run INLINE on the worker (an empty pool
 *     has len_thr == 0, and pushTpool() then executes the task synchronously),
 *     so the whole decode stays inside the A100 cluster and the TCM slab that
 *     the layered kernel allocates is the worker's own bank.
 *
 * RISC-V only, and off by default:  OAI_FEC_A100=<nworkers>  (1..8), plus
 * OAI_FEC_A100_CORE0=<first cpu> (default 8).
 */

#ifndef __NR_FEC_A100_H__
#define __NR_FEC_A100_H__

#if defined(__riscv) && !defined(NO_TPOOL_TX_RX_SPLIT)

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sched.h>
#include <time.h>
#include <sys/types.h>
#include <sys/syscall.h>
#include "PHY/CODING/nrLDPC_coding/nrLDPC_coding_interface.h"

#define FEC_A100_MAXW 8

typedef struct {
  pthread_mutex_t mtx;
  pthread_cond_t cnd;
  nrLDPC_slot_decoding_parameters_t *job;
  int job_done;
  int nworkers;
  int started;
  int stop;
  int cpu0;
  unsigned long long n_jobs, sum_us, max_us;
  int echo;      /* OAI_FEC_A100_ECHO: extra ack-only round trips per job */
  int echo_skip; /* set while such a round trip is in flight */
  nrLDPC_coding_decoder_t *fn;
  pthread_t th[FEC_A100_MAXW];
} fec_a100_t;

static fec_a100_t fec_a100 = {.mtx = PTHREAD_MUTEX_INITIALIZER,
                              .cnd = PTHREAD_COND_INITIALIZER,
                              .nworkers = 0,
                              .started = 0,
                              .cpu0 = 8};

/*! [fec-a100-pool] A real thread pool whose workers live in the A100 cluster.
 *
 * This replaces the hand-off design above.  `initNamedTpool()` creates its workers
 * through `threadCreate(..., affinity >= 8)`, which routes them to `tc_ai_wrapper`
 * (see common/utils/system.c): each writes its own TID to /proc/set_ai_thread and then
 * pins itself, so the whole pool runs in the A100 cluster.  Pointing
 * `slot_parameters.threadPool` at it makes nrLDPC_coding_decoder() push the C code
 * blocks of one slot onto N A100 cores and join -- no hand-off thread, no cond var,
 * and nothing shared between workers except the pool's own queues.
 *
 * OAI_FEC_A100=<n>      number of workers (1..4, clamped to stay inside cpu8..15)
 * OAI_FEC_A100_CORE0=<c> first core (default 8)
 * returns NULL when the offload is disabled, so the caller keeps the normal path.
 *
 * The A100 core list is built consecutively from the first core; a stride of 2
 * (8,10,12,14) is only *recommended*, because in nrLDPC_tcm.h each pair shares a
 * bank pair.  Originally the
 * 3 MiB TCM is 8 banks of 384 KiB and the decoder's ~482 KiB working set makes
 * every slab reserve TWO banks ("a 2-bank slab must start on an even bank"), so
 * the 8 banks only yield FOUR slabs: {0,1},{2,3},{4,5},{6,7}.  The core pairs are
 * (cpu8,cpu9)->{0,1}, (cpu10,cpu11)->{2,3}, (cpu12,cpu13)->{4,5},
 * (cpu14,cpu15)->{6,7}.  Pinning two decoders to cpus 8+9 therefore makes the
 * second one take the *next* pair's banks, i.e. a FAR bank: measured on this
 * board, far-bank is 52x slower (1253 ns vs 24 ns per 384 B).  One core per pair
 * -- 8,10,12,14 -- gives every worker its own near pair. */
/* [k3] Set from gNBs.[0].k3_tuning.fec_a100 by the gNB application;
 * -1 = not configured (fall back to OAI_FEC_A100 / disabled). */
extern int k3_fec_a100_conf;
extern int k3_fec_a100_core0_conf;

static inline tpool_t *fec_a100_pool(void)
{
  static tpool_t pool;
  static int state = -1; /* -1 unknown, 0 off, 1 on */
  if (state >= 0)
    return state ? &pool : NULL;

  int n = k3_fec_a100_conf;
  const char *e = getenv("OAI_FEC_A100");   /* command line / env overrides the conf */
  if (e && *e)
    n = atoi(e);
  if (n <= 0) {
    state = 0;
    return NULL;
  }
  /* [k3] OAI_FEC_A100_CORE0 overrides k3_tuning.fec_a100_core0 (default 8) */
  const char *c = getenv("OAI_FEC_A100_CORE0");
  int c0 = (c && *c) ? atoi(c) : k3_fec_a100_core0_conf;
  if (c0 < 8 || c0 > 15)
    c0 = 8;
  /* One core per TCM bank pair: the decoder's ~482 KiB working set reserves TWO
   * banks per slab and a 2-bank slab must start on an EVEN bank.  Consecutive cores
   * would put a worker on the far bank of its pair, which is ~52x slower (1253 ns vs
   * 24 ns per 384 B) -> UL decode collapses -> only small UL grants (measured: UL
   * 32.5 Mbps with stride 2 vs 9.7 Mbps with consecutive cores). */
  if (c0 & 1)
    c0--;
  if (n > 4)
    n = 4;
  if (c0 + 2 * (n - 1) > 15)
    n = (15 - c0) / 2 + 1;

  char params[64];
  const char *lst = NULL;
  if (lst && lst[0]) {
    /* [dec-cores] explicit core list, e.g. "0,5,6,8,10": the X100 cores that used to
     * decode inside the RX pool PLUS A100 cores (which get a near TCM bank pair;
     * X100 threads fall back to the aligned heap because TCM is refused below cpu8).
     * One pool, one pushTpool per slot, so the C code blocks spread over all of them. */
    snprintf(params, sizeof params, "%s", lst);
  } else {
    int off = 0;
    for (int i = 0; i < n; i++)
      off += snprintf(params + off, sizeof params - off, i ? ",%d" : "%d", c0 + 2 * i);
  }
  initTpool(params, &pool, false);
  fprintf(stderr,
          "[fec-a100-pool] %d decode worker(s) on cpu%s via tpool "
          "(stride 2 = one core per TCM bank pair; consecutive cores are ~52x slower)\n",
          n,
          params);
  state = 1;
  return &pool;
}

static inline unsigned long long fec_a100_now_us(void)
{
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (unsigned long long)t.tv_sec * 1000000ULL + (unsigned long long)t.tv_nsec / 1000ULL;
}

/* move THIS thread to the A100 cluster and pin it */
static inline int fec_a100_enter_cluster(int cpu)
{
  int rc = 0;
  int fd = open("/proc/set_ai_thread", O_WRONLY);
  if (fd >= 0) {
    char b[32];
    const int n = snprintf(b, sizeof b, "%ld\n", (long)syscall(SYS_gettid));
    if (write(fd, b, n) < 0)
      rc = -1;
    close(fd);
  } else {
    rc = -1;
  }
  /* pin with a raw syscall: CPU_ZERO/CPU_SET/sched_setaffinity need _GNU_SOURCE
   * to be defined before <sched.h>, which this TU cannot guarantee */
  unsigned long mask = 1UL << cpu;
  if (syscall(SYS_sched_setaffinity, 0, sizeof mask, &mask) != 0)
    rc = -1;
  return rc;
}

static void *fec_a100_worker(void *arg)
{
  const int cpu = (int)(long)arg;
  if (fec_a100_enter_cluster(cpu) != 0)
    fprintf(stderr, "[fec-a100] WARN: could not switch to the A100 cluster on cpu%d\n", cpu);

  for (;;) {
    nrLDPC_slot_decoding_parameters_t *job = NULL;
    int skip = 0;
    pthread_mutex_lock(&fec_a100.mtx);
    while (fec_a100.job == NULL && !fec_a100.stop)
      pthread_cond_wait(&fec_a100.cnd, &fec_a100.mtx);
    if (fec_a100.stop) {
      pthread_mutex_unlock(&fec_a100.mtx);
      break;
    }
    job = fec_a100.job;
    skip = fec_a100.echo_skip;
    pthread_mutex_unlock(&fec_a100.mtx);

    unsigned long long dt = 0;
    if (!skip) {
      /* run the whole decode here: an empty pool makes every segment task
       * execute inline, so nothing of this decode leaves the A100 cluster */
      tpool_t inline_pool;
      memset(&inline_pool, 0, sizeof inline_pool);
      tpool_t *saved = job->threadPool;
      job->threadPool = &inline_pool;
      const unsigned long long t0 = fec_a100_now_us();
      if (fec_a100.fn)
        fec_a100.fn(job);
      dt = fec_a100_now_us() - t0;
      job->threadPool = saved;
    }

    pthread_mutex_lock(&fec_a100.mtx);
    if (!skip) {
      fec_a100.n_jobs++;
      fec_a100.sum_us += dt;
      if (dt > fec_a100.max_us)
        fec_a100.max_us = dt;
    }
    fec_a100.job = NULL;
    fec_a100.job_done = 1;
    pthread_cond_broadcast(&fec_a100.cnd);
    pthread_mutex_unlock(&fec_a100.mtx);
  }
  return NULL;
}


/*! \brief Start the workers on first use.  Returns 1 when the offload is active. */
static inline int fec_a100_init(nrLDPC_coding_decoder_t *fn)
{
  if (fec_a100.started)
    return fec_a100.nworkers > 0;
  fec_a100.started = 1;
  fec_a100.fn = fn;

  const char *e = getenv("OAI_FEC_A100");
  int n = e ? atoi(e) : 0;
  if (n <= 0) {
    fec_a100.nworkers = 0;
    return 0;
  }
  if (n > FEC_A100_MAXW)
    n = FEC_A100_MAXW;
  {
    const char *c = getenv("OAI_FEC_A100_CORE0");
    int c0 = (c && *c) ? atoi(c) : k3_fec_a100_core0_conf;
    if (c0 >= 8 && c0 <= 15)
      fec_a100.cpu0 = c0;
  }

  {
    fec_a100.echo = 0;
  }
  for (int i = 0; i < n; i++) {
    const int cpu = fec_a100.cpu0 + i;
    if (pthread_create(&fec_a100.th[i], NULL, fec_a100_worker, (void *)(long)cpu) != 0) {
      fprintf(stderr, "[fec-a100] ERROR: cannot create worker %d\n", i);
      break;
    }
    fec_a100.nworkers++;
  }
  fprintf(stderr,
          "[fec-a100] %d decode worker(s) on cpu%d..%d (%s)\n",
          fec_a100.nworkers,
          fec_a100.cpu0,
          fec_a100.cpu0 + fec_a100.nworkers - 1,
          fec_a100.nworkers ? "LDPC decode runs in the A100 cluster" : "disabled");
  return fec_a100.nworkers > 0;
}

/*! \brief Run one slot's decode on an A100 worker and wait for it. */
static inline int fec_a100_run(nrLDPC_slot_decoding_parameters_t *p)
{
  pthread_mutex_lock(&fec_a100.mtx);
  while (fec_a100.job != NULL) /* another submitter is in flight */
    pthread_cond_wait(&fec_a100.cnd, &fec_a100.mtx);
  fec_a100.echo_skip = 0;
  fec_a100.job = p;
  fec_a100.job_done = 0;
  pthread_cond_broadcast(&fec_a100.cnd);
  pthread_mutex_unlock(&fec_a100.mtx);

  /* ack-only round trips: same submit/ack machinery, no kernel inside */
  const int echo = fec_a100.echo;
  for (int i = 0; i < echo; i++) {
    pthread_mutex_lock(&fec_a100.mtx);
    while (fec_a100.job != NULL)
      pthread_cond_wait(&fec_a100.cnd, &fec_a100.mtx);
    fec_a100.echo_skip = 1;
    fec_a100.job = p;
    fec_a100.job_done = 0;
    pthread_cond_broadcast(&fec_a100.cnd);
    while (!fec_a100.job_done)
      pthread_cond_wait(&fec_a100.cnd, &fec_a100.mtx);
    fec_a100.echo_skip = 0;
    pthread_mutex_unlock(&fec_a100.mtx);
  }

  pthread_mutex_lock(&fec_a100.mtx);
  while (!fec_a100.job_done)
    pthread_cond_wait(&fec_a100.cnd, &fec_a100.mtx);
  pthread_mutex_unlock(&fec_a100.mtx);

  return 0;
}



#endif /* __riscv */
#endif /* __NR_FEC_A100_H__ */
