/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#define _GNU_SOURCE
#include <sys/stat.h>
#include <fcntl.h>
#include <string.h>
#include <ctype.h>
#include "thread-pool.h"
#include "bounded_notified_fifo.h"
#include <sys/sysinfo.h>
/* ==== [pool-qw] per-task-type queueing probe ====
 * For every task type (keyed by the task function pointer, named through the
 * `tag` field of task_t) this measures, per ~2 s window:
 *    n         number of tasks of that type that ran
 *    avg_wait  enqueue -> worker picks it up   (the queueing delay)
 *    max_wait  worst queueing delay            (what breaks a 500 us slot)
 *    avg_svc   service time inside the worker  (the work itself)
 *    max_svc   worst service time
 * plus one line per pool with total service time -> the pool's busy fraction.
 * "busy" is what tells you whether a direction is oversubscribed; "wait" is
 * what tells you whether *the other direction* is stealing the workers.
 *
 * Cost: 1 clock_gettime on push and 2 on the worker per task (~75 ns total).
 * OAI_POOLQ=0 disables, OAI_POOLQ_MINN=<n> hides rare task types (default 20).
 * ========================================================================= */
#include <stdio.h>
#include <time.h>
#include <pthread.h>
#include <string.h>

#define TPQ_NPOOL 8
#define TPQ_NTAG 12

typedef struct {
  const void *pool;
  const void *func;
  const char *name;
  unsigned long long n, sum_wait, mx_wait, sum_svc, mx_svc;
} tpq_tag_t;

typedef struct {
  const void *pool;
  unsigned long long n, sum_svc, sum_wait, mx_wait;
  unsigned long long last_us;
  int len_thr;
} tpq_pool_t;

static tpq_tag_t tpq_tags[TPQ_NPOOL * TPQ_NTAG];
static tpq_pool_t tpq_pools[TPQ_NPOOL];
static pthread_mutex_t tpq_mtx = PTHREAD_MUTEX_INITIALIZER;
static int tpq_enable = -1;
static unsigned long long tpq_minn;

static inline unsigned long long tpq_now(void)
{
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (unsigned long long)ts.tv_sec * 1000000ULL + (unsigned long long)ts.tv_nsec / 1000ULL;
}

static void tpq_init_once(void)
{
  if (tpq_enable >= 0)
    return;
  tpq_enable = 0; /* the per-pool queue statistics are gone */
  tpq_minn = 20ULL;
}

static tpq_pool_t *tpq_pool_slot(const void *p, int len_thr)
{
  int i, free_i = -1;
  for (i = 0; i < TPQ_NPOOL; i++)
    if (tpq_pools[i].pool == p)
      return &tpq_pools[i];
  for (i = 0; i < TPQ_NPOOL; i++)
    if (tpq_pools[i].pool == NULL) { free_i = i; break; }
  if (free_i < 0)
    return NULL;
  pthread_mutex_lock(&tpq_mtx);
  tpq_pools[free_i].pool = p;
  tpq_pools[free_i].len_thr = len_thr;
  tpq_pools[free_i].last_us = tpq_now();
  pthread_mutex_unlock(&tpq_mtx);
  return &tpq_pools[free_i];
}

static tpq_tag_t *tpq_tag_slot(const void *p, const void *func, const char *name)
{
  int i, free_i = -1;
  for (i = 0; i < TPQ_NPOOL * TPQ_NTAG; i++) {
    if (tpq_tags[i].pool == p && tpq_tags[i].func == func)
      return &tpq_tags[i];
  }
  for (i = 0; i < TPQ_NPOOL * TPQ_NTAG; i++)
    if (tpq_tags[i].func == NULL) { free_i = i; break; }
  if (free_i < 0)
    return NULL;
  pthread_mutex_lock(&tpq_mtx);
  tpq_tags[free_i].pool = p;
  tpq_tags[free_i].func = func;
  tpq_tags[free_i].name = name ? name : "?";
  pthread_mutex_unlock(&tpq_mtx);
  return &tpq_tags[free_i];
}

