/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 *
 * Elimination step of the 3/4-layer deflation (nr_mimo_deflation.h), written once against a small vector layer: fp32
 * (nr_mimo_deflation.c) and FP16 (nr_lbest_f16.c), and for the GPU (gpu/opencl/nr_deflation.cl). The including file defines DV (vector), DM (mask), DV_SET1, DV_ADD,
 * DV_SUB, DV_MUL, DV_DIV, DV_MAX, DV_MIN, DV_LT, DV_SEL(m, a, b) = m ? a : b, DM_ANDNOT(a, b) = a & ~b, and DV_PIVOT_MIN,
 * a pivot below any that carries signal (REs that are zero in all inputs).
 */

#ifndef __OPENCL_VERSION__ // also the source of the OpenCL kernels (gpu/opencl/nr_deflation.cl)
#include <string.h>
#include "PHY/impl_defs_top.h"

// first QAM threshold, as the magnitudes of nr_mrc_1layer
static inline int16_t nr_deflation_mag(int mod_order)
{
  return mod_order == 4 ? QAM16_n1 : mod_order == 6 ? QAM64_n1 : mod_order == 8 ? QAM256_n1 : 0;
}

// the last n < width REs of the inputs, zero-padded: in = rx [nb_rx][width], then ch [nl][nb_rx][width]
static inline void nr_deflation_tail(int nl,
                                     int nb_rx,
                                     uint32_t n,
                                     uint32_t buffer_length,
                                     const c16_t *rx,
                                     const c16_t *ch,
                                     uint32_t width,
                                     c16_t *in)
{
  memset(in, 0, (1 + nl) * nb_rx * width * sizeof(*in));
  for (int a = 0; a < nb_rx; a++)
    memcpy(&in[a * width], &rx[a * buffer_length], n * sizeof(*in));
  for (int a = 0; a < nl * nb_rx; a++)
    memcpy(&in[(nb_rx + a) * width], &ch[a * buffer_length], n * sizeof(*in));
}
#endif

typedef struct {
  DV r, i;
} dcv_t;

static inline dcv_t dc_sel(DM m, dcv_t a, dcv_t b)
{
  return (dcv_t){DV_SEL(m, a.r, b.r), DV_SEL(m, a.i, b.i)};
}

static inline dcv_t dc_conj(dcv_t a)
{
  return (dcv_t){a.r, DV_SUB(DV_SET1(0.0f), a.i)};
}

static inline dcv_t dc_scale(dcv_t a, DV s)
{
  return (dcv_t){DV_MUL(a.r, s), DV_MUL(a.i, s)};
}

static inline DV dc_abs2(dcv_t a)
{
  return DV_ADD(DV_MUL(a.r, a.r), DV_MUL(a.i, a.i));
}

// a - b c
static inline dcv_t dc_submul(dcv_t a, dcv_t b, dcv_t c)
{
  return (dcv_t){DV_SUB(a.r, DV_SUB(DV_MUL(b.r, c.r), DV_MUL(b.i, c.i))), DV_SUB(a.i, DV_ADD(DV_MUL(b.r, c.i), DV_MUL(b.i, c.r)))};
}

// a - b conj(c)
static inline dcv_t dc_submul_conj(dcv_t a, dcv_t b, dcv_t c)
{
  return (dcv_t){DV_SUB(a.r, DV_ADD(DV_MUL(b.r, c.r), DV_MUL(b.i, c.i))), DV_SUB(a.i, DV_SUB(DV_MUL(b.i, c.r), DV_MUL(b.r, c.i)))};
}

// N-layer problem of one vector of REs: matched filters, Gram diagonal, Gram above the diagonal (g[i][j], i < j)
typedef struct {
  dcv_t z[4];
  DV p[4];
  dcv_t g[4][4];
} dmimo_t;

// target t, kept layer d
typedef struct {
  dcv_t zt, zd, rtd;
  DV pt, pd;
} dpair_t;

static inline DV dinv(DV p)
{
  return DV_DIV(DV_SET1(1.0f), DV_MAX(p, DV_SET1(DV_PIVOT_MIN)));
}

// projects layer c out of the pair: rtc = h_t^H h_c, rdc = h_d^H h_c, pc the regularized energy of c
static inline void dproject(dpair_t *s, dcv_t zc, dcv_t rtc, dcv_t rdc, DV pc)
{
  const DV q = dinv(pc);
  const dcv_t wt = dc_scale(rtc, q), wd = dc_scale(rdc, q);
  s->zt = dc_submul(s->zt, wt, zc);
  s->zd = dc_submul(s->zd, wd, zc);
  s->rtd = dc_submul_conj(s->rtd, wt, rdc);
  s->pt = DV_SUB(s->pt, DV_MUL(dc_abs2(rtc), q));
  s->pd = DV_SUB(s->pd, DV_MUL(dc_abs2(rdc), q));
}

