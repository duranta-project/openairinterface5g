/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 *
 * Deflation of the 3/4-layer MIMO detection problem to 2 layers (nr_mimo_deflation.h), written once against the width
 * abstraction of nr_lbest_simd_width.h and compiled once per vector width like nr_lbest_simd.c. The arithmetic is fp32:
 * the products of the int16 Gram entries need more than 16 bits when the projected layers are nearly collinear.
 */
#include "nr_lbest_simd.h"
#include "nr_compute_llr.h"
#include "PHY/impl_defs_top.h"
#include "common/utils/assertions.h"

#ifndef NRLB_W
#error "NRLB_W must be defined (128, 256 or 512)"
#endif

#if NRLB_W != 512 || (defined(__AVX512BW__) && defined(__AVX512VL__) && defined(__AVX512F__))
#if NRLB_W == 512
#include <simde/x86/avx512.h>
#endif
#include "nr_lbest_simd_width.h"

typedef struct {
  NRLB_VF r, i;
} cvf_t;

#define VADD(a, b) NRLB_MM(add_ps)(a, b)
#define VSUB(a, b) NRLB_MM(sub_ps)(a, b)
#define VMUL(a, b) NRLB_MM(mul_ps)(a, b)

static inline cvf_t load_c(const c16_t *p)
{
  const NRLB_VI v = NRLB_LOADU(p);
  return (cvf_t){NRLB_MM(cvtepi32_ps)(NRLB_MM(srai_epi32)(NRLB_MM(slli_epi32)(v, 16), 16)),
                 NRLB_MM(cvtepi32_ps)(NRLB_MM(srai_epi32)(v, 16))};
}

// float -> int32 in the int16 range (clamped first: out-of-range conversions differ between x86 and NEON)
static inline NRLB_VI cvt_sat(NRLB_VF x)
{
  const NRLB_VF lo = NRLB_MM(set1_ps)(-32768.0f), hi = NRLB_MM(set1_ps)(32767.0f);
  return NRLB_MM(cvtps_epi32)(NRLB_MM(min_ps)(NRLB_MM(max_ps)(x, lo), hi));
}

static inline NRLB_VI pack_c(NRLB_VF r, NRLB_VF i)
{
  return NRLB_OR(NRLB_AND(cvt_sat(r), NRLB_MM(set1_epi32)(0xffff)), NRLB_MM(slli_epi32)(cvt_sat(i), 16));
}

// m ? a : b
static inline NRLB_VF sel(NRLB_VI m, NRLB_VF a, NRLB_VF b)
{
  return NRLB_CASTSI_PS(NRLB_BLENDV(NRLB_CASTPS_SI(b), NRLB_CASTPS_SI(a), m));
}

static inline cvf_t sel_c(NRLB_VI m, cvf_t a, cvf_t b)
{
  return (cvf_t){sel(m, a.r, b.r), sel(m, a.i, b.i)};
}

static inline cvf_t conj_c(cvf_t a)
{
  return (cvf_t){a.r, VSUB(NRLB_MM(setzero_ps)(), a.i)};
}

static inline cvf_t scale_c(cvf_t a, NRLB_VF s)
{
  return (cvf_t){VMUL(a.r, s), VMUL(a.i, s)};
}

static inline NRLB_VF abs2(cvf_t a)
{
  return VADD(VMUL(a.r, a.r), VMUL(a.i, a.i));
}

// a - b c
static inline cvf_t submul(cvf_t a, cvf_t b, cvf_t c)
{
  return (cvf_t){VSUB(a.r, VSUB(VMUL(b.r, c.r), VMUL(b.i, c.i))), VSUB(a.i, VADD(VMUL(b.r, c.i), VMUL(b.i, c.r)))};
}

// a - b conj(c)
static inline cvf_t submul_conj(cvf_t a, cvf_t b, cvf_t c)
{
  return (cvf_t){VSUB(a.r, VADD(VMUL(b.r, c.r), VMUL(b.i, c.i))), VSUB(a.i, VSUB(VMUL(b.i, c.r), VMUL(b.r, c.i)))};
}

// target t, kept layer d, projected layer c
typedef struct {
  cvf_t zt, zd, rtd;
  NRLB_VF pt, pd;
} pair_t;

