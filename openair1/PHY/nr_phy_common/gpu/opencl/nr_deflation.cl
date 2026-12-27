/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 *
 * 3- and 4-layer inner RX in OpenCL: the deflation of every target layer to a 2-layer problem (nr_mimo_deflation.h),
 * then the 2-layer detectors. The deflation is linear in the received symbols and depends on the channel estimate alone,
 * which the symbols of a slot share. Three passes: each estimate to filters, with the elimination of the CPU
 * (nr_mimo_deflation_core.h) in fp32; the filters applied to each symbol (both programs -DNRD_NL=3|4); the detectors
 * (programs -DNRH_DEFLATED with the NRH_NB / NRH_DET of the 2-layer ones; QPSK / 16QAM: nr_irx_int.cl).
 * The cancellation of the projected layers is in the filters: no rounding of the matched filter before it, and the
 * 2-layer problem stays in FP16. The LLRs are close to those of nr_compute_deflated_llr, not equal.
 *
 * Filters flt of estimate c, target layer t: nb_rx + 1 rows of half4 over the allocation REs, for each antenna a the
 * coefficients of z0 and z1 (z = sum f_a y_a), then (rho.re, rho.im, g0, g1): h0^H h1 and the Gram diagonal.
 * 2-layer problem def of symbol k, target layer t, RE: half8 (z0, z1, rho, g0, g1), in the int16 units of output_shift.
 * One row per quantity: neighbouring work-items read neighbouring values.
 */

#ifdef NRD_NL
static inline float nrd_dot(short2 a, short2 b) // Re{conj(a) b}
{
  return convert_float((int)a.x * b.x + (int)a.y * b.y);
}
static inline float nrd_dotr(short2 a, short2 b) // Im{conj(a) b}
{
  return convert_float((int)a.x * b.y - (int)a.y * b.x);
}

// work-items [allocation RE, estimate NRD_NL + target layer]; first: a symbol of each estimate
__kernel void nr_deflation_filters(__global const nrh_sym_t *sym,
                                   __global const short2 *ch,
                                   __global half4 *flt,
                                   int nb_rx,
                                   float lambda,
                                   int output_shift,
                                   uint stride,
                                   uint4 first)
{
  const uint re = get_global_id(0), c = get_global_id(1) / NRD_NL;
  const int t = get_global_id(1) % NRD_NL;
  __global const nrh_sym_t *dg = &sym[c == 0 ? first.x : c == 1 ? first.y : c == 2 ? first.z : first.w];
  const uint bl = dg->ch_stride;
  if (re >= bl)
    return;
  ch += dg->ch + re;
// the target layer, then the others in increasing order: target 0 of ddeflate()
#define NRD_LAYER(l) ((l) == 0 ? t : (l) <= t ? (l)-1 : (l))
  dmimo_t m;
#pragma unroll
  for (int l = 0; l < NRD_NL; l++) {
    m.p[l] = 0.0f;
#pragma unroll
    for (int j = l + 1; j < NRD_NL; j++)
      m.g[l][j] = (dcv_t){0.0f, 0.0f};
  }
  for (int a = 0; a < nb_rx; a++) { // exact 32-bit products, summed in fp32
    short2 h[NRD_NL];
#pragma unroll
    for (int l = 0; l < NRD_NL; l++)
      h[l] = ch[(NRD_LAYER(l) * nb_rx + a) * bl];
#pragma unroll
    for (int l = 0; l < NRD_NL; l++) {
      m.p[l] += nrd_dot(h[l], h[l]);
#pragma unroll
      for (int j = l + 1; j < NRD_NL; j++) {
        m.g[l][j].r += nrd_dot(h[l], h[j]);
        m.g[l][j].i += nrd_dotr(h[l], h[j]);
      }
    }
  }
  const float scale = as_float((127 - output_shift) << 23);
#pragma unroll
  for (int l = 0; l < NRD_NL; l++) {
    m.p[l] *= scale;
#pragma unroll
    for (int j = l + 1; j < NRD_NL; j++)
      m.g[l][j] = dc_scale(m.g[l][j], scale);
  }
  float sum = m.p[0] + m.p[1] + m.p[2];
#if NRD_NL == 4
  sum += m.p[3];
#endif
  const float lame = lambda + sum * (NR_DEFLATION_CSI_EPS / NRD_NL);
  __global half4 *f = flt + (c * NRD_NL + t) * (nb_rx + 1) * stride + re;
  dpair_t s;
  for (int a = 0; a < nb_rx; a++) { // the matched filters of y = the unit vector of antenna a: conj(h)
#pragma unroll
    for (int l = 0; l < NRD_NL; l++) {
      const float2 h = convert_float2(ch[(NRD_LAYER(l) * nb_rx + a) * bl]) * scale;
      m.z[l] = (dcv_t){h.x, -h.y};
    }
    s = ddeflate(NRD_NL, 0, &m, lame);
    f[a * stride] = convert_half4((float4)(s.zt.r, s.zt.i, s.zd.r, s.zd.i));
  }
  f[nb_rx * stride] = convert_half4(clamp((float4)(s.rtd.r, s.rtd.i, s.pt, s.pd), -65504.0f, 65504.0f));
}

