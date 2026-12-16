/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 *
 * Time the PRODUCTION NR DFT/IDFT (libdfts.so) on either K3 vector cluster.
 *
 * Why: the gNB FEP at 51 PRB runs dft768/idft768 (ofdm_symbol_size=768 from the
 * 3/4-sampling rule in PHY/INIT/nr_parms.c), which is stk_run3(768) ->
 * 3 x stk_run(256).  Measured on X100: ~7.7 ns/point, of which only ~30% is
 * memory traffic (compare rvv_harness/seg_vs_unit_test.c: a full read+write
 * copy pass costs 0.29 ns/element) -- the rest is vector-issue/compute, and the
 * X100 (VLEN=256) vector unit looks ~128 bit wide, which is exactly why
 * widening the LMUL (mf2 -> m1) bought only ~11%.
 *
 * A100 (cpu8-15, VLEN=1024) processes 4x more complex per vector instruction.
 * This bench measures whether that helps THIS kernel -- which is the one thing
 * that decides between:
 *   (a) moving the RU FEP pool threads to A100 (per-thread
 *       /proc/set_ai_thread switch in thread-pool.c worker_thread()), or
 *   (b) grinding out the remaining 5-15% items on X100
 *       (vwmacc in STK_TW, folding the twiddle/transpose/memcpy passes).
 *
 * It links against the ALREADY BUILT plugin, so it measures exactly the code the
 * gNB runs (no copy of the kernels).  Sanity check on X100: dft768 should come
 * out at the same order as the in-gNB "fep dft0" counter (~7.6 us after the
 * VLA-scratch fix, ~8.6 us before).
 *
 * Build:
 *   gcc -march=rv64gcv_zba_zbb_zbc_zbs_zicond -mabi=lp64d -O2 -Wall -Wextra \
 *       -Wl,--export-dynamic \
 *       dft_cluster_bench.c -o /tmp/dft_cluster_bench -ldl -Wl,--no-as-needed -lm
 * (-Wl,--export-dynamic: the plugin binds to the OAI globals defined below.
 *  -Wl,--no-as-needed -lm: libdfts.so needs lround/sincos; without it a bare -lm
 *  is dropped from DT_NEEDED because this bench uses no libm symbol itself.)
 *
 * Run (from the build dir so libdfts.so is found; switch BEFORE exec so the
 * whole process has a constant VLEN -- see RVV_PORT_ASSESSMENT.md section 5b):
 *   X100:  sh -c 'exec env LD_LIBRARY_PATH=. taskset -c 0 /tmp/dft_cluster_bench 0'
 *   A100:  sh -c 'echo $$ >/proc/set_ai_thread; exec env LD_LIBRARY_PATH=. taskset -c 8 /tmp/dft_cluster_bench 8'
 * (run interactively / with ssh -t; a non-interactive 'ssh host ...' dies at
 *  init on this board)
 */

#define _GNU_SOURCE
#include <dlfcn.h>
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sched.h>
#include <unistd.h>

typedef void (*dft_fn_t)(int16_t *x, int16_t *y, unsigned char scale);

/* libdfts.so is an OAI MODULE plugin: it leaves a handful of globals to the
 * executable it is loaded by (nr-softmodem links them and exports them).
 * From `nm -D --undefined-only libdfts.so`, the non-glibc/non-libm set is:
 *   data:     T_cache, T_active, T_freelist_head, T_stdout (common/utils/T/T.c)
 *             cpu_meas_enabled (common/utils/time_meas.c)
 *             g_log            (common/utils/LOG/log.h: extern log_t *g_log)
 *   functions: exit_function (common/platform_types.h)
 *              logRecord_mt  (common/utils/LOG/log.h:243)
 *              write_file_matlab (common/utils/LOG/log.h:284)
 * Provide all of them here and build with -Wl,--export-dynamic so the plugin
 * can bind to them.  None of them is on the DFT datapath: T_stdout = 1 keeps the
 * T() tracer off, g_log points at zeroed storage and logRecord_mt is a no-op,
 * so even a stray LOG_* cannot crash. */
static char plugin_globals[1 << 20] __attribute__((aligned(64)));
void *T_cache = plugin_globals;                          /* T_cache_t *T_cache  */
int T_stdout = 1;                                        /* keeps the tracer off */
static int plugin_active[4096];
int *T_active = plugin_active;                           /* int *T_active       */
static volatile int plugin_freelist_head;
volatile int *T_freelist_head = &plugin_freelist_head;   /* volatile int *      */

int cpu_meas_enabled = 1;                                /* -q stats printing   */
static char plugin_log[1 << 16];                         /* log_t storage       */
void *g_log = plugin_log;                                /* log_t *g_log        */

void exit_function(const char *file, const char *function, const int line, const char *s, const int assertflag)
{
  fprintf(stderr, "[dft-bench] exit_function: %s:%d %s (assert=%d)\n", file, line, s, assertflag);
  (void)function;
}

#define UNUSED(x) (void)(x)
void logRecord_mt(const char *file, const char *func, int line, int comp, int level, const char *format, ...)
{
  UNUSED(file); UNUSED(func); UNUSED(line); UNUSED(comp); UNUSED(level); UNUSED(format);
}
void vlogRecord_mt(const char *file, const char *func, int line, int comp, int level, const char *format, va_list args)
{
  UNUSED(file); UNUSED(func); UNUSED(line); UNUSED(comp); UNUSED(level); UNUSED(format); UNUSED(args);
}
int32_t write_file_matlab(const char *fname, const char *vname, const void *data,
                          int length, int dec, unsigned int format, int multiVec)
{
  UNUSED(fname); UNUSED(vname); UNUSED(data); UNUSED(length); UNUSED(dec); UNUSED(format); UNUSED(multiVec);
  return 0;
}

