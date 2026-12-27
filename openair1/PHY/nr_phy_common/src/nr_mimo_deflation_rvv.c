/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 *
 * RISC-V V variant of the fp32 3/4-layer deflation (nr_mimo_deflation.c), whose SIMDe code is slow there: the matched
 * filter and the elimination of nr_mimo_deflation_core.h on GNU C vectors, which GCC lowers to RVV. Built with the FP16
 * layer (nr_lbest_f16.c) and like it twice: 8 lanes for VLEN >= 256, 32 (suffix _v1024) for VLEN >= 1024.
 */
#if defined(__riscv) && defined(__riscv_vector)
#include <riscv_vector.h>
#include <stdbool.h>
#include <string.h>
#include "nr_lbest_f16.h"
#include "nr_compute_llr.h"
#include "common/utils/assertions.h"

#ifdef NRH_N_GENERIC
#define N_RE (NRH_N_GENERIC / 2)
#else
#define N_RE 8
#endif
typedef float dvf __attribute__((vector_size(4 * N_RE)));
typedef int32_t dvi __attribute__((vector_size(4 * N_RE)));

#define DV dvf
#define DM dvi
static inline dvf dv_set1(float x)
{
  return (dvf){} + x;
}
#ifdef __riscv_v_fixed_vlen // -mrvv-vector-bits=zvl
// RVV types of known length: converted from and to the GNU C vectors without going through memory
typedef vfloat32m1_t fixed_f32_t __attribute__((riscv_rvv_vector_bits(__riscv_v_fixed_vlen)));
typedef vint32m1_t fixed_i32_t __attribute__((riscv_rvv_vector_bits(__riscv_v_fixed_vlen)));
static inline dvf dv_max(dvf a, dvf b)
{
  return (dvf)(fixed_f32_t)__riscv_vfmax_vv_f32m1((fixed_f32_t)a, (fixed_f32_t)b, N_RE);
}
static inline dvf dv_min(dvf a, dvf b)
{
  return (dvf)(fixed_f32_t)__riscv_vfmin_vv_f32m1((fixed_f32_t)a, (fixed_f32_t)b, N_RE);
}
static inline dvf dv_sel(dvi m, dvf a, dvf b)
{
  const vbool32_t k = __riscv_vmsne_vx_i32m1_b32((fixed_i32_t)m, 0, N_RE);
  return (dvf)(fixed_f32_t)__riscv_vmerge_vvm_f32m1((fixed_f32_t)b, (fixed_f32_t)a, k, N_RE);
}
static inline dvi dv_rint(dvf x)
{
  return (dvi)(fixed_i32_t)__riscv_vfcvt_x_f_v_i32m1((fixed_f32_t)x, N_RE);
}
#else
#define LANES(r, expr)           \
  for (int i = 0; i < N_RE; i++) \
    r[i] = (expr);
static inline dvf dv_max(dvf a, dvf b)
{
  dvf r;
  LANES(r, a[i] > b[i] ? a[i] : b[i])
  return r;
}
static inline dvf dv_min(dvf a, dvf b)
{
  dvf r;
  LANES(r, a[i] < b[i] ? a[i] : b[i])
  return r;
}
static inline dvf dv_sel(dvi m, dvf a, dvf b)
{
  dvf r;
  LANES(r, m[i] ? a[i] : b[i])
  return r;
}
static inline dvi dv_rint(dvf x)
{
  dvi r;
  __riscv_vse32_v_i32m1((int32_t *)&r, __riscv_vfcvt_x_f_v_i32m1(__riscv_vle32_v_f32m1((const float *)&x, N_RE), N_RE), N_RE);
  return r;
}
#endif
#define DV_SET1(x) dv_set1(x)
#define DV_ADD(a, b) ((a) + (b))
#define DV_SUB(a, b) ((a) - (b))
#define DV_MUL(a, b) ((a) * (b))
#define DV_DIV(a, b) ((a) / (b))
#define DV_MAX(a, b) dv_max(a, b)
#define DV_MIN(a, b) dv_min(a, b)
#define DV_LT(a, b) ((a) < (b))
#define DV_SEL(m, a, b) dv_sel(m, a, b)
#define DM_ANDNOT(a, b) ((a) & ~(b))
#define DV_PIVOT_MIN 1e-3f
#include "nr_mimo_deflation_core.h"

static inline dcv_t load_c16(const c16_t *p)
{
  dvi v;
  memcpy(&v, p, sizeof(v));
  return (dcv_t){__builtin_convertvector((v << 16) >> 16, dvf), __builtin_convertvector(v >> 16, dvf)};
}

// to nearest, saturated to int16
static inline dvi round16(dvf x)
{
  return dv_rint(dv_min(dv_max(x, dv_set1(-32768.0f)), dv_set1(32767.0f)));
}

static inline void store_c16(c16_t *p, dvi re, dvi im)
{
  const dvi v = (re & 0xffff) | (im << 16);
  memcpy(p, &v, sizeof(v));
}