/* enqueue side: remember the timestamp + name, and print the window on expiry */
static void tpq_push(const void *p, task_t *t, int len_thr)
{
  tpq_init_once();
  if (!tpq_enable)
    return;
  tpq_tag_slot(p, (const void *)t->func, t->tag);
  t->enq_us = tpq_now();

  tpq_pool_t *ps = tpq_pool_slot(p, len_thr);
  if (ps == NULL)
    return;
  const unsigned long long now = tpq_now();
  if (now - ps->last_us < 2000000ULL)
    return;
  const unsigned long long win = now - ps->last_us;
  ps->last_us = now;

  /* pool line: busy fraction = service time / (window * workers) */
  unsigned long long pn = ps->n, psvc = ps->sum_svc, pwait = ps->sum_wait, pmx = ps->mx_wait;
  ps->n = ps->sum_svc = ps->sum_wait = ps->mx_wait = 0;
  if (pn)
    printf("[pool-qw] pool=%p workers=%d n=%llu avg_wait=%llu us max_wait=%llu us "
           "busy=%llu%% (svc %llu us / window)\n",
           p, len_thr, pn, pwait / pn, pmx,
           len_thr ? psvc * 100ULL / (win * (unsigned long long)len_thr) : 0ULL, psvc);
  /* per task type */
  for (int i = 0; i < TPQ_NPOOL * TPQ_NTAG; i++) {
    tpq_tag_t *tg = &tpq_tags[i];
    if (tg->func == NULL || tg->pool != p)
      continue;
    const unsigned long long n = tg->n;
    if (n == 0)
      continue;
    const unsigned long long w = n ? tg->sum_wait / n : 0, sv = n ? tg->sum_svc / n : 0;
    const unsigned long long mw = tg->mx_wait, ms = tg->mx_svc;
    tg->n = tg->sum_wait = tg->mx_wait = tg->sum_svc = tg->mx_svc = 0;
    if (n < tpq_minn)
      continue;
    printf("[pool-qw]   %-9s n=%-6llu wait %3llu/%4llu us  svc %4llu/%5llu us  "
           "share=%llu%%\n",
           tg->name, n, w, mw, sv, ms, psvc ? sv * n * 100ULL / psvc : 0ULL);
  }
  fflush(stdout);
}

/* worker side: account one finished task */
static void tpq_done(const void *p, const void *func, unsigned long long enq_us, unsigned long long svc_us)
{
  if (!tpq_enable)
    return;
  tpq_tag_t *tg = tpq_tag_slot(p, func, NULL);
  if (tg != NULL) {
    __atomic_fetch_add(&tg->n, 1, __ATOMIC_RELAXED);
    tg->sum_svc += svc_us;
    if (svc_us > tg->mx_svc)
      tg->mx_svc = svc_us;
    if (enq_us) {
      const unsigned long long now = tpq_now();
      if (now >= enq_us) {
        const unsigned long long w = now - enq_us - svc_us;
        tg->sum_wait += w;
        if (w > tg->mx_wait)
          tg->mx_wait = w;
      }
    }
  }
  tpq_pool_t *ps = tpq_pool_slot(p, 0);
  if (ps != NULL) {
    __atomic_fetch_add(&ps->n, 1, __ATOMIC_RELAXED);
    ps->sum_svc += svc_us;
    if (enq_us) {
      const unsigned long long now = tpq_now();
      if (now >= enq_us) {
        const unsigned long long w = now - enq_us - svc_us;
        ps->sum_wait += w;
        if (w > ps->mx_wait)
          ps->mx_wait = w;
      }
    }
  }
}

typedef struct {
  tpool_t* tpool;
  int idx;
} task_thread_args_t;

void pushTpool(tpool_t* tpool, task_t task)
{
  DevAssert(tpool != NULL);
  tpq_push((const void *)tpool, &task, (int)tpool->len_thr); /* [pool-qw] */
  if (tpool->len_thr == 0) {
    task.func(task.args);
    return;
  }

  size_t const index = tpool->index++;
  size_t const len_thr = tpool->len_thr;

  not_q_t* q_arr = (not_q_t*)tpool->q_arr;

  for (size_t i = 0; i < len_thr; ++i) {
    if (try_push_not_q(&q_arr[(i + index) % len_thr], task)) {
      return;
    }
  }

  push_not_q(&q_arr[index % len_thr], task);
}

void pushTpool_tag(tpool_t* tpool, task_t task, const char *tag)
{
  task.tag = tag;
  pushTpool(tpool, task);
}

/* [tpool-widx] Push to a FIXED worker.  The worker's own queue is used, so the task can
 * only run on that worker's core.  tpool->index is incremented exactly like pushTpool()
 * does, so waitTpool/pollTpool bookkeeping stays consistent. */
