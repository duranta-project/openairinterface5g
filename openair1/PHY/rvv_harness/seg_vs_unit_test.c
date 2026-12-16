/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 *
 * RVV port harness -- interleaved SEGMENT access vs UNIT-STRIDE access cost.
 *
 * Why: the DFT/IDFT used by the NR FEP (PHY/TOOLS/oai_dfts_rvv.c, the stk_*
 * family) spends ~8.4 ns per complex point (1024-point stk_run2 = 8.58 us on
 * X100).  That is ~20 cycles/point, 5-10x off what this core can do, and
 * widening the LMUL (mf2 -> m1) only bought ~12% -- so the cost is NOT in the
 * arithmetic lanes.  Hypothesis: the interleaved segment load/store
 * (vlseg2e16 / vsseg2e16) used by every stage has *per-element* throughput,
 * while the DFT does ~18 element-passes over the whole vector, i.e. the time
 * is explained by pure data movement.
 *
 * This harness measures the pure movement cost of the same number of bytes in
 * several layouts, so the DFT can be modelled as N_passes * t_copy:
 *
 *   A  copy_seg        vlseg2e16 + vsseg2e16            (today's kernels)
 *   B  copy_u32        vle32 + vse32                    (unit-stride ceiling)
 *   C  copy_planar     vle16 + vse16, re/im split apart (planar layout)
 *   D  copy_u32_split  vle32 -> vnsrl split -> merge -> vse32   (in-place layout kept)
 *   E  load_seg        segment loads only
 *   F  store_seg       segment stores only
 *
 * Reading the result:
 *   A ~= B                -> segment access is fine, look elsewhere
 *   A >> B                -> segment access is the bottleneck
 *   E >> F (or the opposite) -> only the read (or write) side needs reworking
 *   D ~= B                -> the split/merge ALU is ~free -> cheapest fix (keep layout)
 *   C ~= B and A >> B     -> planar internal layout is the thorough fix
 *
 * Build (native, on the board):
 *   gcc -march=rv64gcv_zba_zbb_zbc_zbs_zicond -mabi=lp64d -O2 -Wall -Wextra \
 *       seg_vs_unit_test.c -o /tmp/seg_vs_unit_test -lm
 * Run on the X100 cluster (this is what the gNB uses):
 *   taskset -c 0 /tmp/seg_vs_unit_test
 *   /tmp/seg_vs_unit_test 0        # same, via the built-in pinning
 *   /tmp/seg_vs_unit_test 8        # A100, VLEN=1024 (needs set_ai_thread)
 */

#define _GNU_SOURCE
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sched.h>
#include <unistd.h>

/* This SoC is heterogeneous: cores 0-7 are VLEN=256, cores 8-15 are VLEN=1024.
 * To run on a VLEN=1024 core you must register the PID as an "AI thread" via
 * /proc/set_ai_thread, then pin to that core. */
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

static int32_t g_sink; /* keeps the compiler from removing the work */

#if defined(__riscv) && defined(__riscv_vector)
#include <riscv_vector.h>

/* ---------------------------------------------------------------- kernels --
 * Every kernel moves `n` complex numbers (4 bytes each) from s to d.  The
 * caller only ever uses them as a throughput probe; correctness is checked
 * with memcmp on the copy kernels. */

/* A: interleaved segment copy -- exactly what stk_subfft / stk_twiddle do */
static void copy_seg(const int16_t *s, int16_t *d, size_t n)
{
  size_t i = 0;
  while (i < n) {
    size_t vl = __riscv_vsetvl_e16m1(n - i);
    vint16m1x2_t x = __riscv_vlseg2e16_v_i16m1x2(s + 2 * i, vl);
    __riscv_vsseg2e16_v_i16m1x2(d + 2 * i, x, vl);
    i += vl;
  }
}

/* B: unit-stride 32-bit copy -- same bytes, no de/interleave at all */
static void copy_u32(const int16_t *s, int16_t *d, size_t n)
{
  const uint32_t *sp = (const uint32_t *)s;
  uint32_t *dp = (uint32_t *)d;
  size_t i = 0;
  while (i < n) {
    size_t vl = __riscv_vsetvl_e32m1(n - i);
    __riscv_vse32_v_u32m1(dp + i, __riscv_vle32_v_u32m1(sp + i, vl), vl);
    i += vl;
  }
}

/* C: planar copy -- re in [0,n), im in [n,2n), two unit-stride 16-bit streams */
static void copy_planar(const int16_t *s, int16_t *d, size_t n)
{
  size_t i = 0;
  while (i < n) {
    size_t vl = __riscv_vsetvl_e16m1(n - i);
    __riscv_vse16_v_i16m1(d + i, __riscv_vle16_v_i16m1(s + i, vl), vl);
    __riscv_vse16_v_i16m1(d + n + i, __riscv_vle16_v_i16m1(s + n + i, vl), vl);
    i += vl;
  }
}

/* D: keep the interleaved layout but use unit-stride 32-bit access, splitting
 * re/im inside the registers (the pattern used by dft_fft_test.c) and merging
 * them back for the store. */
static void copy_u32_split(const int16_t *s, int16_t *d, size_t n)
{
  const uint32_t *sp = (const uint32_t *)s;
  uint32_t *dp = (uint32_t *)d;
  size_t i = 0;
  while (i < n) {
    size_t vl = __riscv_vsetvl_e32m1(n - i); /* vl counts complex numbers */
    vuint32m1_t u = __riscv_vle32_v_u32m1(sp + i, vl);
    vuint16mf2_t re = __riscv_vnsrl_wx_u16mf2(u, 0, vl);
    vuint16mf2_t im = __riscv_vnsrl_wx_u16mf2(u, 16, vl);
    vuint32m1_t re32 = __riscv_vwaddu_vx_u32m1(re, 0, vl);
    vuint32m1_t im32 = __riscv_vwaddu_vx_u32m1(im, 0, vl);
    vuint32m1_t w = __riscv_vor_vv_u32m1(re32, __riscv_vsll_vx_u32m1(im32, 16, vl), vl);
    __riscv_vse32_v_u32m1(dp + i, w, vl);
    i += vl;
  }
}

/* E: segment loads only (accumulate so the loads cannot be dropped) */
static void load_seg(const int16_t *s, int16_t *d, size_t n)
{
  const size_t vlmax = __riscv_vsetvlmax_e16m1();
  vint16m1_t acc = __riscv_vmv_v_x_i16m1(0, vlmax);
  size_t i = 0;
  for (; i + vlmax <= n; i += vlmax) {
    vint16m1x2_t x = __riscv_vlseg2e16_v_i16m1x2(s + 2 * i, vlmax);
    acc = __riscv_vadd_vv_i16m1(acc, __riscv_vget_v_i16m1x2_i16m1(x, 0), vlmax);
  }
  int16_t sink[64];
  __riscv_vse16_v_i16m1(sink, acc, vlmax <= 64 ? vlmax : 64);
  for (size_t k = 0; k < (vlmax <= 64 ? vlmax : 64); k++)
    g_sink += sink[k];
  for (; i < n; i++)
    g_sink += s[2 * i];
  (void)d;
}

/* F: segment stores only */
static void store_seg(const int16_t *s, int16_t *d, size_t n)
{
  const size_t vlmax = __riscv_vsetvlmax_e16m1();
  vint16m1_t v = __riscv_vmv_v_x_i16m1(1, vlmax);
  vint16m1x2_t x = __riscv_vcreate_v_i16m1x2(v, v);
  size_t i = 0;
  for (; i + vlmax <= n; i += vlmax)
    __riscv_vsseg2e16_v_i16m1x2(d + 2 * i, x, vlmax);
  for (; i < n; i++)
    d[2 * i] = 1;
  (void)s;
}

/* G/H: the same two directions with unit-stride 32-bit access, for contrast */
static void load_u32(const int16_t *s, int16_t *d, size_t n)
{
  const size_t vlmax = __riscv_vsetvlmax_e32m1();
  vuint32m1_t acc = __riscv_vmv_v_x_u32m1(0, vlmax);
  const uint32_t *sp = (const uint32_t *)s;
  size_t i = 0;
  for (; i + vlmax <= n; i += vlmax)
    acc = __riscv_vadd_vv_u32m1(acc, __riscv_vle32_v_u32m1(sp + i, vlmax), vlmax);
  uint32_t sink[32];
  __riscv_vse32_v_u32m1(sink, acc, vlmax <= 32 ? vlmax : 32);
  for (size_t k = 0; k < (vlmax <= 32 ? vlmax : 32); k++)
    g_sink += (int32_t)sink[k];
  for (; i < n; i++)
    g_sink += sp[i];
  (void)d;
}

static void store_u32(const int16_t *s, int16_t *d, size_t n)
{
  const size_t vlmax = __riscv_vsetvlmax_e32m1();
  vuint32m1_t v = __riscv_vmv_v_x_u32m1(1, vlmax);
  uint32_t *dp = (uint32_t *)d;
  size_t i = 0;
  for (; i + vlmax <= n; i += vlmax)
    __riscv_vse32_v_u32m1(dp + i, v, vlmax);
  for (; i < n; i++)
    dp[i] = 1;
  (void)s;
}

/* ------------------------------------------------------------------ driver */
typedef struct {
  const char *name;
  void (*fn)(const int16_t *, int16_t *, size_t);
  int bytes_per_elem; /* 8 = read+write, 4 = one direction */
  int check;          /* 1 = compare dst against src */
} kernel_t;

static const kernel_t kernels[] = {
    {"A copy_seg       (vlseg2 + vsseg2)", copy_seg, 8, 1},
    {"B copy_u32       (vle32  + vse32 )", copy_u32, 8, 1},
    {"C copy_planar    (vle16  + vse16 )", copy_planar, 8, 0},
    {"D copy_u32_split (vnsrl/merge)    ", copy_u32_split, 8, 1},
    {"E load_seg       (vlseg2 only)    ", load_seg, 4, 0},
    {"F store_seg      (vsseg2 only)    ", store_seg, 4, 0},
    {"G load_u32       (vle32  only)    ", load_u32, 4, 0},
    {"H store_u32      (vse32  only)    ", store_u32, 4, 0},
};
#endif /* __riscv_vector */

int main(int argc, char **argv)
{
  if (argc > 1) {
    int cpu = atoi(argv[1]);
    if (cpu >= 8 && enable_ai_thread() != 0)
      perror("/proc/set_ai_thread (need VLEN=1024 core?)");
    if (pin_to_cpu(cpu) != 0)
      perror("sched_setaffinity");
    else
      printf("pinned to CPU %d\n", cpu);
  }

#if !defined(__riscv) || !defined(__riscv_vector)
  printf("Built WITHOUT RVV -- nothing to measure.\n");
  return 0;
#else
  printf("RVV enabled: VLEN = %zu bits (vlenb = %zu bytes)\n",
         (size_t)__riscv_vlenb() * 8, (size_t)__riscv_vlenb());

  /* 2048 complex = one 106 PRB FEP symbol worth of subcarriers (8 KB per
   * buffer); 65536 complex pushes the working set past L1. */
  const size_t sizes[] = {2048, 65536};
  const char *sizes_name[] = {"L1-resident (2048 cx = 8 KB/buffer)",
                              "out of L1   (65536 cx = 256 KB/buffer)"};

  for (unsigned si = 0; si < sizeof(sizes) / sizeof(sizes[0]); si++) {
    const size_t n = sizes[si];
    int16_t *a = aligned_alloc(64, 2 * n * sizeof(int16_t));
    int16_t *b = aligned_alloc(64, 2 * n * sizeof(int16_t));
    int16_t *ref = aligned_alloc(64, 2 * n * sizeof(int16_t));
    if (!a || !b || !ref) {
      fprintf(stderr, "alloc failed\n");
      return 1;
    }
    for (size_t k = 0; k < 2 * n; k++)
      a[k] = (int16_t)((k * 2654435761u) >> 17);

    printf("\n=== %s ===\n", sizes_name[si]);
    printf("kernel                                  ns/elem     GB/s   ratio vs A\n");

    double t_a = 0;
    for (unsigned ki = 0; ki < sizeof(kernels) / sizeof(kernels[0]); ki++) {
      const kernel_t *k = &kernels[ki];
      /* size the loop so each kernel runs ~0.3 s */
      long iters = (long)(3.0e8 / (double)n) + 1;

      /* correctness first (copies only) */
      if (k->check) {
        memcpy(ref, a, 2 * n * sizeof(int16_t));
        memset(b, 0, 2 * n * sizeof(int16_t));
        k->fn(a, b, n);
        if (memcmp(ref, b, 2 * n * sizeof(int16_t)) != 0) {
          printf("%-38s MISMATCH -- skipping\n", k->name);
          continue;
        }
      }

      double t0 = now_ns();
      for (long it = 0; it < iters; it++)
        k->fn(a, b, n);
      double dt = now_ns() - t0;

      double ns_elem = dt / ((double)iters * (double)n);
      double gbs = ((double)k->bytes_per_elem * (double)iters * (double)n) / dt;
      if (ki == 0)
        t_a = ns_elem;
      printf("%-38s %7.3f   %6.1f     %5.2fx\n", k->name, ns_elem, gbs, t_a / ns_elem);
    }

    /* Cross-check against the measured production DFT (see header comment):
     * the stk 4-step does ~18 element passes (10 read/write stages + twiddle +
     * transpose + 2 memcpy).  If the model holds, 9 * t_copy(A) should land
     * close to the 8.4 ns/point measured for a 1024-point idft at 51 PRB. */
    printf("model: 9 x A = %.2f ns/point   (production 1024-pt idft measured "
           "8.6 ns/point, 1024-pt dft in feprx)\n", 9.0 * t_a);
    free(a);
    free(b);
    free(ref);
  }
  printf("\nsink=%d (ignore)\n", g_sink);
  return 0;
#endif
}