static inline __attribute__((always_inline)) void deflate_block(int nl,
                                                                int nb_rx,
                                                                uint32_t bl,
                                                                uint32_t re,
                                                                const c16_t *rx,
                                                                const c16_t *ch,
                                                                const c16_t *cpe,
                                                                dvf scale,
                                                                dvf lambda,
                                                                const int16_t n1[4],
                                                                const nr_deflated_2layer_t out[],
                                                                uint32_t re_out)
{
  dmimo_t m = {0};
  for (int a = 0; a < nb_rx; a++) {
    const dcv_t y = load_c16(&rx[a * bl + re]);
    dcv_t h[4];
    for (int l = 0; l < nl; l++)
      h[l] = load_c16(&ch[(l * nb_rx + a) * bl + re]);
    for (int l = 0; l < nl; l++) {
      m.z[l].r = m.z[l].r + h[l].r * y.r + h[l].i * y.i;
      m.z[l].i = m.z[l].i + h[l].r * y.i - h[l].i * y.r;
      m.p[l] = m.p[l] + h[l].r * h[l].r + h[l].i * h[l].i;
      for (int k = l + 1; k < nl; k++) {
        m.g[l][k].r = m.g[l][k].r + h[l].r * h[k].r + h[l].i * h[k].i;
        m.g[l][k].i = m.g[l][k].i + h[l].r * h[k].i - h[l].i * h[k].r;
      }
    }
  }
  for (int l = 0; l < nl; l++) {
    if (cpe) { // PTRS phase error, on the channel: conj(h cpe) y
      const float cr = cpe->r / 32768.0f, ci = cpe->i / 32768.0f;
      const dcv_t z = m.z[l];
      m.z[l] = (dcv_t){z.r * cr + z.i * ci, z.i * cr - z.r * ci};
    }
    m.z[l] = dc_scale(m.z[l], scale);
    m.p[l] = m.p[l] * scale;
    for (int k = l + 1; k < nl; k++)
      m.g[l][k] = dc_scale(m.g[l][k], scale);
  }
  dvf sum = m.p[0] + m.p[1] + m.p[2];
  if (nl == 4)
    sum = sum + m.p[3];
  const dvf lame = lambda + sum * (NR_DEFLATION_CSI_EPS / nl);
#pragma GCC unroll 4
  for (int t = 0; t < nl; t++) {
    const dpair_t s = ddeflate(nl, t, &m, lame);
    const nr_deflated_2layer_t *o = &out[t];
    const dvi gt = round16(s.pt), gd = round16(s.pd);
    const dvi mt = (gt * n1[t] + (1 << 14)) >> 15, md = (gd * n1[t] + (1 << 14)) >> 15;
    store_c16(&o->z[0][re_out], round16(s.zt.r), round16(s.zt.i));
    store_c16(&o->z[1][re_out], round16(s.zd.r), round16(s.zd.i));
    store_c16(&o->rho[re_out], round16(s.rtd.r), round16(s.rtd.i));
    store_c16(&o->g[0][re_out], gt, gt);
    store_c16(&o->g[1][re_out], gd, gd);
    store_c16(&o->mag[0][re_out], mt, mt);
    store_c16(&o->mag[1][re_out], md, md);
  }
}

#define CAT_(a, b) a##b
#define CAT(a, b) CAT_(a, b)
#ifdef NRH_SUFFIX
#define PUB(f) CAT(f, NRH_SUFFIX)
#else
#define PUB(f) f
#endif
#ifdef NRH_FWD
bool nr_mimo_deflate_rvv_v1024(int,
                               int,
                               uint32_t,
                               uint32_t,
                               const c16_t *,
                               const c16_t *,
                               c16_t,
                               int,
                               const uint8_t[],
                               float,
                               const nr_deflated_2layer_t[]);
#endif

bool PUB(nr_mimo_deflate_rvv)(int nl,
                              int nb_rx,
                              uint32_t length,
                              uint32_t buffer_length,
                              const c16_t *rx,
                              const c16_t *ch,
                              c16_t cpe,
                              int output_shift,
                              const uint8_t mod_orders[],
                              float lambda,
                              const nr_deflated_2layer_t out[])
{
  const size_t vlen = 8 * __riscv_vsetvlmax_e8m1(); // per call: a process can run on cores of different VLEN
#ifdef NRH_FWD
  if (vlen >= 1024)
    return nr_mimo_deflate_rvv_v1024(nl, nb_rx, length, buffer_length, rx, ch, cpe, output_shift, mod_orders, lambda, out);
#endif
#ifdef __riscv_v_fixed_vlen
  if (vlen != __riscv_v_fixed_vlen)
    return false;
#else
  if (vlen < 32 * N_RE)
    return false;
#endif
  AssertFatal(nl == 3 || nl == 4, "deflation of %d layers not supported\n", nl);
  int16_t n1[4] = {0};
  for (int l = 0; l < nl; l++)
    n1[l] = nr_deflation_mag(mod_orders[l]);
  const c16_t *rotation = cpe.r == INT16_MAX && cpe.i == 0 ? NULL : &cpe;
  const dvf scale = dv_set1(1.0f / (float)(1 << output_shift)), lam = dv_set1(lambda);
  uint32_t re = 0;
  // constant nl: the layer selection and the loops are resolved at compile time
  if (nl == 3)
    for (; re + N_RE <= length; re += N_RE)
      deflate_block(3, nb_rx, buffer_length, re, rx, ch, rotation, scale, lam, n1, out, re);
  else
    for (; re + N_RE <= length; re += N_RE)
      deflate_block(4, nb_rx, buffer_length, re, rx, ch, rotation, scale, lam, n1, out, re);
  if (re < length) {
    c16_t in[(1 + nl) * nb_rx][N_RE];
    nr_deflation_tail(nl, nb_rx, length - re, buffer_length, &rx[re], &ch[re], N_RE, in[0]);
    if (nl == 3)
      deflate_block(3, nb_rx, N_RE, 0, in[0], in[nb_rx], rotation, scale, lam, n1, out, re);
    else
      deflate_block(4, nb_rx, N_RE, 0, in[0], in[nb_rx], rotation, scale, lam, n1, out, re);
  }
  return true;
}
#endif
