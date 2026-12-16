/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 *
 * RVV port bring-up harness: rotate_cpx_vector() (PHY/TOOLS/tools_defs.h).
 *
 * rotate_cpx_vector() multiplies every complex element of a Q15 vector by a Q15
 * phasor and shifts the result back to Q15. Until now it had ONLY the x86/AVX2
 * and __aarch64__ branches, so on RISC-V it fell through to the generic
 * simde__m128i body -- i.e. SIMDe-emulated SSE on a 128-bit struct, which GCC
 * turns into scalar packing/unpacking code.
 *
 * It is the #1 PHY-TX compute item on the K3 (measured in the gNB through
 * gNB->phase_comp_stats: ~103 us/slot at 51 PRB, ~210 us/slot at 106 PRB, i.e.
 * ~12 ns per complex element), and it is also on the RX path through
 * apply_nr_rotation_symbol_RX() (nr-gnb.c, 14 symbols x 2 rotates + 2
 * mult_cpx_vector per slot and antenna).
 *
 * Ground-truth semantics (identical to the x86 body, madd + srai + packs):
 *   re = (x.r*alpha.r - x.i*alpha.i) >> shift   (32-bit, WRAPS like madd)
 *   im = (x.r*alpha.i + x.i*alpha.r) >> shift   (arithmetic shift, truncating)
 *   out.r = sat_int16(re); out.i = sat_int16(im)   (packs saturation)
 *
 * The RVV kernel below is what was added to tools_defs.h; this file proves it
 * byte-for-byte against the scalar reference and benchmarks it. Run ON the
 * target, e.g.  ./rvv_rotate_test 0     (X100, VLEN=256)
 *                ./rvv_rotate_test 8     (A100, VLEN=1024; needs set_ai_thread)
 * Sizes 612 / 312 are the real 51 PRB gNB calls (N_RB_DL*12, (N_RB_UL+1)*6);
 * 1272 / 636 are the 106 PRB ones.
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
 * To run on a VLEN=1024 core you must (1) register the PID as an "AI thread" via
 * /proc/set_ai_thread, then (2) pin to that core. Pass the target core as
 * argv[1] (default: current core). */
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

typedef struct {
  int16_t r;
  int16_t i;
} c16_t;

static inline int16_t sat_int16(int32_t v)
{
  if (v > 32767)
    return 32767;
  if (v < -32768)
    return -32768;
  return (int16_t)v;
}

static inline int32_t wadd(int32_t a, int32_t b)
{
  return (int32_t)((uint32_t)a + (uint32_t)b);
}

static inline int32_t wsub(int32_t a, int32_t b)
{
  return (int32_t)((uint32_t)a - (uint32_t)b);
}

/* ---- scalar ground truth (mirrors madd + srai + packs) --------------------- */
static void rotate_scalar(const c16_t *x, c16_t alpha, c16_t *y, size_t n, int shift)
{
  for (size_t k = 0; k < n; k++) {
    int32_t ac = (int32_t)x[k].r * (int32_t)alpha.r;
    int32_t bd = (int32_t)x[k].i * (int32_t)alpha.i;
    int32_t ad = (int32_t)x[k].r * (int32_t)alpha.i;
    int32_t bc = (int32_t)x[k].i * (int32_t)alpha.r;
    y[k].r = sat_int16(wsub(ac, bd) >> shift);
    y[k].i = sat_int16(wadd(ad, bc) >> shift);
  }
}

/* ---- RVV implementation (the kernel added to tools_defs.h) ----------------- */
#if defined(__riscv) && defined(__riscv_vector)
#include <riscv_vector.h>

static void rotate_rvv(const c16_t *x, c16_t alpha, c16_t *y, size_t n, int shift)
{
  const int16_t ar = alpha.r, ai = alpha.i;
  const int16_t *px = &x[0].r;
  int16_t *py = &y[0].r;
  const size_t vlmax = __riscv_vsetvlmax_e16m1();
  size_t i = 0;

  for (; i + vlmax <= n; i += vlmax) {
    vint16m1x2_t s = __riscv_vlseg2e16_v_i16m1x2(px + 2 * i, vlmax);
    vint16m1_t xr = __riscv_vget_v_i16m1x2_i16m1(s, 0), xi = __riscv_vget_v_i16m1x2_i16m1(s, 1);
    vint32m2_t re = __riscv_vsub_vv_i32m2(__riscv_vwmul_vx_i32m2(xr, ar, vlmax),
                                          __riscv_vwmul_vx_i32m2(xi, ai, vlmax),
                                          vlmax);
    vint32m2_t im = __riscv_vadd_vv_i32m2(__riscv_vwmul_vx_i32m2(xr, ai, vlmax),
                                          __riscv_vwmul_vx_i32m2(xi, ar, vlmax),
                                          vlmax);
    __riscv_vsseg2e16_v_i16m1x2(
        py + 2 * i,
        __riscv_vcreate_v_i16m1x2(__riscv_vnclip_wx_i16m1(re, (size_t)shift, __RISCV_VXRM_RDN, vlmax),
                                  __riscv_vnclip_wx_i16m1(im, (size_t)shift, __RISCV_VXRM_RDN, vlmax)),
        vlmax);
  }
  /* scalar tail: exact same expression as the SIMDe path's c16mulShift tail */
  for (; i < n; i++) {
    const int32_t re = (int32_t)x[i].r * ar - (int32_t)x[i].i * ai;
    const int32_t im = (int32_t)x[i].r * ai + (int32_t)x[i].i * ar;
    y[i].r = (int16_t)(re >> shift);
    y[i].i = (int16_t)(im >> shift);
  }
}
#endif /* __riscv_vector */