// h_i^H h_j, i != j
static inline dcv_t dgram(const dmimo_t *m, int i, int j)
{
  return i < j ? m->g[i][j] : dc_conj(m->g[j][i]);
}

// 2-layer problem of target t; lame: noise and channel estimation error, as the 2-layer seeds
static inline __attribute__((always_inline)) dpair_t ddeflate(int nl, int t, const dmimo_t *m, DV lame)
{
  // interfering layers in increasing order
  const int n0 = t == 0 ? 1 : 0, n1 = t <= 1 ? 2 : 1, n2 = t <= 2 ? 3 : 2;
  dpair_t s = {.zt = m->z[t], .pt = m->p[t]};
  const dcv_t zn[2] = {m->z[n0], m->z[n1]}, rt[2] = {dgram(m, t, n0), dgram(m, t, n1)};
  const DV p[2] = {m->p[n0], m->p[n1]};
  const dcv_t r01 = m->g[n0][n1];

  if (nl == 3) {
    const DM m0 = DV_LT(p[0], p[1]); // project 0, keep 1
    s.zd = dc_sel(m0, zn[1], zn[0]);
    s.rtd = dc_sel(m0, rt[1], rt[0]);
    s.pd = DV_SEL(m0, p[1], p[0]);
    dproject(&s,
             dc_sel(m0, zn[0], zn[1]),
             dc_sel(m0, rt[0], rt[1]),
             dc_sel(m0, dc_conj(r01), r01),
             DV_ADD(DV_SEL(m0, p[0], p[1]), lame));
  } else {
    const dcv_t z2 = m->z[n2], rt2 = dgram(m, t, n2), r02 = m->g[n0][n2], r12 = m->g[n1][n2];
    const DV p2 = m->p[n2];
    const DV q0 = DV_ADD(p[0], lame), q1 = DV_ADD(p[1], lame), q2 = DV_ADD(p2, lame);
    // determinant of the projected pair when layer k is kept
    const DV det0 = DV_SUB(DV_MUL(q1, q2), dc_abs2(r12));
    const DV det1 = DV_SUB(DV_MUL(q0, q2), dc_abs2(r02));
    const DV det2 = DV_SUB(DV_MUL(q0, q1), dc_abs2(r01));
    const DM m2 = DV_LT(det2, DV_MIN(det0, det1));
    const DM m0 = DM_ANDNOT(DV_LT(det0, det1), m2);
    // projected layers a < b, kept layer d
    s.zd = dc_sel(m0, zn[0], dc_sel(m2, z2, zn[1]));
    s.rtd = dc_sel(m0, rt[0], dc_sel(m2, rt2, rt[1]));
    s.pd = DV_SEL(m0, p[0], DV_SEL(m2, p2, p[1]));
    const dcv_t za = dc_sel(m0, zn[1], zn[0]), rta = dc_sel(m0, rt[1], rt[0]);
    const dcv_t zb = dc_sel(m2, zn[1], z2), rtb = dc_sel(m2, rt[1], rt2);
    const dcv_t rda = dc_sel(m0, r01, dc_conj(dc_sel(m2, r02, r01)));
    const dcv_t rdb = dc_sel(m0, r02, dc_sel(m2, dc_conj(r12), r12));
    const dcv_t rab = dc_sel(m0, r12, dc_sel(m2, r01, r02));
    const DV qa = DV_SEL(m0, q1, q0), qb = DV_SEL(m2, q1, q2);
    // project a out of layer b as well, then b out of the pair
    const DV q = dinv(qa);
    const dcv_t wb = dc_scale(dc_conj(rab), q); // rho_ba / qa
    const dcv_t zb1 = dc_submul(zb, wb, za);
    const dcv_t rtb1 = dc_submul_conj(rtb, rta, wb), rdb1 = dc_submul_conj(rdb, rda, wb);
    const DV qb1 = DV_SUB(qb, DV_MUL(dc_abs2(rab), q));
    dproject(&s, za, rta, rda, qa);
    dproject(&s, zb1, rtb1, rdb1, qb1);
  }
  s.pt = DV_MAX(s.pt, DV_SET1(0.0f));
  s.pd = DV_MAX(s.pd, DV_SET1(0.0f));
  return s;
}
