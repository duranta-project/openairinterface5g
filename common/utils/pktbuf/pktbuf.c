/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "pktbuf.h"
#include <pthread.h>
#include <stdalign.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#define HDR_SIZE 64 /* the pkt_t, padded so the storage starts on a cache line */
#define CACHE_MAX 32 /* packets per class in a thread cache, at most */
#define CACHE_SHARE 32 /* a thread cache holds at most 1/CACHE_SHARE of its class */
#define MAX_THREADS 256 /* threads using pktbuf at the same time */
#define MAX_POOLS 64

_Static_assert(sizeof(pkt_t) <= HDR_SIZE, "pkt_t must fit in front of the storage");

/* bounded MPMC ring of free packets, sequence-numbered slots */
typedef struct {
  _Atomic size_t seq;
  pkt_t *p;
} ring_cell_t;

typedef struct {
  ring_cell_t *cells;
  size_t mask;
  alignas(64) _Atomic size_t head; /* next push */
  alignas(64) _Atomic size_t tail; /* next pop */
} ring_t;

/* one thread's cache of one class; only that thread writes it */
typedef struct {
  alignas(64) uint32_t n;
  pkt_t *slot[CACHE_MAX];
  _Atomic uint64_t alloc;
  _Atomic uint64_t free;
  _Atomic uint64_t exhausted;
} tcache_t;

typedef struct {
  uint32_t size;
  uint32_t count;
  uint32_t cache_max; /* packets a thread cache holds before giving back */
  uint32_t batch; /* packets moved between a thread cache and the ring at once */
  size_t stride;
  uint8_t *mem;
  ring_t ring;
  _Atomic uint64_t in_use_max;
} pool_class_t;

struct pktbuf_pool_s {
  char name[32];
  int idx; /* in g_pools */
  int n_classes;
  pool_class_t cls[PKTBUF_MAX_CLASSES];
  tcache_t *tc; /* [MAX_THREADS][n_classes] */
};

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static pktbuf_pool_t *g_pools[MAX_POOLS];
static bool g_tid_used[MAX_THREADS];
static pthread_key_t g_key;
static pthread_once_t g_key_once = PTHREAD_ONCE_INIT;
static __thread int t_tid = -1;
static __thread pktbuf_copies_t t_copies;

static void ring_init(ring_t *r, uint32_t count)
{
  size_t cap = 1;
  while (cap < count)
    cap <<= 1;
  r->cells = calloc(cap, sizeof(*r->cells));
  AssertFatal(r->cells != NULL, "out of memory\n");
  for (size_t i = 0; i < cap; i++)
    atomic_init(&r->cells[i].seq, i);
  r->mask = cap - 1;
  atomic_init(&r->head, 0);
  atomic_init(&r->tail, 0);
}

static void ring_push(ring_t *r, pkt_t *p)
{
  size_t pos = atomic_load_explicit(&r->head, memory_order_relaxed);
  ring_cell_t *c;
  for (;;) {
    c = &r->cells[pos & r->mask];
    size_t seq = atomic_load_explicit(&c->seq, memory_order_acquire);
    intptr_t dif = (intptr_t)seq - (intptr_t)pos;
    if (dif == 0) {
      if (atomic_compare_exchange_weak_explicit(&r->head, &pos, pos + 1, memory_order_relaxed, memory_order_relaxed))
        break;
    } else {
      /* dif < 0: the pop of this slot one lap ago has not finished; the ring
       * holds every packet of its class, so it is never really full */
      pos = atomic_load_explicit(&r->head, memory_order_relaxed);
    }
  }
  c->p = p;
  atomic_store_explicit(&c->seq, pos + 1, memory_order_release);
}

