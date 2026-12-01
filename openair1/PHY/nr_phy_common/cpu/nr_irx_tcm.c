/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/* Inner-RX offload module (nr_inner_rx_offload.h, --loader.inner_rx.shlibversion _tcm) running the CPU receivers on
 * pinned worker threads, each owning a fixed RE range of every symbol, with its working set in the core-local memory
 * of its core (core_mem.h: the TCM of a K3 A100 core; malloc elsewhere). A worker gathers its REs of each symbol and
 * their channel estimates into that memory (the estimates of the symbols without RE map stay there across the symbols
 * that share them), then runs nr_channel_compensation / nr_inner_rx on its range and writes the layer-demapped,
 * descrambled LLRs into its slice of the codeword. The receivers being per RE, the result is the CPU path's.
 *
 * Environment: NR_IRX_TCM_CORES worker cores ("8-15" or "8,9,10"; default the A100 cores 8-15 of a K3, else the
 * first four cores of the process), NR_IRX_TCM_MEM=0 malloc'd buffers even where core-local memory exists,
 * NR_IRX_TCM_SPIN_US workers spin that long for the next run before blocking, NR_IRX_TCM_HIRES=1 the fp32 256QAM
 * L-best metric (pusch_mimo_hires).
 */

#define _GNU_SOURCE
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
#include "nr_inner_rx_offload.h"
#include "nr_channel_compensation.h"
#include "nr_mimo_rx.h"
#ifdef __riscv_vector
#include <riscv_vector.h>
#endif

// core_mem.h, from the executable's thread pool when it has it (weak: else no core-local memory)
size_t core_mem_claim(void) __attribute__((weak));
void *core_mem_get(size_t *size) __attribute__((weak));

#define MAX_WORKERS 16
#define MIN_RE_PER_WORKER 128 // above the FP16 receivers' lane count (64), so a range takes the whole symbol's path

typedef struct {
  c16_t *rx; // [nb_rx][B]
  c16_t *ch; // estimates of the symbols without map, kept: [2][nb_rx][B]
  c16_t *chm; // gathered through the RE map: [2][nb_rx][B]
  c16_t *comp, *maga, *magb, *magc; // [2][B]
  c16_t *rho; // [2][2][B]
  int16_t *scr; // [B * 16]
  int16_t *scratch; // [2][B * 8]
  uint32_t *bits; // [B / 2 + 2]
  // channel window held in ch
  const c16_t *ch_src;
  uint32_t ch_i0, ch_n;
} wbuf_t;

typedef struct {
  pthread_t th;
  int core, idx;
  wbuf_t b;
  bool tcm;
} worker_t;

struct nr_irx_ctx {
  c16_t *rx, *ch;
  uint16_t *map;
  uint32_t *scr;
  bool busy;
};

static struct {
  nr_irx_ctx_t *ctx;
  int n;
  int max_nb_rx;
  uint32_t stride; // staging row
  size_t rx_sz, ch_sz, scr_sz;
  uint32_t B; // worker row
  worker_t w[MAX_WORKERS];
  int nw;
  int spin_us;
  bool use_mem, hires;
  int fuse_env;
  // the run
  const nr_irx_sym_t *sym;
  int nsym;
  nr_irx_params_t p;
  int lbest;
  atomic_uint gen;
  atomic_int done, ready;
  atomic_bool stop;
} g;
static pthread_mutex_t ctx_lock = PTHREAD_MUTEX_INITIALIZER, run_lock = PTHREAD_MUTEX_INITIALIZER,
                       wake_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t wake; // initialized in nr_irx_init

static inline uint32_t ceil16(uint32_t n)
{
  return (n + 15) & ~15u;
}

// parts of a symbol of L REs, and the first RE of part w (multiple of 8 for the bit-mask loads of the descrambling)
static inline int nparts(uint32_t L)
{
  const int p = L / MIN_RE_PER_WORKER;
  return p < 1 ? 1 : p > g.nw ? g.nw : p;
}

