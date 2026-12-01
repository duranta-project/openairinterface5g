/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#ifndef NR_UL_CHEST_INTERP_H
#define NR_UL_CHEST_INTERP_H

#include <stdint.h>
#include <stdlib.h>
#include "PHY/TOOLS/tools_defs.h"

// One filter tap applied to a pilot, as c16multaddVectRealComplex() does: sat16(2 * mulhrs(c, tap))
static inline int16_t nr_chest_tap(int16_t c, int16_t tap)
{
  const int32_t m = ((int32_t)c * tap + (1 << 14)) >> 15;
  const int32_t d = 2 * (int32_t)(int16_t)m;
  return d > INT16_MAX ? INT16_MAX : d < INT16_MIN ? INT16_MIN : (int16_t)d;
}

static inline int16_t nr_chest_sat_add(int16_t a, int16_t b)
{
  const int32_t s = (int32_t)a + b;
  return s > INT16_MAX ? INT16_MAX : s < INT16_MIN ? INT16_MIN : (int16_t)s;
}

#if defined(__riscv) && defined(__riscv_vector)
// c16_t (e32) elements 2j and 2j + 1 of src, j < vl: one unit-stride load (4-byte aligned src is enough), split in registers
static inline void rvv_c16_deint2(const c16_t *src, size_t vl, vint32m2_t *e0, vint32m2_t *e1)
{
  const vuint64m4_t w = __riscv_vreinterpret_v_u32m4_u64m4(__riscv_vle32_v_u32m4((const uint32_t *)src, 2 * vl));
  *e0 = __riscv_vreinterpret_v_u32m2_i32m2(__riscv_vnsrl_wx_u32m2(w, 0, vl));
  *e1 = __riscv_vreinterpret_v_u32m2_i32m2(__riscv_vnsrl_wx_u32m2(w, 32, vl));
}

// c16_t elements 4j and 4j + 2 of src, j < vl
static inline void rvv_c16_pick02of4(const c16_t *src, size_t vl, vint32m2_t *e0, vint32m2_t *e2)
{
  const vuint64m8_t w = __riscv_vreinterpret_v_u32m8_u64m8(__riscv_vle32_v_u32m8((const uint32_t *)src, 4 * vl));
  const vuint64m4_t h = __riscv_vreinterpret_v_u32m4_u64m4(__riscv_vnsrl_wx_u32m4(w, 0, 2 * vl));
  *e0 = __riscv_vreinterpret_v_u32m2_i32m2(__riscv_vnsrl_wx_u32m2(h, 0, vl));
  *e2 = __riscv_vreinterpret_v_u32m2_i32m2(__riscv_vnsrl_wx_u32m2(h, 32, vl));
}

// (a * b) >> shift per component in int32, as c16mulShift / c32x16maddShift compute it before narrowing
static inline void rvv_c16_mul_shift32(vint32m2_t a, vint32m2_t b, int shift, size_t vl, vint32m2_t *re, vint32m2_t *im)
{
  const vint16m1_t ar = rvv_c16_re(a, vl), ai = rvv_c16_im(a, vl), br = rvv_c16_re(b, vl), bi = rvv_c16_im(b, vl);
  *re = __riscv_vsra_vx_i32m2(__riscv_vsub_vv_i32m2(__riscv_vwmul_vv_i32m2(ar, br, vl), __riscv_vwmul_vv_i32m2(ai, bi, vl), vl),
                              shift,
                              vl);
  *im = __riscv_vsra_vx_i32m2(__riscv_vadd_vv_i32m2(__riscv_vwmul_vv_i32m2(ar, bi, vl), __riscv_vwmul_vv_i32m2(ai, br, vl), vl),
                              shift,
                              vl);
}

// (int16) truncation of int32 components, as a c16_t vector
static inline vint32m2_t rvv_c16_trunc(vint32m2_t re, vint32m2_t im, size_t vl)
{
  return rvv_c16_pack(__riscv_vnsra_wx_i16m1(re, 0, vl), __riscv_vnsra_wx_i16m1(im, 0, vl), vl);
}

// v[j] to out[4j .. 4j + 3]
static inline void rvv_c16_store4(c16_t *out, vint32m2_t v, size_t vl)
{
  vuint64m4_t w = __riscv_vzext_vf2_u64m4(__riscv_vreinterpret_v_i32m2_u32m2(v), vl);
  w = __riscv_vor_vv_u64m4(w, __riscv_vsll_vx_u64m4(w, 32, vl), vl);
  __riscv_vsse64_v_u64m4((uint64_t *)out, 16, w, vl);
  __riscv_vsse64_v_u64m4((uint64_t *)out + 1, 16, w, vl);
}
#endif