// projects layer c out of the pair: rtc = h_t^H h_c, rdc = h_d^H h_c, pc the regularized energy of c
static inline void project(pair_t *s, cvf_t zc, cvf_t rtc, cvf_t rdc, NRLB_VF pc)
{
  const NRLB_VF q = NRLB_MM(div_ps)(NRLB_MM(set1_ps)(1.0f), NRLB_MM(max_ps)(pc, NRLB_MM(set1_ps)(1.0f)));
  const cvf_t wt = scale_c(rtc, q), wd = scale_c(rdc, q);
  s->zt = submul(s->zt, wt, zc);
  s->zd = submul(s->zd, wd, zc);
  s->rtd = submul_conj(s->rtd, wt, rdc);
  s->pt = VSUB(s->pt, VMUL(abs2(rtc), q));
  s->pd = VSUB(s->pd, VMUL(abs2(rdc), q));
}

static inline void deflate_block(int nl,
                                 int t,
                                 uint32_t re,
                                 const c16_t *const z[],
                                 const c16_t *const rho[],
                                 int16_t n1,
                                 float lambda,
                                 const nr_deflated_2layer_t *out,
                                 uint32_t re_out)
{
  // interfering layers in increasing order
  int n[3], nn = 0;
  for (int l = 0; l < nl; l++)
    if (l != t)
      n[nn++] = l;

  pair_t s = {.zt = load_c(&z[t][re]), .pt = load_c(&rho[t * nl + t][re]).r};
  cvf_t zn[3], rt[3];
  NRLB_VF p[3], sum = s.pt;
  for (int k = 0; k < nn; k++) {
    zn[k] = load_c(&z[n[k]][re]);
    rt[k] = load_c(&rho[t * nl + n[k]][re]);
    p[k] = load_c(&rho[n[k] * nl + n[k]][re]).r;
    sum = VADD(sum, p[k]);
  }
  // noise and channel estimation error, as the 2-layer seeds
  const NRLB_VF lame = VADD(NRLB_MM(set1_ps)(lambda), VMUL(sum, NRLB_MM(set1_ps)(NR_2LAYER_CSI_EPS / nl)));
  const cvf_t r01 = load_c(&rho[n[0] * nl + n[1]][re]);

  if (nl == 3) {
    const NRLB_VI m = NRLB_CMPPS_SI(p[0], p[1], SIMDE_CMP_LT_OQ); // project 0, keep 1
    s.zd = sel_c(m, zn[1], zn[0]);
    s.rtd = sel_c(m, rt[1], rt[0]);
    s.pd = sel(m, p[1], p[0]);
    project(&s, sel_c(m, zn[0], zn[1]), sel_c(m, rt[0], rt[1]), sel_c(m, conj_c(r01), r01), VADD(sel(m, p[0], p[1]), lame));
  } else {
    const cvf_t r02 = load_c(&rho[n[0] * nl + n[2]][re]), r12 = load_c(&rho[n[1] * nl + n[2]][re]);
    const NRLB_VF q0 = VADD(p[0], lame), q1 = VADD(p[1], lame), q2 = VADD(p[2], lame);
    // determinant of the projected pair when layer k is kept
    const NRLB_VF det0 = VSUB(VMUL(q1, q2), abs2(r12));
    const NRLB_VF det1 = VSUB(VMUL(q0, q2), abs2(r02));
    const NRLB_VF det2 = VSUB(VMUL(q0, q1), abs2(r01));
    const NRLB_VI m2 = NRLB_CMPPS_SI(det2, NRLB_MM(min_ps)(det0, det1), SIMDE_CMP_LT_OQ);
    const NRLB_VI m0 = NRLB_ANDNOT(m2, NRLB_CMPPS_SI(det0, det1, SIMDE_CMP_LT_OQ));
    // projected layers a < b, kept layer d
    s.zd = sel_c(m0, zn[0], sel_c(m2, zn[2], zn[1]));
    s.rtd = sel_c(m0, rt[0], sel_c(m2, rt[2], rt[1]));
    s.pd = sel(m0, p[0], sel(m2, p[2], p[1]));
    const cvf_t za = sel_c(m0, zn[1], zn[0]), rta = sel_c(m0, rt[1], rt[0]);
    const cvf_t zb = sel_c(m2, zn[1], zn[2]), rtb = sel_c(m2, rt[1], rt[2]);
    const cvf_t rda = sel_c(m0, r01, conj_c(sel_c(m2, r02, r01)));
    const cvf_t rdb = sel_c(m0, r02, sel_c(m2, conj_c(r12), r12));
    const cvf_t rab = sel_c(m0, r12, sel_c(m2, r01, r02));
    const NRLB_VF qa = sel(m0, q1, q0), qb = sel(m2, q1, q2);
    // project a out of layer b as well, then b out of the pair
    const NRLB_VF q = NRLB_MM(div_ps)(NRLB_MM(set1_ps)(1.0f), NRLB_MM(max_ps)(qa, NRLB_MM(set1_ps)(1.0f)));
    const cvf_t wb = scale_c(conj_c(rab), q); // rho_ba / qa
    const cvf_t zb1 = submul(zb, wb, za);
    const cvf_t rtb1 = submul_conj(rtb, rta, wb), rdb1 = submul_conj(rdb, rda, wb);
    const NRLB_VF qb1 = VSUB(qb, VMUL(abs2(rab), q));
    project(&s, za, rta, rda, qa);
    project(&s, zb1, rtb1, rdb1, qb1);
  }

  const NRLB_VF zero = NRLB_MM(setzero_ps)();
  const NRLB_VF pt = NRLB_MM(max_ps)(s.pt, zero), pd = NRLB_MM(max_ps)(s.pd, zero);
  const NRLB_VI gt = pack_c(pt, pt), gd = pack_c(pd, pd);
  NRLB_STOREU(&out->z[0][re_out], pack_c(s.zt.r, s.zt.i));
  NRLB_STOREU(&out->z[1][re_out], pack_c(s.zd.r, s.zd.i));
  NRLB_STOREU(&out->rho[re_out], pack_c(s.rtd.r, s.rtd.i));
  NRLB_STOREU(&out->g[0][re_out], gt);
  NRLB_STOREU(&out->g[1][re_out], gd);
  if (n1) {
    NRLB_STOREU(&out->mag[0][re_out], NRLB_MM(mulhrs_epi16)(gt, NRLB_MM(set1_epi16)(n1)));
    NRLB_STOREU(&out->mag[1][re_out], NRLB_MM(mulhrs_epi16)(gd, NRLB_MM(set1_epi16)(n1)));
  }
}