static inline uint32_t part_start(uint32_t L, int P, int w)
{
  return w >= P ? L : ((uint32_t)((uint64_t)L * w / P)) & ~7u;
}

static size_t wbuf_bytes(int nb_rx, uint32_t B)
{
  return sizeof(c16_t) * B * (nb_rx + 4 * nb_rx + 2 * 4 + 4) + sizeof(int16_t) * B * (16 + 16) + sizeof(uint32_t) * (B / 2 + 2)
         + 16 * 64;
}

static void wbuf_carve(wbuf_t *b, uint8_t *m, int nb_rx, uint32_t B)
{
#define TAKE(p, n)                                         \
  do {                                                     \
    m = (uint8_t *)(((uintptr_t)m + 63) & ~(uintptr_t)63); \
    p = (void *)m;                                         \
    m += (n);                                              \
  } while (0)
  TAKE(b->rx, sizeof(c16_t) * nb_rx * B);
  TAKE(b->ch, sizeof(c16_t) * 2 * nb_rx * B);
  TAKE(b->chm, sizeof(c16_t) * 2 * nb_rx * B);
  TAKE(b->comp, sizeof(c16_t) * 2 * B);
  TAKE(b->maga, sizeof(c16_t) * 2 * B);
  TAKE(b->magb, sizeof(c16_t) * 2 * B);
  TAKE(b->magc, sizeof(c16_t) * 2 * B);
  TAKE(b->rho, sizeof(c16_t) * 4 * B);
  TAKE(b->scr, sizeof(int16_t) * 16 * B);
  TAKE(b->scratch, sizeof(int16_t) * 16 * B);
  TAKE(b->bits, sizeof(uint32_t) * (B / 2 + 2));
#undef TAKE
  b->ch_src = NULL;
}

// n descrambling bits of the packed sequence w from bit `bit` as +-1 (bit set: -1)
static void expand_scramble(const uint32_t *w, uint32_t bit, uint32_t n, uint32_t *tmp, int16_t *out)
{
  const uint32_t nw = (n + 31) / 32, q = bit >> 5, r = bit & 31;
  for (uint32_t i = 0; i < nw; i++)
    tmp[i] = r ? (w[q + i] >> r) | (w[q + i + 1] << (32 - r)) : w[q + i];
#ifdef __riscv_vector
  const uint8_t *bits = (const uint8_t *)tmp;
  for (uint32_t i = 0; i < n;) {
    const size_t vl = __riscv_vsetvl_e16m1(n - i);
    const vbool16_t m = __riscv_vlm_v_b16(bits + i / 8, vl);
    const vint16m1_t ones = __riscv_vmv_v_x_i16m1(1, vl);
    __riscv_vse16_v_i16m1(out + i, __riscv_vneg_v_i16m1_mu(m, ones, ones, vl), vl);
    i += vl;
  }
#else
  for (uint32_t i = 0; i < n; i++)
    out[i] = (tmp[i >> 5] >> (i & 31)) & 1 ? -1 : 1;
#endif
}