static pkt_t *ring_pop(ring_t *r)
{
  size_t pos = atomic_load_explicit(&r->tail, memory_order_relaxed);
  ring_cell_t *c;
  for (;;) {
    c = &r->cells[pos & r->mask];
    size_t seq = atomic_load_explicit(&c->seq, memory_order_acquire);
    intptr_t dif = (intptr_t)seq - (intptr_t)(pos + 1);
    if (dif == 0) {
      if (atomic_compare_exchange_weak_explicit(&r->tail, &pos, pos + 1, memory_order_relaxed, memory_order_relaxed))
        break;
    } else if (dif < 0 && pos == atomic_load_explicit(&r->head, memory_order_relaxed)) {
      return NULL; /* empty; otherwise a push into this slot has not finished */
    } else {
      pos = atomic_load_explicit(&r->tail, memory_order_relaxed);
    }
  }
  pkt_t *p = c->p;
  atomic_store_explicit(&c->seq, pos + r->mask + 1, memory_order_release);
  return p;
}

static size_t ring_fill(ring_t *r)
{
  size_t head = atomic_load_explicit(&r->head, memory_order_relaxed);
  size_t tail = atomic_load_explicit(&r->tail, memory_order_relaxed);
  return head > tail ? head - tail : 0;
}

/* a counter only its thread writes: no locked add */
static inline void count(_Atomic uint64_t *c)
{
  atomic_store_explicit(c, atomic_load_explicit(c, memory_order_relaxed) + 1, memory_order_relaxed);
}

static inline tcache_t *tcache(pktbuf_pool_t *pool, int tid, int cls)
{
  return &pool->tc[tid * pool->n_classes + cls];
}

static void tcache_flush(pktbuf_pool_t *pool, int tid)
{
  for (int c = 0; c < pool->n_classes; c++) {
    tcache_t *tc = tcache(pool, tid, c);
    while (tc->n > 0)
      ring_push(&pool->cls[c].ring, tc->slot[--tc->n]);
  }
}

/* key destructor: give the exiting thread's caches back to the rings */
static void thread_exit(void *arg)
{
  int tid = (int)(intptr_t)arg - 1;
  pthread_mutex_lock(&g_lock);
  for (int i = 0; i < MAX_POOLS; i++)
    if (g_pools[i])
      tcache_flush(g_pools[i], tid);
  g_tid_used[tid] = false;
  pthread_mutex_unlock(&g_lock);
  t_tid = -1;
}

static void make_key(void)
{
  int ret = pthread_key_create(&g_key, thread_exit);
  AssertFatal(ret == 0, "pthread_key_create() failed\n");
}

static int thread_id(void)
{
  if (t_tid >= 0)
    return t_tid;
  pthread_once(&g_key_once, make_key);
  pthread_mutex_lock(&g_lock);
  int tid = 0;
  while (tid < MAX_THREADS && g_tid_used[tid])
    tid++;
  AssertFatal(tid < MAX_THREADS, "more than %d threads use pktbuf\n", MAX_THREADS);
  g_tid_used[tid] = true;
  pthread_mutex_unlock(&g_lock);
  pthread_setspecific(g_key, (void *)(intptr_t)(tid + 1));
  t_tid = tid;
  return tid;
}