void NRLB_NAME(nr_mimo_deflate)(int nl,
                                int target,
                                uint32_t length,
                                const c16_t *const z[],
                                const c16_t *const rho[],
                                int mod_order,
                                float lambda,
                                const nr_deflated_2layer_t *out)
{
  AssertFatal(nl == 3 || nl == 4, "deflation of %d layers not supported\n", nl);
  const int16_t n1 = mod_order == 4 ? QAM16_n1 : mod_order == 6 ? QAM64_n1 : mod_order == 8 ? QAM256_n1 : 0;
  uint32_t re = 0;
  // constant nl: the layer selection and the loops are resolved at compile time
  if (nl == 3)
    for (; re + NRLB_N_RE <= length; re += NRLB_N_RE)
      deflate_block(3, target, re, z, rho, n1, lambda, out, re);
  else
    for (; re + NRLB_N_RE <= length; re += NRLB_N_RE)
      deflate_block(4, target, re, z, rho, n1, lambda, out, re);

  const uint32_t rem = length - re;
  if (rem == 0)
    return;
  c16_t in[4 + 16][NRLB_N_RE] = {0}, res[7][NRLB_N_RE];
  const c16_t *zp[4], *rp[16];
  for (int l = 0; l < nl; l++)
    zp[l] = memcpy(in[l], &z[l][re], rem * sizeof(c16_t));
  for (int l = 0; l < nl * nl; l++)
    rp[l] = memcpy(in[4 + l], &rho[l][re], rem * sizeof(c16_t));
  const nr_deflated_2layer_t o = {{res[0], res[1]}, {res[2], res[3]}, {res[4], res[5]}, res[6]};
  deflate_block(nl, target, 0, zp, rp, n1, lambda, &o, 0);
  for (int k = 0; k < 2; k++) {
    memcpy(&out->z[k][re], o.z[k], rem * sizeof(c16_t));
    memcpy(&out->g[k][re], o.g[k], rem * sizeof(c16_t));
    if (n1)
      memcpy(&out->mag[k][re], o.mag[k], rem * sizeof(c16_t));
  }
  memcpy(&out->rho[re], o.rho, rem * sizeof(c16_t));
}
#endif