// the worker's range of one symbol
static void run_range(wbuf_t *b, const nr_irx_sym_t *s, uint32_t i0, uint32_t n)
{
  const nr_irx_params_t *p = &g.p;
  const int nl = p->nb_layers, nb_rx = p->nb_rx, qm = p->mod_order;
  const uint32_t B = g.B, nb = ceil16(n);
  const uint16_t *map = s->re_map ? s->re_map + i0 : NULL;
  // rows of nb (the kernels' row length)
  for (int a = 0; a < nb_rx; a++) {
    c16_t *d = b->rx + (size_t)a * nb;
    if (s->rx_ant[0]) {
      const c16_t *src = s->rx_ant[a];
      if (map)
        for (uint32_t i = 0; i < n; i++)
          d[i] = src[map[i]];
      else
        memcpy(d, src + i0, sizeof(*d) * n);
    } else {
      memcpy(d, s->rxF + (size_t)a * s->stride + i0, sizeof(*d) * n);
    }
    memset(d + n, 0, sizeof(*d) * (nb - n));
  }
  c16_t *ch;
  if (map) {
    ch = b->chm;
    for (int r = 0; r < nl * nb_rx; r++) {
      const c16_t *src = s->chF + (size_t)r * s->ch_stride;
      c16_t *d = ch + (size_t)r * nb;
      for (uint32_t i = 0; i < n; i++)
        d[i] = src[map[i]];
      memset(d + n, 0, sizeof(*d) * (nb - n));
    }
  } else {
    ch = b->ch;
    if (b->ch_src != s->chF || b->ch_i0 != i0 || b->ch_n != n) {
      for (int r = 0; r < nl * nb_rx; r++) {
        c16_t *d = ch + (size_t)r * nb;
        memcpy(d, s->chF + (size_t)r * s->ch_stride + i0, sizeof(*d) * n);
        memset(d + n, 0, sizeof(*d) * (nb - n));
      }
      b->ch_src = s->chF;
      b->ch_i0 = i0;
      b->ch_n = n;
    }
  }
  const uint32_t bpr = nl * qm;
  const int16_t *scr = NULL;
  if (s->scramble) {
    expand_scramble(s->scramble, s->scramble_offset + i0 * bpr, n * bpr, b->bits, b->scr);
    scr = b->scr;
  }
  // the CPU path's choices (inner_rx() of nr_ulsch_demodulation.c), on the whole symbol's length
  const bool fuse1 = g.fuse_env && nl == 1;
  const bool fuse2 = nl == 2 && nr_inner_rx_2layer_fused(g.fuse_env, qm, s->length, g.lbest);
  c16_t *comp[2], *ma[2], *mb[2], *mc[2];
  int16_t *scratch[2];
  for (int l = 0; l < 2; l++) {
    comp[l] = b->comp + (size_t)l * B;
    ma[l] = b->maga + (size_t)l * B;
    mb[l] = b->magb + (size_t)l * B;
    mc[l] = b->magc + (size_t)l * B;
    scratch[l] = b->scratch + (size_t)l * B * 8;
  }
  c16_t(*rho)[2][B] = (c16_t(*)[2][B])b->rho;
  if (!fuse1 && !fuse2)
    nr_channel_compensation(nb,
                            B,
                            nb_rx,
                            nl,
                            (c16_t(*)[nb])b->rx,
                            (c16_t(*)[nb_rx][nb])ch,
                            (c16_t(*)[B])b->maga,
                            (c16_t(*)[B])b->magb,
                            (c16_t(*)[B])b->magc,
                            comp,
                            nl > 1 ? (c16_t(*)[nl][B])b->rho : NULL,
                            s->cpe,
                            (const uint8_t[]){qm, qm},
                            0,
                            p->output_shift);
  nr_inner_rx(n,
              nb,
              nb_rx,
              nl,
              qm,
              (c16_t(*)[nb])b->rx,
              (c16_t(*)[nb_rx][nb])ch,
              s->cpe,
              comp,
              ma,
              mb,
              mc,
              nl == 2 ? rho[0][0] : NULL,
              nl == 2 ? rho[0][1] : NULL,
              nl == 2 ? rho[1][0] : NULL,
              nl == 2 ? rho[1][1] : NULL,
              p->output_shift,
              fuse1 || fuse2,
              g.lbest,
              nl == 2 ? p->lambda : 0,
              scratch,
              scr,
              s->llr_cw + (size_t)i0 * bpr);
}

static int64_t now_us(void)
{
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (int64_t)t.tv_sec * 1000000 + t.tv_nsec / 1000;
}