pktbuf_pool_t *pktbuf_pool_create(const char *name, const pktbuf_class_cfg_t *classes, int n_classes)
{
  pktbuf_pool_t *pool = calloc(1, sizeof(*pool));
  AssertFatal(pool != NULL, "out of memory\n");
  strncpy(pool->name, name, sizeof(pool->name) - 1);

  int64_t prev = -1;
  for (int i = 0; i < n_classes; i++) {
    const pktbuf_class_cfg_t *cfg = &classes[i];
    AssertFatal(cfg->size > prev, "pktbuf pool %s: class sizes must ascend\n", name);
    prev = cfg->size;
    if (cfg->count == 0)
      continue;
    AssertFatal(pool->n_classes < PKTBUF_MAX_CLASSES, "pktbuf pool %s: more than %d classes\n", name, PKTBUF_MAX_CLASSES);
    pool_class_t *c = &pool->cls[pool->n_classes];
    c->size = cfg->size;
    c->count = cfg->count;
    /* a thread that only frees must not keep a small class to itself */
    c->cache_max = cfg->count / CACHE_SHARE < CACHE_MAX ? cfg->count / CACHE_SHARE : CACHE_MAX;
    c->batch = c->cache_max > 1 ? c->cache_max / 2 : 1;
    c->stride = HDR_SIZE + ((cfg->size + 63) & ~63u);
    c->mem = aligned_alloc(64, c->stride * cfg->count);
    AssertFatal(c->mem != NULL, "pktbuf pool %s: cannot allocate %u x %zu B\n", name, cfg->count, c->stride);
    ring_init(&c->ring, cfg->count);
    for (uint32_t k = 0; k < cfg->count; k++) {
      pkt_t *p = (pkt_t *)(c->mem + k * c->stride);
      *p = (pkt_t){
          .buf = (uint8_t *)p + HDR_SIZE,
          .size = cfg->size,
          .cls = pool->n_classes,
          .pool = pool,
      };
      p->data = p->buf;
      ring_push(&c->ring, p);
    }
    pool->n_classes++;
  }

  size_t tc_size = sizeof(tcache_t) * MAX_THREADS * (pool->n_classes ? pool->n_classes : 1);
  pool->tc = aligned_alloc(64, tc_size);
  AssertFatal(pool->tc != NULL, "out of memory\n");
  memset(pool->tc, 0, tc_size);

  pthread_mutex_lock(&g_lock);
  int i = 0;
  while (i < MAX_POOLS && g_pools[i])
    i++;
  AssertFatal(i < MAX_POOLS, "more than %d pktbuf pools\n", MAX_POOLS);
  g_pools[i] = pool;
  pool->idx = i;
  pthread_mutex_unlock(&g_lock);
  return pool;
}

void pktbuf_pool_destroy(pktbuf_pool_t *pool)
{
  if (!pool)
    return;
  pthread_mutex_lock(&g_lock);
  g_pools[pool->idx] = NULL;
  pthread_mutex_unlock(&g_lock);
  for (int tid = 0; tid < MAX_THREADS; tid++)
    tcache_flush(pool, tid);
  for (int i = 0; i < pool->n_classes; i++) {
    pool_class_t *c = &pool->cls[i];
    size_t back = ring_fill(&c->ring);
    AssertFatal(back == c->count,
                "pktbuf pool %s: %zu of %u packets of %u B not freed\n",
                pool->name,
                c->count - back,
                c->count,
                c->size);
    free(c->ring.cells);
    free(c->mem);
  }
  free(pool->tc);
  free(pool);
}

static bool refill(pool_class_t *c, tcache_t *tc)
{
  while (tc->n < c->batch) {
    pkt_t *p = ring_pop(&c->ring);
    if (!p)
      break;
    tc->slot[tc->n++] = p;
  }
  uint64_t out = c->count - ring_fill(&c->ring);
  uint64_t max = atomic_load_explicit(&c->in_use_max, memory_order_relaxed);
  while (out > max && !atomic_compare_exchange_weak_explicit(&c->in_use_max, &max, out, memory_order_relaxed, memory_order_relaxed))
    ;
  return tc->n > 0;
}

pkt_t *pkt_alloc(pktbuf_pool_t *pool, uint32_t headroom, uint32_t len)
{
  uint64_t need = (uint64_t)headroom + len + PKTBUF_TAILROOM;
  int cls = 0;
  while (cls < pool->n_classes && pool->cls[cls].size < need)
    cls++;
  if (cls == pool->n_classes)
    return NULL;

  tcache_t *tc = tcache(pool, thread_id(), cls);
  if (tc->n == 0 && !refill(&pool->cls[cls], tc)) {
    count(&tc->exhausted);
    return NULL;
  }
  pkt_t *p = tc->slot[--tc->n];
  count(&tc->alloc);
  p->data = p->buf + headroom;
  p->len = len;
  p->next = NULL;
  p->refs = 1;
  return p;
}

static void put(pkt_t *p)
{
  pktbuf_pool_t *pool = p->pool;
  pool_class_t *c = &pool->cls[p->cls];
  tcache_t *tc = tcache(pool, thread_id(), p->cls);
  count(&tc->free);
  if (c->cache_max == 0) {
    ring_push(&c->ring, p);
    return;
  }
  if (tc->n == c->cache_max) {
    for (uint32_t i = 0; i < c->batch; i++)
      ring_push(&c->ring, tc->slot[--tc->n]);
  }
  tc->slot[tc->n++] = p;
}