void pushTpool_worker(tpool_t* tpool, task_t task, int widx)
{
  DevAssert(tpool != NULL);
  tpq_push((const void *)tpool, &task, (int)tpool->len_thr); /* [pool-qw] */
  if (tpool->len_thr == 0) {
    task.func(task.args);
    return;
  }

  size_t const index = tpool->index++;
  size_t const len_thr = tpool->len_thr;

  not_q_t* q_arr = (not_q_t*)tpool->q_arr;

  int w = (widx >= 0 && (size_t)widx < len_thr) ? widx : (int)(index % len_thr);
  if (try_push_not_q(&q_arr[w], task)) {
    return;
  }
  push_not_q(&q_arr[w], task);
}

void pushTpool_worker_tag(tpool_t* tpool, task_t task, const char *tag, int widx)
{
  task.tag = tag;
  pushTpool_worker(tpool, task, widx);
}

/* [tpool-grp] Spread the task over workers [first, first+count) of the pool. */
void pushTpool_worker_grp(tpool_t* tpool, task_t task, const char *tag, int first, int count)
{
  DevAssert(tpool != NULL);
  task.tag = tag;
  tpq_push((const void *)tpool, &task, (int)tpool->len_thr); /* [pool-qw] */
  if (tpool->len_thr == 0) {
    task.func(task.args);
    return;
  }

  size_t const index = tpool->index++;
  size_t const len_thr = tpool->len_thr;

  not_q_t* q_arr = (not_q_t*)tpool->q_arr;

  if (count < 1)
    count = 1;
  if (first < 0 || (size_t)first >= len_thr)
    first = 0;
  if ((size_t)(first + count) > len_thr)
    count = (int)len_thr - first;
  if (count < 1)
    count = 1;

  int w = first + (int)(index % (size_t)count);
  if (try_push_not_q(&q_arr[w], task)) {
    return;
  }
  push_not_q(&q_arr[w], task);
}

// Same as above, but avoid certain tpool workers based on the mask
void pushTpool_mask(tpool_t* tpool, task_t task, uint64_t mask)
{
  DevAssert(tpool != NULL);
  tpq_push((const void *)tpool, &task, (int)tpool->len_thr); /* [pool-qw] */
  if (tpool->len_thr == 0) {
    task.func(task.args);
    return;
  }

  size_t index = tpool->index++;
  size_t const len_thr = tpool->len_thr;

  not_q_t* q_arr = (not_q_t*)tpool->q_arr;

  for (size_t i = 0; i < len_thr; ++i) {
    int index = (i + tpool->index) % len_thr;
    if ((1UL << index) & mask)
      continue;
    if (try_push_not_q(&q_arr[index], task)) {
      return;
    }
  }

  while ((1ULL << (index % len_thr)) & mask)
    index++;
  push_not_q(&q_arr[index % len_thr], task);
}

__thread int tpool_worker_index = -1;
int get_tpool_worker_index(void)
{
  return tpool_worker_index;
}

#if defined(__riscv)
/* [pool-spin] rdtime is the 24 MHz arch timer on this board. */
static inline unsigned long long tpool_rdtime(void)
{
  unsigned long long t;
  __asm__ volatile("rdtime %0" : "=r"(t));
  return t;
}

static unsigned long long tpool_spin_ticks(void)
{
  static unsigned long long ticks = ~0ULL;
  if (ticks == ~0ULL) {
    ticks = 0ULL;
  }
  return ticks;
}
#endif