// pins the calling thread to core; a K3 A100 core takes a thread only once its tid is in /proc/set_ai_thread (the
// affinity fails with EINVAL before)
static bool pin_self(int core)
{
  cpu_set_t set;
  CPU_ZERO(&set);
  CPU_SET(core, &set);
  if (sched_setaffinity(0, sizeof(set), &set) == 0)
    return true;
  FILE *f = fopen("/proc/set_ai_thread", "w");
  if (!f)
    return false;
  fprintf(f, "%ld", (long)syscall(SYS_gettid));
  fclose(f);
  return sched_setaffinity(0, sizeof(set), &set) == 0;
}

static void *worker_main(void *arg)
{
  worker_t *w = arg;
  const bool pinned = pin_self(w->core);
  // the thread pool's real-time priority (threadCreate, OAI_PRIORITY_RT_MAX), where allowed
  const struct sched_param sp = {.sched_priority = sched_get_priority_max(SCHED_RR) - 2};
  pthread_setschedparam(pthread_self(), SCHED_RR, &sp);
  size_t msz = 0;
  void *m = NULL;
  const size_t need = wbuf_bytes(g.max_nb_rx, g.B);
  if (g.use_mem && pinned && core_mem_claim && core_mem_get && core_mem_claim() >= need)
    m = core_mem_get(&msz);
  w->tcm = m != NULL;
  if (!m)
    m = aligned_alloc(64, (need + 63) & ~(size_t)63);
  if (!m) {
    fprintf(stderr, "[inner_rx_tcm] worker %d: no memory\n", w->idx);
    abort();
  }
  memset(m, 0, need);
  wbuf_carve(&w->b, m, g.max_nb_rx, g.B);
  atomic_fetch_add(&g.ready, 1);
  unsigned seen = 0;
  for (;;) {
    unsigned gen = atomic_load_explicit(&g.gen, memory_order_acquire);
    if (gen == seen && g.spin_us > 0) {
      const int64_t t0 = now_us();
      while ((gen = atomic_load_explicit(&g.gen, memory_order_acquire)) == seen && !atomic_load(&g.stop)
             && now_us() - t0 < g.spin_us)
        ;
    }
    if (gen == seen) {
      pthread_mutex_lock(&wake_lock);
      while ((gen = atomic_load_explicit(&g.gen, memory_order_acquire)) == seen && !atomic_load(&g.stop))
        pthread_cond_wait(&wake, &wake_lock);
      pthread_mutex_unlock(&wake_lock);
    }
    if (atomic_load(&g.stop))
      break;
    seen = gen;
    w->b.ch_src = NULL; // the staging is rewritten every run: the window is kept across the symbols of a run only
    for (int k = 0; k < g.nsym; k++) {
      const nr_irx_sym_t *s = &g.sym[k];
      const int P = nparts(s->length);
      if (w->idx >= P)
        continue;
      const uint32_t i0 = part_start(s->length, P, w->idx), i1 = part_start(s->length, P, w->idx + 1);
      if (i1 > i0)
        run_range(&w->b, s, i0, i1 - i0);
    }
    atomic_fetch_add_explicit(&g.done, 1, memory_order_release);
  }
  return NULL;
}

static int parse_cores(const char *s, int *core, int max)
{
  int n = 0;
  while (s && *s && n < max) {
    char *e;
    const long a = strtol(s, &e, 10);
    if (e == s)
      return -1;
    long b = a;
    if (*e == '-') {
      s = e + 1;
      b = strtol(s, &e, 10);
      if (e == s)
        return -1;
    }
    for (long c = a; c <= b && n < max; c++)
      core[n++] = (int)c;
    s = *e == ',' ? e + 1 : e;
  }
  return n;
}

static int default_cores(int *core, int max)
{
  if (sysconf(_SC_NPROCESSORS_CONF) == 16 && access("/dev/tcm", R_OK | W_OK) == 0) // K3: the A100 cores
    return parse_cores("8-15", core, max);
  cpu_set_t set;
  if (sched_getaffinity(0, sizeof(set), &set) != 0)
    return 0;
  int n = 0;
  for (int c = 0; c < CPU_SETSIZE && n < 4 && n < max; c++)
    if (CPU_ISSET(c, &set))
      core[n++] = c;
  return n;
}