/*
 * PUSCH DMRS type 1 LS estimates of one port: pilot pair n (conjugated DMRS pil[2n], pil[2n + 1] on rx[4n], rx[4n + 2],
 * rx at the allocation's first RE + delta) gives ch = sum of (pil * rx) >> 16, written truncated to ls[4n .. 4n + 3].
 * Returns the maximum of max_ch and the |components| of the untruncated ch.
 */
static inline int nr_pusch_dmrs_type1_ls(const c16_t *pil, const c16_t *rx, int nb_rb, c16_t *ls, int max_ch)
{
  const int N = 3 * nb_rb;
#if defined(__riscv) && defined(__riscv_vector)
  for (int n = 0; n < N;) {
    const size_t vl = __riscv_vsetvl_e32m2(N - n);
    vint32m2_t p0, p1, r0, r1, ar, ai, br, bi;
    rvv_c16_deint2(pil + 2 * n, vl, &p0, &p1);
    rvv_c16_pick02of4(rx + 4 * n, vl, &r0, &r1);
    rvv_c16_mul_shift32(p0, r0, 16, vl, &ar, &ai);
    rvv_c16_mul_shift32(p1, r1, 16, vl, &br, &bi);
    const vint32m2_t cr = __riscv_vadd_vv_i32m2(ar, br, vl), ci = __riscv_vadd_vv_i32m2(ai, bi, vl);
    const vint32m2_t m = __riscv_vmax_vv_i32m2(__riscv_vmax_vv_i32m2(cr, __riscv_vneg_v_i32m2(cr, vl), vl),
                                               __riscv_vmax_vv_i32m2(ci, __riscv_vneg_v_i32m2(ci, vl), vl),
                                               vl);
    max_ch = __riscv_vmv_x_s_i32m1_i32(__riscv_vredmax_vs_i32m2_i32m1(m, __riscv_vmv_s_x_i32m1(max_ch, 1), vl));
    rvv_c16_store4(ls + 4 * n, rvv_c16_trunc(cr, ci, vl), vl);
    n += vl;
  }
#else
  for (int n = 0; n < N; n++) {
    c32_t ch = {0};
    for (int k = 0; k <= 1; k++)
      ch = c32x16maddShift(pil[2 * n + k], rx[4 * n + 2 * k], ch, 16);
    const int m = abs(ch.r) > abs(ch.i) ? abs(ch.r) : abs(ch.i);
    max_ch = m > max_ch ? m : max_ch;
    const c16_t ch16 = {.r = (int16_t)ch.r, .i = (int16_t)ch.i};
    for (int k = 4 * n; k < 4 * n + 4; k++)
      ls[k] = ch16;
  }
#endif
  return max_ch;
}

/*
 * Reverts the delay compensation of the n interpolated estimates, ul_ch[k] = (ul_ch[k] * inv[k]) >> 8, and returns the
 * noise energy sum of |ls[k] - ul_ch[k]|^2 (c16amp2 of the int16 difference).
 */
static inline uint64_t nr_pusch_chest_revert(c16_t *ul_ch, const c16_t *inv, const c16_t *ls, int n)
{
#if defined(__riscv) && defined(__riscv_vector)
  // below VLEN 1024 (K3 X100) the compiler's vectorization of the scalar loop is faster
  if (__riscv_vlenb() < 128) {
    uint64_t noise = 0;
    for (int k = 0; k < n; k++) {
      ul_ch[k] = c16mulShift(ul_ch[k], inv[k], 8);
      noise += c16amp2(c16sub(ls[k], ul_ch[k]));
    }
    return noise;
  }
  vuint64m1_t acc = __riscv_vmv_s_x_u64m1(0, 1);
  for (int k = 0; k < n;) {
    const size_t vl = __riscv_vsetvl_e32m2(n - k);
    vint32m2_t re, im;
    rvv_c16_mul_shift32(__riscv_vle32_v_i32m2((const int32_t *)ul_ch + k, vl),
                        __riscv_vle32_v_i32m2((const int32_t *)inv + k, vl),
                        8,
                        vl,
                        &re,
                        &im);
    const vint16m1_t cr = __riscv_vnsra_wx_i16m1(re, 0, vl), ci = __riscv_vnsra_wx_i16m1(im, 0, vl);
    __riscv_vse32_v_i32m2((int32_t *)ul_ch + k, rvv_c16_pack(cr, ci, vl), vl);
    const vint32m2_t l = __riscv_vle32_v_i32m2((const int32_t *)ls + k, vl);
    const vint16m1_t dr = __riscv_vsub_vv_i16m1(rvv_c16_re(l, vl), cr, vl), di = __riscv_vsub_vv_i16m1(rvv_c16_im(l, vl), ci, vl);
    const vint32m2_t e = __riscv_vwmacc_vv_i32m2(__riscv_vwmul_vv_i32m2(dr, dr, vl), di, di, vl);
    acc = __riscv_vwredsumu_vs_u32m2_u64m1(__riscv_vreinterpret_v_i32m2_u32m2(e), acc, vl);
    k += vl;
  }
  return __riscv_vmv_x_s_u64m1_u64(acc);
#else
  uint64_t noise = 0;
  for (int k = 0; k < n; k++) {
    ul_ch[k] = c16mulShift(ul_ch[k], inv[k], 8);
    noise += c16amp2(c16sub(ls[k], ul_ch[k]));
  }
  return noise;
#endif
}