void pkt_free(pkt_t *p)
{
  if (!p || pkt_is_borrowed(p))
    return;
  pkt_t *owner = p->parent ? p->parent : p;
  if (p != owner)
    put(p);
  /* refs == 1: nobody else holds the storage and nobody can take it any more */
  if (__atomic_load_n(&owner->refs, __ATOMIC_ACQUIRE) != 1 && __atomic_sub_fetch(&owner->refs, 1, __ATOMIC_ACQ_REL) != 0)
    return;
  put(owner);
}

pkt_t *pkt_cut(pkt_t *p, uint32_t off, uint32_t len)
{
  DevAssert(!pkt_is_borrowed(p));
  if ((uint64_t)off + len > p->len)
    return NULL;
  pktbuf_pool_t *pool = p->pool;
  if (pool->n_classes == 0 || pool->cls[0].size != 0)
    return NULL;
  tcache_t *tc = tcache(pool, thread_id(), 0);
  if (tc->n == 0 && !refill(&pool->cls[0], tc)) {
    count(&tc->exhausted);
    return NULL;
  }
  pkt_t *piece = tc->slot[--tc->n];
  count(&tc->alloc);
  pkt_t *owner = p->parent ? p->parent : p;
  __atomic_add_fetch(&owner->refs, 1, __ATOMIC_RELAXED);
  piece->buf = piece->data = p->data + off;
  piece->size = piece->len = len;
  piece->next = NULL;
  piece->parent = owner;
  return piece;
}

pkt_t *pkt_copy_in(pktbuf_pool_t *pool, uint32_t headroom, const void *src, uint32_t len)
{
  pkt_t *p = pkt_alloc(pool, headroom, len);
  if (!p)
    return NULL;
  memcpy(p->data, src, len);
#ifdef PKTBUF_COPY_COUNT
  t_copies.calls++;
  t_copies.bytes += len;
#endif
  return p;
}

pkt_t *pkt_keep(pktbuf_pool_t *pool, pkt_t *p)
{
  if (!pkt_is_borrowed(p))
    return p;
  return pkt_copy_in(pool, PKTBUF_HEADROOM, pkt_data(p), pkt_len(p));
}

pktbuf_copies_t pktbuf_copies(void)
{
  return t_copies;
}

int pktbuf_pool_classes(const pktbuf_pool_t *pool)
{
  return pool->n_classes;
}

bool pktbuf_pool_low(const pktbuf_pool_t *pool, int reserve_shift)
{
  for (int i = 0; i < pool->n_classes; i++) {
    const pool_class_t *c = &pool->cls[i];
    size_t head = atomic_load_explicit(&c->ring.head, memory_order_relaxed);
    size_t tail = atomic_load_explicit(&c->ring.tail, memory_order_relaxed);
    size_t free = head > tail ? head - tail : 0;
    if (free < c->count >> reserve_shift)
      return true;
  }
  return false;
}

void pktbuf_pool_stats(const pktbuf_pool_t *pool, int cls, pktbuf_stats_t *out)
{
  DevAssert(cls >= 0 && cls < pool->n_classes);
  const pool_class_t *c = &pool->cls[cls];
  *out = (pktbuf_stats_t){.size = c->size, .count = c->count};
  for (int tid = 0; tid < MAX_THREADS; tid++) {
    tcache_t *tc = &pool->tc[tid * pool->n_classes + cls];
    out->alloc += atomic_load_explicit(&tc->alloc, memory_order_relaxed);
    out->free += atomic_load_explicit(&tc->free, memory_order_relaxed);
    out->exhausted += atomic_load_explicit(&tc->exhausted, memory_order_relaxed);
  }
  out->in_use = out->alloc > out->free ? out->alloc - out->free : 0;
  out->in_use_max = atomic_load_explicit(&c->in_use_max, memory_order_relaxed);
}