int nr_irx_shutdown(void)
{
  if (g.nw) {
    pthread_mutex_lock(&wake_lock);
    atomic_store(&g.stop, true);
    pthread_cond_broadcast(&wake);
    pthread_mutex_unlock(&wake_lock);
    for (int i = 0; i < g.nw; i++)
      pthread_join(g.w[i].th, NULL);
    g.nw = 0;
  }
  for (int c = 0; c < g.n; c++) {
    free(g.ctx[c].rx);
    free(g.ctx[c].ch);
    free(g.ctx[c].map);
    free(g.ctx[c].scr);
  }
  free(g.ctx);
  g.ctx = NULL;
  g.n = 0;
  return 0;
}

int nr_irx_init(uint32_t max_re_per_symbol, int max_nb_rx, int nb_ctx)
{
  if (g.ctx || nb_ctx < 1 || max_nb_rx < 1 || max_nb_rx > NR_IRX_MAX_RX || max_re_per_symbol == 0 || max_re_per_symbol >= 65536)
    return -1;
  int core[MAX_WORKERS];
  const char *ce = getenv("NR_IRX_TCM_CORES");
  const int nw = ce ? parse_cores(ce, core, MAX_WORKERS) : default_cores(core, MAX_WORKERS);
  if (nw < 1)
    return -1;
  const char *e = getenv("NR_IRX_TCM_MEM");
  g.use_mem = !e || atoi(e) != 0;
  e = getenv("NR_IRX_TCM_SPIN_US");
  g.spin_us = e ? atoi(e) : 0;
  e = getenv("NR_IRX_TCM_HIRES");
  g.hires = e && atoi(e) != 0;
  e = getenv("OAI_FUSE");
  g.fuse_env = e ? atoi(e) : 0;
  g.max_nb_rx = max_nb_rx;
  g.stride = ceil16(max_re_per_symbol);
  g.rx_sz = (size_t)max_nb_rx * g.stride;
  g.ch_sz = 2 * g.rx_sz;
  g.scr_sz = NR_IRX_MAX_SYM * (size_t)g.stride * 16 / 32 + 2;
  const uint32_t per = max_re_per_symbol / nw + 16;
  g.B = ceil16(per > 2 * MIN_RE_PER_WORKER + 16 ? per : 2 * MIN_RE_PER_WORKER + 16);
  g.ctx = calloc(nb_ctx, sizeof(*g.ctx));
  if (!g.ctx)
    return -1;
  g.n = nb_ctx;
  for (int c = 0; c < nb_ctx; c++) {
    nr_irx_ctx_t *x = &g.ctx[c];
    x->rx = aligned_alloc(64, NR_IRX_MAX_SYM * g.rx_sz * sizeof(c16_t));
    x->ch = aligned_alloc(64, NR_IRX_MAX_CH * g.ch_sz * sizeof(c16_t));
    x->map = aligned_alloc(64, ceil16(NR_IRX_MAX_SYM * g.stride * sizeof(uint16_t)));
    x->scr = calloc(g.scr_sz, sizeof(uint32_t));
    if (!x->rx || !x->ch || !x->map || !x->scr) {
      nr_irx_shutdown();
      return -1;
    }
  }
  pthread_cond_init(&wake, NULL);
  atomic_store(&g.stop, false);
  atomic_store(&g.ready, 0);
  for (int i = 0; i < nw; i++) {
    g.w[i] = (worker_t){.core = core[i], .idx = i};
    if (pthread_create(&g.w[i].th, NULL, worker_main, &g.w[i]) != 0) {
      g.nw = i;
      nr_irx_shutdown();
      return -1;
    }
  }
  g.nw = nw;
  while (atomic_load(&g.ready) < nw)
    sched_yield();
  int ntcm = 0;
  for (int i = 0; i < nw; i++)
    ntcm += g.w[i].tcm;
  printf("[inner_rx_tcm] %d workers (cores %d..%d), %d in core-local memory, %u REs per row, %zu KB each\n",
         nw,
         core[0],
         core[nw - 1],
         ntcm,
         g.B,
         wbuf_bytes(max_nb_rx, g.B) >> 10);
  return 0;
}