static void* worker_thread(void* arg)
{
  DevAssert(arg != NULL);

  task_thread_args_t* args = (task_thread_args_t*)arg;
  int const idx = args->idx;
  tpool_worker_index = idx;
  tpool_t* tpool = args->tpool;

  uint32_t const len = tpool->len_thr;
  uint32_t const num_it = 2 * (tpool->len_thr + idx);

  not_q_t* q_arr = (not_q_t*)tpool->q_arr;

  init_not_q(&q_arr[idx], idx);
  // Synchronize all threads
  pthread_barrier_wait(&tpool->barrier);

  for (;;) {
    ret_try_t ret = {.success = false};

    for (uint32_t i = idx; i < num_it; ++i) {
      ret = try_pop_not_q(&q_arr[i % len]);
      if (ret.success == true)
        break;
    }

    if (ret.success == false) {
#if defined(__riscv)
      const unsigned long long spin = tpool_spin_ticks();
      if (spin) {
        const unsigned long long until = tpool_rdtime() + spin;
        while ((long long)(until - tpool_rdtime()) > 0) {
          for (uint32_t i = idx; i < num_it; ++i) {
            ret = try_pop_not_q(&q_arr[i % len]);
            if (ret.success == true)
              break;
          }
          if (ret.success == true)
            break;
        }
      }
#endif
      if (ret.success == false) {
        if (pop_not_q(&q_arr[idx], &ret) == false)
          break;
      }
    }

    if (ret.t.func == NULL && ret.t.args == NULL) {
      tpool->dead_mask |= 1ULL << idx;
      if (__builtin_popcountll(tpool->dead_mask) == tpool->len_thr)
        break;
      pushTpool_mask(tpool, (task_t){.args = NULL, .func = NULL}, tpool->dead_mask);
      break;
    }
    {
      const unsigned long long qw_t0 = tpq_now(); /* [pool-qw] */
      ret.t.func(ret.t.args);
      tpq_done((const void *)tpool, (const void *)ret.t.func, ret.t.enq_us, tpq_now() - qw_t0);
    }
  }

  free(args);
  return NULL;
}

void initNamedTpool(char* params, tpool_t* tpool, bool performanceMeas, char* name)
{
  (void)performanceMeas;

  DevAssert(tpool != NULL);
  memset(tpool, 0, sizeof(*tpool));

  char* tname = (name == NULL ? "Tpool" : name);
  char *saveptr, *curptr;
  char* parms_cpy = strdup(params);
  curptr = strtok_r(parms_cpy, ",", &saveptr);
  int core_id[128] = {0};
  int num_workers = 0;
  while (curptr != NULL) {
    int c = toupper(curptr[0]);

    switch (c) {
      case 'N':
        break;

      default:
        core_id[num_workers++] = atoi(curptr);
    }

    curptr = strtok_r(NULL, ",", &saveptr);
  }
  free(parms_cpy);

  if (num_workers) {
    tpool->q_arr = calloc(num_workers, sizeof(not_q_t));
    AssertFatal(tpool->q_arr != NULL, "Memory exhausted");

    tpool->t_arr = calloc(num_workers, sizeof(pthread_t));
    AssertFatal(tpool->t_arr != NULL, "Memory exhausted");
  }
  tpool->len_thr = num_workers;

  tpool->index = 0;

  const pthread_barrierattr_t* barrier_attr = NULL;
  int rc = pthread_barrier_init(&tpool->barrier, barrier_attr, num_workers + 1);
  DevAssert(rc == 0);

  for (size_t i = 0; i < num_workers; ++i) {
    task_thread_args_t* args = malloc(sizeof(task_thread_args_t));
    AssertFatal(args != NULL, "Memory exhausted");
    args->idx = i;
    args->tpool = tpool;
    char name[64];
    sprintf(name, "%s%ld_%d", tname, i, core_id[i]);
    threadCreate(&tpool->t_arr[i], worker_thread, args, name, core_id[i], OAI_PRIORITY_RT_MAX);
  }

  // Syncronize thread pool threads. All the threads started
  pthread_barrier_wait(&tpool->barrier);
}

void initFloatingCoresTpool(int nbThreads, tpool_t* pool, bool performanceMeas, char* name)
{
  char threads[1024] = "n";
  if (nbThreads) {
    strcpy(threads, "-1");
    for (int i = 1; i < nbThreads; i++)
      strncat(threads, ",-1", sizeof(threads) - 1);
  }
  threads[sizeof(threads) - 1] = 0;
  initNamedTpool(threads, pool, performanceMeas, name);
}


void abortTpool(tpool_t* tpool)
{
  if (tpool->len_thr > 0) {
    not_q_t* q_arr = (not_q_t*)tpool->q_arr;

    pushTpool(tpool, (task_t){.args = NULL, .func = NULL});

    for (uint32_t i = 0; i < tpool->len_thr; ++i) {
      int rc = pthread_join(tpool->t_arr[i], NULL);
      DevAssert(rc == 0);
    }

    for (uint32_t i = 0; i < tpool->len_thr; ++i) {
      free_not_q(&q_arr[i]);
    }

    free(tpool->q_arr);
    free(tpool->t_arr);
  }

  int rc = pthread_barrier_destroy(&tpool->barrier);
  DevAssert(rc == 0);
}