/* libdfts.so needs lround/sincos from libm (they build the twiddle tables, so
 * they must NOT be stubbed).  This bench uses no libm symbol of its own, and
 * with --as-needed a bare -lm would be dropped from DT_NEEDED -- so touch libm
 * here (and/or link with -Wl,--no-as-needed). */
static volatile double libm_anchor = 0.0;

static int enable_ai_thread(void)
{
  FILE *fp = fopen("/proc/set_ai_thread", "w");
  if (!fp)
    return -1;
  int rc = fprintf(fp, "%ld\n", (long)getpid());
  int crc = fclose(fp);
  return (rc < 0 || crc != 0) ? -1 : 0;
}

static int pin_to_cpu(int cpu)
{
  cpu_set_t set;
  CPU_ZERO(&set);
  CPU_SET(cpu, &set);
  return sched_setaffinity(0, sizeof(set), &set);
}

static double now_ns(void)
{
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (double)ts.tv_sec * 1e9 + (double)ts.tv_nsec;
}

/* vlenb in its own noinline frame: the switch changes VLEN, so nothing that
 * carries vector state may be inlined into main() around it.
 * Read the CSR directly -- this file uses no RVV intrinsics at all (it only
 * calls into libdfts.so), so riscv_vector.h is not needed. */
static __attribute__((noinline)) unsigned long vlen_bits(void)
{
#if defined(__riscv_vector)
  unsigned long v = 0;
  __asm__ volatile("csrr %0, vlenb" : "=r"(v));
  return v * 8;
#else
  return 0;
#endif
}

int main(int argc, char **argv)
{
  /* ---- 1. cluster selection FIRST, before touching any vector code ---- */
  if (argc > 1) {
    int cpu = atoi(argv[1]);
    if (cpu >= 8 && enable_ai_thread() != 0)
      perror("/proc/set_ai_thread (need VLEN=1024 core?)");
    if (pin_to_cpu(cpu) != 0)
      perror("sched_setaffinity");
    else
      printf("pinned to CPU %d\n", cpu);
  }
  printf("VLEN = %lu bits\n", vlen_bits());

  /* pull libm in (see libm_anchor) so dlopen(RTLD_NOW) can resolve lround/sincos */
  libm_anchor = sin(1.0) + cos(1.0) + (double)lround(1.0);

  /* ---- 2. load the plugin the gNB uses ---- */
  void *h = dlopen("libdfts.so", RTLD_NOW | RTLD_LOCAL);
  if (!h)
    h = dlopen("./libdfts.so", RTLD_NOW | RTLD_LOCAL);
  if (!h) {
    fprintf(stderr, "dlopen failed: %s\n(run from the build dir with LD_LIBRARY_PATH=. so libdfts.so is found)\n", dlerror());
    return 1;
  }

  /* sizes that matter: 768 = 51 PRB FEP, 1536 = 106 PRB FEP, plus references */
  const struct { int N; const char *fwd; const char *inv; } cases[] = {
      {768, "dft768", "idft768"},
      {1536, "dft1536", "idft1536"},
      {1024, "dft1024", "idft1024"},
      {2048, "dft2048", "idft2048"},
  };

  printf("\n%-10s %-14s %8s %10s %10s\n", "size", "symbol", "ns/call", "ns/point", "us/call");
  printf("--------------------------------------------------------------------\n");

  for (unsigned c = 0; c < sizeof(cases) / sizeof(cases[0]); c++) {
    const int N = cases[c].N;
    int16_t *x = aligned_alloc(64, 2 * (size_t)N * sizeof(int16_t));
    int16_t *y = aligned_alloc(64, 2 * (size_t)N * sizeof(int16_t));
    if (!x || !y) {
      fprintf(stderr, "alloc failed\n");
      return 1;
    }
    for (int k = 0; k < 2 * N; k++)
      x[k] = (int16_t)((k * 2654435761u) >> 17);
    memset(y, 0, 2 * (size_t)N * sizeof(int16_t));

    for (int which = 0; which < 2; which++) {
      const char *sym = which ? cases[c].inv : cases[c].fwd;
      dft_fn_t fn = (dft_fn_t)dlsym(h, sym);
      if (!fn) {
        printf("%-10d %-14s %8s\n", N, sym, "not exported");
        continue;
      }

      /* warm-up (also brings the twiddle tables / code into cache) */
      for (int it = 0; it < 200; it++)
        fn(x, y, 1);

      long iters = (long)(2.0e8 / (double)N) + 1; /* ~0.2 s at ~1 ns/point */
      double t0 = now_ns();
      for (long it = 0; it < iters; it++)
        fn(x, y, 1);
      double dt = now_ns() - t0;

      double ns_call = dt / (double)iters;
      printf("%-10d %-14s %8.1f %10.3f %10.3f\n", N, sym, ns_call, ns_call / (double)N, ns_call / 1000.0);
    }
    free(x);
    free(y);
  }

  printf("\nX100 reference (measured in the gNB): fep dft0 = 768-pt DFT, ~8.6 us before the\n");
  printf("VLA-scratch fix, ~7.6 us expected after.  Compare the dft768 row above.\n");
  dlclose(h);
  return 0;
}