bool nr_irx_supported(int nb_layers, int nb_rx, int mod_order, int detector)
{
  return (nb_layers == 1 || nb_layers == 2) && nb_rx >= 1 && nb_rx <= g.max_nb_rx
         && (mod_order == 2 || mod_order == 4 || mod_order == 6 || mod_order == 8)
         && (nb_layers == 1 || detector == NR_IRX_DET_MMSE || detector == NR_IRX_DET_LBEST || detector == NR_IRX_DET_ML);
}

nr_irx_ctx_t *nr_irx_acquire(void)
{
  nr_irx_ctx_t *x = NULL;
  pthread_mutex_lock(&ctx_lock);
  for (int c = 0; c < g.n && !x; c++)
    if (!g.ctx[c].busy) {
      x = &g.ctx[c];
      x->busy = true;
    }
  pthread_mutex_unlock(&ctx_lock);
  return x;
}

void nr_irx_release(nr_irx_ctx_t *ctx)
{
  pthread_mutex_lock(&ctx_lock);
  ctx->busy = false;
  pthread_mutex_unlock(&ctx_lock);
}

void *nr_irx_staging(nr_irx_ctx_t *ctx, int k, int which)
{
  switch (which) {
    case NR_IRX_STAGING_RX:
      return k >= 0 && k < NR_IRX_MAX_SYM ? ctx->rx + k * g.rx_sz : NULL;
    case NR_IRX_STAGING_CH:
      return k >= 0 && k < NR_IRX_MAX_CH ? ctx->ch + k * g.ch_sz : NULL;
    case NR_IRX_STAGING_REMAP:
      return k >= 0 && k < NR_IRX_MAX_SYM ? ctx->map + k * g.stride : NULL;
    case NR_IRX_STAGING_SCRAMBLE:
      return k == 0 ? ctx->scr : NULL;
    default:
      return NULL;
  }
}

int nr_irx_run(nr_irx_ctx_t *ctx, const nr_irx_sym_t *sym, int nsym, const nr_irx_params_t *p)
{
  (void)ctx;
  if (nsym <= 0)
    return 0;
  const nr_mimo_rx_t rx = p->detector == NR_IRX_DET_MMSE ? NR_MIMO_RX_MMSE
                          : p->detector == NR_IRX_DET_ML ? NR_MIMO_RX_ML
                                                         : NR_MIMO_RX_LBEST;
  pthread_mutex_lock(&run_lock); // the workers serve one run at a time
  g.sym = sym;
  g.nsym = nsym;
  g.p = *p;
  g.lbest = nr_mimo_rx_lbest(rx, g.hires);
  atomic_store(&g.done, 0);
  pthread_mutex_lock(&wake_lock);
  atomic_fetch_add_explicit(&g.gen, 1, memory_order_release);
  pthread_cond_broadcast(&wake);
  pthread_mutex_unlock(&wake_lock);
  while (atomic_load_explicit(&g.done, memory_order_acquire) < g.nw)
    ;
  pthread_mutex_unlock(&run_lock);
  return 0;
}

int nr_irx_register_host(const void *ptr, size_t bytes)
{
  (void)ptr;
  (void)bytes;
  return 0; // the workers read rxdataF in place
}

void *nr_irx_alloc_host(size_t bytes)
{
  (void)bytes;
  return NULL;
}

int nr_irx_free_host(void *ptr)
{
  (void)ptr;
  return -1;
}