/* ---- timing ---------------------------------------------------------------- */
static double now_ns(void)
{
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (double)ts.tv_sec * 1e9 + (double)ts.tv_nsec;
}

static uint64_t rng = 0x1234567890abcdefULL;
static int16_t rnd16(void)
{
  rng = rng * 6364136223846793005ULL + 1442695040888963407ULL;
  return (int16_t)(rng >> 33);
}

#define N 8192
static c16_t x[N], ref[N], got[N];

static int compare(const c16_t *a, const c16_t *b, size_t n, const char *tag)
{
  if (memcmp(a, b, n * sizeof(c16_t)) == 0)
    return 0;
  for (size_t k = 0; k < n; k++) {
    if (a[k].r != b[k].r || a[k].i != b[k].i) {
      fprintf(stderr, "  MISMATCH [%s] idx %zu: ref=(%d,%d) rvv=(%d,%d)\n", tag, k, a[k].r, a[k].i, b[k].r, b[k].i);
      return 1;
    }
  }
  return 1;
}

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

#if defined(__riscv) && defined(__riscv_vector)
  printf("RVV enabled: VLEN = %zu bits (vlenb = %zu bytes)\n", (size_t)__riscv_vlenb() * 8, (size_t)__riscv_vlenb());
#else
  printf("Built WITHOUT RVV (__riscv_vector undefined) -- scalar reference only, no comparison.\n");
#endif

  /* Q15 unit phasors, as produced by the gNB (fp->symbol_rotation[]) */
  static const c16_t alphas[] = {{32767, 0}, {0, 32767}, {-32767, 0}, {23170, 23170}, {23170, -23170}, {32138, -6393}};
  /* real gNB call lengths plus awkward tails */
  static const size_t lens[] = {612, 312, 306, 1272, 636, 100, 1000, 8191};
  int fails = 0;

  for (size_t a = 0; a < sizeof(alphas) / sizeof(alphas[0]); a++) {
    for (int shift = 0; shift <= 15; shift += 5) {
      for (size_t li = 0; li < sizeof(lens) / sizeof(lens[0]); li++) {
        const size_t n = lens[li];
        for (size_t k = 0; k < n; k++) {
          x[k].r = rnd16();
          x[k].i = rnd16();
        }
        /* adversarial edges: extremes + the one 32-bit overflow case */
        x[0] = (c16_t){-32768, -32768};
        x[1] = (c16_t){32767, 32767};
        x[2] = (c16_t){-32768, 0};
        x[3] = (c16_t){0, -32768};

        rotate_scalar(x, alphas[a], ref, n, shift);
#if defined(__riscv) && defined(__riscv_vector)
        char tag[64];
        memset(got, 0, n * sizeof(c16_t));
        rotate_rvv(x, alphas[a], got, n, shift);
        snprintf(tag, sizeof(tag), "alpha=(%d,%d) shift=%d n=%zu", alphas[a].r, alphas[a].i, shift, n);
        if (compare(ref, got, n, tag)) {
          fails++;
          printf("  alpha=(%d,%d) shift=%2d n=%4zu: FAIL\n", alphas[a].r, alphas[a].i, shift, n);
        }
        /* in-place must be identical to out-of-place (all gNB call sites alias) */
        memset(got, 0, n * sizeof(c16_t));
        memcpy(got, x, n * sizeof(c16_t));
        rotate_rvv(got, alphas[a], got, n, shift);
        if (compare(ref, got, n, "in-place")) {
          fails++;
          printf("  alpha=(%d,%d) shift=%2d n=%4zu: FAIL (in-place)\n", alphas[a].r, alphas[a].i, shift, n);
        }
#endif
      }
    }
  }
#if defined(__riscv) && defined(__riscv_vector)
  printf("byte-exact checks (6 phasors x 4 shifts x 8 lengths, out-of-place + in-place): %s\n",
         fails ? "FAIL" : "PASS");
#else
  printf("scalar reference ran, no comparison (build without RVV)\n");
#endif

  /* ---- benchmark on the real gNB call lengths --------------------------- */
  const int shift = 15;
  const c16_t alpha = {23170, 23170};
  const int iters = 20000;
  const size_t bench[] = {612, 1272};
  for (size_t bi = 0; bi < 2; bi++) {
    const size_t n = bench[bi];
    const size_t nrb = (n == 612) ? 51 : 106;

    double t0 = now_ns();
    for (int it = 0; it < iters; it++)
      rotate_scalar(x, alpha, ref, n, shift);
    const double t_scalar = now_ns() - t0;

    printf("\nn=%zu (%zu PRB symbol), shift=%d\n", n, nrb, shift);
    printf("  scalar SIMDe path : %6.2f ns/elem   -> %6.1f us per slot (14 symbols)\n",
           t_scalar / ((double)iters * n),
           t_scalar / iters / 1000.0 * 14.0);

#if defined(__riscv) && defined(__riscv_vector)
    t0 = now_ns();
    for (int it = 0; it < iters; it++)
      rotate_rvv(x, alpha, got, n, shift);
    const double t_rvv = now_ns() - t0;
    printf("  RVV               : %6.2f ns/elem   -> %6.1f us per slot (14 symbols)   [%.1fx]\n",
           t_rvv / ((double)iters * n),
           t_rvv / iters / 1000.0 * 14.0,
           t_scalar / t_rvv);
#endif
  }

  printf("\nRESULT: %s\n", fails ? "FAILURE" : "PASS");
  return fails ? 1 : 0;
}