/*
 * PUSCH DMRS type 1 frequency-domain interpolation: the filt16_ul_* sequence of nr_pusch_antenna_processing() applied to
 * P = 6 * nb_rb pilots, pilot p = (ls_est[2p] * delay[2p]) >> 8, into ul_ch[0 .. 12 * nb_rb - 1] (zeroed by the caller).
 * Pilot 0 (filt16_ul_p0) and pilots 1, 2 (filt16_ul_p1p2) write at RE 0, the last one (filt16_ul_last) at 2P - 8, and
 * middle pilots 2m+1 and 2m+2 (filt16_ul_middle, 16 taps of 2048) at 4(m - 1). An interior block of 4 REs b, 3 <= b <=
 * 3 nb_rb - 3, thus gets the 8 middle pilots 2b-3 .. 2b+4 with the same weight: the sum of 4 consecutive pilot pairs.
 * Each term is within +-4096, so no partial sum of up to 7 terms saturates and the saturating sequence of the per-pilot
 * calls equals sat16 of the plain sum. The 3 first and 2 last blocks replay the calls in their order, including their
 * writes past the allocation, up to RE 2P + 7.
 */
static inline void nr_pusch_dmrs_type1_interp(const c16_t *ls_est, const c16_t *delay, int nb_rb, c16_t *ul_ch)
{
  static const int16_t tap_p0[16] = {4096, 4096, 4096, 4096, 4096, 4096, 4096, 4096, 0, 0, 0, 0, 0, 0, 0, 0};
  static const int16_t tap_p1p2[16] = {4096, 4096, 4096, 4096, 2048, 2048, 2048, 2048, 2048, 2048, 2048, 2048, 0, 0, 0, 0};
  static const int16_t tap_last[16] = {4096, 4096, 4096, 4096, 8192, 8192, 8192, 8192, 0, 0, 0, 0, 0, 0, 0, 0};
  const int P = 6 * nb_rb, B = P / 2, n_re = 2 * P;
  c16_t pil[P] __attribute__((aligned(64)));
#if defined(__riscv) && defined(__riscv_vector)
  // per pilot pair j (pilots 2j, 2j + 1): the pilots, their tap-2048 terms ge, go and the pair sum q; an interior block b
  // is go[b - 2] + q[b - 1] + q[b] + q[b + 1] + ge[b + 2] (pilots 2b - 3 .. 2b + 4)
  int32_t ger[B], gei[B], gor[B], goi[B], qr[B], qi[B];
  for (int j = 0; j < B;) {
    const size_t vl = __riscv_vsetvl_e32m2(B - j);
    vint32m2_t l0, l1, d0, d1, xr, xi, yr, yi;
    rvv_c16_pick02of4(ls_est + 4 * j, vl, &l0, &l1);
    rvv_c16_pick02of4(delay + 4 * j, vl, &d0, &d1);
    rvv_c16_mul_shift32(l0, d0, 8, vl, &xr, &xi);
    rvv_c16_mul_shift32(l1, d1, 8, vl, &yr, &yi);
    const vint16m1_t x0r = __riscv_vnsra_wx_i16m1(xr, 0, vl), x0i = __riscv_vnsra_wx_i16m1(xi, 0, vl);
    const vint16m1_t x1r = __riscv_vnsra_wx_i16m1(yr, 0, vl), x1i = __riscv_vnsra_wx_i16m1(yi, 0, vl);
    const vuint64m4_t w0 = __riscv_vzext_vf2_u64m4(__riscv_vreinterpret_v_i32m2_u32m2(rvv_c16_pack(x0r, x0i, vl)), vl);
    const vuint64m4_t w1 = __riscv_vzext_vf2_u64m4(__riscv_vreinterpret_v_i32m2_u32m2(rvv_c16_pack(x1r, x1i, vl)), vl);
    __riscv_vse64_v_u64m4((uint64_t *)(pil + 2 * j), __riscv_vor_vv_u64m4(w0, __riscv_vsll_vx_u64m4(w1, 32, vl), vl), vl);
    // nr_chest_tap(x, 2048) = 2 * ((x + 8) >> 4), never saturating
#define TAP2048(x) __riscv_vsll_vx_i32m2(__riscv_vsra_vx_i32m2(__riscv_vwadd_vx_i32m2(x, 8, vl), 4, vl), 1, vl)
    const vint32m2_t g0r = TAP2048(x0r), g0i = TAP2048(x0i), g1r = TAP2048(x1r), g1i = TAP2048(x1i);
#undef TAP2048
    __riscv_vse32_v_i32m2(ger + j, g0r, vl);
    __riscv_vse32_v_i32m2(gei + j, g0i, vl);
    __riscv_vse32_v_i32m2(gor + j, g1r, vl);
    __riscv_vse32_v_i32m2(goi + j, g1i, vl);
    __riscv_vse32_v_i32m2(qr + j, __riscv_vadd_vv_i32m2(g0r, g1r, vl), vl);
    __riscv_vse32_v_i32m2(qi + j, __riscv_vadd_vv_i32m2(g0i, g1i, vl), vl);
    j += vl;
  }
  for (int b = 3; b <= B - 3;) {
    const size_t vl = __riscv_vsetvl_e32m2(B - 2 - b);
#define WSUM(go, q, ge)                                                                                                        \
  __riscv_vadd_vv_i32m2(                                                                                                       \
      __riscv_vadd_vv_i32m2(__riscv_vle32_v_i32m2(go + b - 2, vl), __riscv_vle32_v_i32m2(q + b - 1, vl), vl),                  \
      __riscv_vadd_vv_i32m2(__riscv_vadd_vv_i32m2(__riscv_vle32_v_i32m2(q + b, vl), __riscv_vle32_v_i32m2(q + b + 1, vl), vl), \
                            __riscv_vle32_v_i32m2(ge + b + 2, vl),                                                             \
                            vl),                                                                                               \
      vl)
    const vint32m2_t sr = WSUM(gor, qr, ger), si = WSUM(goi, qi, gei);
#undef WSUM
    const vint32m2_t v = rvv_c16_pack(__riscv_vnclip_wx_i16m1(sr, 0, __RISCV_VXRM_RDN, vl),
                                      __riscv_vnclip_wx_i16m1(si, 0, __RISCV_VXRM_RDN, vl),
                                      vl);
    rvv_c16_store4(ul_ch + 4 * b, v, vl);
    b += vl;
  }
#else
  for (int p = 0; p < P; p++)
    pil[p] = c16mulShift(ls_est[2 * p], delay[2 * p], 8);

  // interior blocks
  if (B >= 6) {
    const int16_t *pf = (const int16_t *)pil;
    int16_t g[2 * P];
    for (int k = 0; k < 2 * P; k++)
      g[k] = nr_chest_tap(pf[k], 2048);
    uint32_t *out = (uint32_t *)ul_ch;
    for (int b = 3; b <= B - 3; b++) {
      const int16_t *w = g + 2 * (2 * b - 3);
      int32_t r = 0, i = 0;
      for (int t = 0; t < 8; t++) {
        r += w[2 * t];
        i += w[2 * t + 1];
      }
      const c16_t v = {.r = (int16_t)(r > INT16_MAX ? INT16_MAX : r < INT16_MIN ? INT16_MIN : r),
                       .i = (int16_t)(i > INT16_MAX ? INT16_MAX : i < INT16_MIN ? INT16_MIN : i)};
      const uint32_t v32 = *(const uint32_t *)&v;
      out[4 * b] = out[4 * b + 1] = out[4 * b + 2] = out[4 * b + 3] = v32;
    }
  }
#endif

  // edge blocks (all blocks if the allocation is too small for an interior), replaying the calls in pilot order
  for (int p = 0; p < P; p++) {
    // pilots 9 .. P-13 only reach interior blocks
    if (B >= 6 && p == 9 && P - 12 > 9)
      p = P - 12;
    const int16_t *tap;
    int off;
    if (p == 0) {
      tap = tap_p0;
      off = 0;
    } else if (p <= 2) {
      tap = tap_p1p2;
      off = 0;
    } else if (p == P - 1) {
      tap = tap_last;
      off = n_re - 8;
    } else {
      tap = NULL;
      off = 4 * ((p - 1) / 2 - 1);
    }
    for (int k = 0; k < 16; k++) {
      const int j = off + k;
      if (B >= 6 && j >= 12 && j < n_re - 8)
        continue;
      const int16_t t = tap ? tap[k] : 2048;
      ul_ch[j].r = nr_chest_sat_add(ul_ch[j].r, nr_chest_tap(pil[p].r, t));
      ul_ch[j].i = nr_chest_sat_add(ul_ch[j].i, nr_chest_tap(pil[p].i, t));
    }
  }
}

#endif