// the filters applied to the symbols, all the layers of a RE; work-items [RE, symbol]
__kernel void nr_deflation_apply(__global const nrh_sym_t *sym,
                                 __global const short2 *rx,
                                 __global const ushort *map,
                                 __global const half4 *flt,
                                 __global half8 *def,
                                 int nb_rx,
                                 uint stride)
{
  const uint re = get_global_id(0), k = get_global_id(1);
  __global const nrh_sym_t *dg = &sym[k];
  if (re >= dg->length)
    return;
  const uint cre = dg->map == NRH_NO_MAP ? re : map[dg->map + re];
  rx += dg->direct ? cre : re;
  const uint row = (nb_rx + 1) * stride;
  flt += dg->flt * NRD_NL * row + cre;
  def += k * NRD_NL * stride + re;
  half4 z[NRD_NL];
#pragma unroll
  for (int t = 0; t < NRD_NL; t++)
    z[t] = (half4)(0.0f);
  for (int a = 0; a < nb_rx; a++) {
    const half2 y = convert_half2(rx[dg->rx[a]]);
#pragma unroll
    for (int t = 0; t < NRD_NL; t++) {
      const half4 c = flt[t * row + a * stride];
      z[t] = mad((half4)(-c.y, c.x, -c.w, c.z), y.yyyy, mad(c, y.xxxx, z[t]));
    }
  }
  const short2 cpe = dg->cpe;
  const int rot = !(cpe.x == 32767 && cpe.y == 0);
  const half2 r = convert_half2(convert_float2(cpe) / 32768.0f);
#pragma unroll
  for (int t = 0; t < NRD_NL; t++) {
    if (rot) // PTRS phase error: conj(cpe) z
      z[t] = mad(z[t], r.xxxx, (half4)(z[t].y, -z[t].x, z[t].w, -z[t].z) * r.y);
    def[t * stride] = (half8)(z[t], flt[t * row + nb_rx * stride]);
  }
}
#endif

#ifdef NRH_DEFLATED
// the 2-layer problem rescaled (max(P0, P1) in [8, 16)): f = z0r z0i z1r z1i P0 P1 rr ri; the LLR scale and lambda
static inline void nrd_rescale(half8 v, float lambda, hv f[8], hsc *inv, hv *lam)
{
  const hi k = nrh_rescale_exp(v.s6, v.s7);
  v *= hv_pow2(k);
  f[0] = v.s0;
  f[1] = v.s1;
  f[2] = v.s2;
  f[3] = v.s3;
  f[4] = v.s6;
  f[5] = v.s7;
  f[6] = v.s4;
  f[7] = v.s5;
  *inv = nrh_llr_scale(k);
  *lam = hv_lam(lambda, k);
}

static inline void nrd_seed(half8 v, float lambda, hsc *inv, nrh_seed_t *s)
{
  hv f[8], lam;
  nrd_rescale(v, lambda, f, inv, &lam);
  nrh_seed(f[0], f[1], f[2], f[3], f[4], f[5], f[6], f[7], lam, NRH_NB, s);
}

// Single pass, work-items [RE, layer, symbol]: the full grid (NRH_DET 1) or the linear MMSE (NRH_DET 2)
__kernel void nr_deflated_f16(__global const nrh_sym_t *sym,
                              __global const half8 *def,
                              __global const uint *scr,
                              __global short *out,
                              int nl,
                              float lambda,
                              uint stride)
{
  const uint re = get_global_id(0), t = get_global_id(1), k = get_global_id(2);
  const nrh_sym_t d = sym[k];
  if (re >= d.length)
    return;
  const half8 v = def[(k * nl + t) * stride + re];
  const uint o = (re * nl + t) * 2 * NRH_NB;
  hsc inv;
#if NRH_DET == 2
  hv f[8], lam;
  nrd_rescale(v, lambda, f, &inv, &lam);
  nrh_mmse_layer(f[0], f[1], f[2], f[3], f[4], f[5], f[6], f[7], lam, &inv, &d, o, out, scr);
#else
  nrh_seed_t s;
  nrd_seed(v, lambda, &inv, &s);
  hi res[8];
  nrh_layer_full(&s, NRH_NB, &inv, res);
  nrh_irx_store(res, &d, o, out, scr);
#endif
}

// Two-pass L-best, as nr_inner_rx_2layer_f16_p1 / _p2; wide[]: symbol << 18 | re << 2 | layer
__kernel void nr_deflated_f16_p1(__global const nrh_sym_t *sym,
                                 __global const half8 *def,
                                 __global const uint *scr,
                                 __global short *out,
                                 int nl,
                                 float lambda,
                                 uint stride,
                                 __global uint *wide,
                                 __global volatile uint *nwide)
{
  const uint re = get_global_id(0), t = get_global_id(1), k = get_global_id(2);
  const nrh_sym_t d = sym[k];
  if (re >= d.length)
    return;
  hsc inv;
  nrh_seed_t s;
  nrd_seed(def[(k * nl + t) * stride + re], lambda, &inv, &s);
  hi res[8];
  if (nrh_layer_window(&s, NRH_NB, &inv, 1, res))
    wide[atomic_inc(nwide)] = k << 18 | re << 2 | t;
  nrh_irx_store(res, &d, (re * nl + t) * 2 * NRH_NB, out, scr);
}

__kernel void nr_deflated_f16_p2(__global const nrh_sym_t *sym,
                                 __global const half8 *def,
                                 __global const uint *scr,
                                 __global short *out,
                                 int nl,
                                 float lambda,
                                 uint stride,
                                 __global const uint *wide,
                                 __global const uint *nwide)
{
  const uint i = get_global_id(0);
  if (i >= nwide[0])
    return;
  const uint w = wide[i], k = w >> 18, re = (w >> 2) & 0xffff, t = w & 3;
  const nrh_sym_t d = sym[k];
  hsc inv;
  nrh_seed_t s;
  nrd_seed(def[(k * nl + t) * stride + re], lambda, &inv, &s);
  hi res[8];
  nrh_layer_full(&s, NRH_NB, &inv, res);
  nrh_irx_store(res, &d, (re * nl + t) * 2 * NRH_NB, out, scr);
}
#endif
