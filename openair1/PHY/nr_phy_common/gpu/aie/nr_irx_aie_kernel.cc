/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 *
 * AIE tile kernels of the inner-RX module (nr_irx_aie.cpp) on one chunk of up to NRX_T REs of a symbol, ports of
 * nr_irx_int.cl bit-exact with the CPU except the 2-layer 16QAM metric, which avoids the CPU's intermediate saturation
 * (BLER-identical, see qam16_shift). Built with -DNRX=<antennas> and -DNL=<layers>: NL 1, the single-layer receiver
 * (nr_inner_rx_1layer: the MRC of nr_channel_compensation, the LLRs of nr_compute_llr, descrambling); NL 2, the 2-layer
 * QPSK / 16QAM receiver (nr_inner_rx_2layer_int: the compensation of nr_channel_compensation, the exact ML of
 * nr_qpsk_llr_2layer / nr_qam16_llr_2layer as nr_compute_ML_llr runs it, layer demap, descrambling); NL 12, both, the
 * entry point nr_irx_aie_kernel choosing per chunk (NR_IRX_AIE_2L), built with -Os to fit the 16 KB of program memory
 * (hence the run-time antenna and modulation loops of the shared front ends, and one scratch buffer for both receivers).
 *
 * Vectors of 32 REs, real and imaginary parts apart. The int16 semantics of the CPU: pmaddwd sums in the acc32
 * accumulators (32-bit, wrapping), shifts as floor-rounded, saturating shift-round-saturate, wrapping int16 adds and
 * negations; mulhrs as a bias of 2^14 accumulated before the floor shift by 15; pmulhw as the floor shift by 16, psllw by
 * wrapping adds, pabsw (|-32768| = -32768) as a wrapping negation.
 */

#include <stdint.h>
#include <aie_api/aie.hpp>
#include "nr_irx_aie_rec.h"

#define NRG_QAM16_N1 20724
#define NRG_QAM64_N1 20225
#define NRG_QAM64_N2 10112
#define NRG_QAM256_N1 20106
#define NRG_QAM256_N2 10053
#define NRG_QAM256_N3 5026

#ifndef NL
#define NL 1
#endif
#define WITH_1L (NL == 1 || NL == 12)
#define WITH_2L (NL == 2 || NL == 12)
#define NL_MAX (WITH_2L ? 2 : 1)

constexpr int V = 32; // REs per vector
using v16 = aie::vector<int16_t, V>;
using acc = aie::accum<acc32, V>;

// the channel of the chunk's REs [NL][NRX][T] when the RE map makes it non-contiguous in the window
alignas(64) static int32_t chg[NL_MAX * NRX * NRX_T];
#if WITH_1L
// MRC output and magnitudes of the chunk, for the scalar LLRs of the symbol's tail REs
#if NL == 12
// the 1-layer scratch and the 2-layer 16QAM one are never in use at once: one buffer (data memory)
alignas(64) static int16_t scratch_s[5 * NRX_T];
static int16_t (*const comp_s)[NRX_T] = (int16_t (*)[NRX_T])scratch_s;
static int16_t (*const mag_s)[NRX_T] = (int16_t (*)[NRX_T])(scratch_s + 2 * NRX_T);
#else
alignas(64) static int16_t comp_s[2][NRX_T], mag_s[3][NRX_T];
#endif
#endif

static inline v16 neg16(v16 x)
{
  return aie::sub(aie::zeros<int16_t, V>(), x);
}

// per RE the NP int16 pairs (a[k][l], b[k][l]) of each k, from vectors of 32 REs: out[l][2 NP]
template <int NP>
static inline void store_pairs(int16_t *o, const v16 *a, const v16 *b)
{
  v16 p[4][2];
  for (int k = 0; k < NP; k++) {
    const auto [x, y] = aie::interleave_zip(a[k], b[k], 1);
    p[k][0] = x;
    p[k][1] = y;
  }
  if constexpr (NP == 1) {
    aie::store_v(o, p[0][0]);
    aie::store_v(o + V, p[0][1]);
  } else if constexpr (NP == 2) {
    for (int j = 0; j < 2; j++) {
      const auto [x, y] = aie::interleave_zip(p[0][j], p[1][j], 2);
      aie::store_v(o + 2 * V * j, x);
      aie::store_v(o + 2 * V * j + V, y);
    }
  } else {
    for (int j = 0; j < 2; j++) {
      const auto [a01, b01] = aie::interleave_zip(p[0][j], p[1][j], 2);
      const auto [a23, b23] = aie::interleave_zip(p[2][j], p[3][j], 2);
      const auto [x0, x1] = aie::interleave_zip(a01, a23, 4);
      const auto [x2, x3] = aie::interleave_zip(b01, b23, 4);
      aie::store_v(o + 4 * V * j, x0);
      aie::store_v(o + 4 * V * j + V, x1);
      aie::store_v(o + 4 * V * j + 2 * V, x2);
      aie::store_v(o + 4 * V * j + 3 * V, x3);
    }
  }
}

// descrambling of out (n_llr LLRs, os per RE): 32 LLRs per scrambling word from bit s on; os 8 with 6 LLRs per RE
// (64QAM slots): 4 REs (24 bits) per 32 int16
__attribute__((noinline)) static void descramble(int16_t *out, int n_llr, int os, bool slots6, const uint32_t *scr, int s)
{
  for (int i = 0, bit = s; i < n_llr; i += V, bit += slots6 ? 24 : 32) {
    const int w = bit >> 5, r = bit & 31;
    uint32_t b = r ? scr[w] >> r | scr[w + 1] << (32 - r) : scr[w];
    if (slots6)
      b = (b & 0x3f) | (b >> 6 & 0x3f) << 8 | (b >> 12 & 0x3f) << 16 | (b >> 18 & 0x3f) << 24;
    const v16 v = aie::load_v<V>(out + i);
    aie::store_v(out + i, aie::select(v, neg16(v), aie::mask<V>::from_uint32(b)));
  }
  (void)os;
}

// the channel of the chunk's REs in rows of cs: in the window (no map), or gathered into chg (rows of T): every other
// estimate of the window (DMRS symbol of type 1) or through the map
__attribute__((noinline)) static const int16_t *chunk_channel(const nr_irx_aie_hdr_t *h,
                                                              const uint16_t *map,
                                                              int32_t *chw,
                                                              int rows,
                                                              int *cs)
{
  const int n = h->n;
  *cs = NRX_W;
  if (h->flags & NR_IRX_AIE_STEP2) {
    for (int r = 0; r < rows; r++)
      for (int l = 0; l < n; l += 16) {
        const int32_t *c = chw + r * NRX_W + 2 * l;
        aie::store_v(&chg[r * NRX_T + l], aie::interleave_unzip(aie::load_v<16>(c), aie::load_v<16>(c + 16), 1).first);
      }
  } else if (!(h->flags & NR_IRX_AIE_CONTIG)) {
    for (int l = 0; l < n; l++) {
      const int32_t *c = chw + map[l] - h->ch_base;
      for (int r = 0; r < rows; r++)
        chg[r * NRX_T + l] = c[r * NRX_W];
    }
  } else {
    return (const int16_t *)chw;
  }
  *cs = NRX_T;
  return (const int16_t *)chg;
}

// the channel rotated by the CPE (cmul(c, cpe, 15)), or by the zero-phase CPE: x - 1 for x > 0, max(x, -32767) otherwise
static inline void cpe_rot(bool rot, v16 hr, v16 hi, int16_t cr, int16_t ci, v16 &ccr, v16 &cci)
{
  if (rot) {
    ccr = aie::mac(aie::mul(hr, cr), neg16(hi), ci).to_vector<int16_t>(15);
    cci = aie::mac(aie::mul(hi, cr), hr, ci).to_vector<int16_t>(15);
  } else {
    ccr = aie::select(aie::max(hr, (int16_t)-32767), aie::sub(hr, (int16_t)1), aie::gt(hr, (int16_t)0));
    cci = aie::select(aie::max(hi, (int16_t)-32767), aie::sub(hi, (int16_t)1), aie::gt(hi, (int16_t)0));
  }
}

// conj(a) b >> sh, saturated
static inline void cmul_conj(v16 ar, v16 ai, v16 br, v16 bi, int sh, v16 &r, v16 &i)
{
  r = aie::mac(aie::mul(ar, br), ai, bi).to_vector<int16_t>(sh);
  i = aie::mac(aie::mul(neg16(ai), br), ar, bi).to_vector<int16_t>(sh);
}

static inline void load_c16(const int16_t *p, v16 &re, v16 &im)
{
  const auto [r, i] = aie::interleave_unzip(aie::load_v<V>(p), aie::load_v<V>(p + V), 1);
  re = r;
  im = i;
}

#if WITH_1L
// one PAM level of nr_compute_llr on the symbol's last length % 4 REs (the scalar loop: |-32768| = 32768, +-32767 clamp)
static inline int16_t pam_tail(int16_t m, int16_t x)
{
  const int32_t v = (int32_t)m - (x < 0 ? -(int32_t)x : x);
  return v > 32767 ? 32767 : v < -32767 ? -32767 : (int16_t)v;
}

// sat16(m - |max(x, -32767)|)
static inline v16 pam(v16 m, v16 x)
{
  const v16 ax = aie::abs(aie::max(x, (int16_t)-32767));
  return aie::msc(aie::mul(m, (int16_t)1), ax, (int16_t)1).to_vector<int16_t>(0);
}

// the MRC of the block of 32 REs at l0 into comp_s and mag_s, which the LLRs of each modulation read back: one copy of
// the front end for the four modulations (program memory)
__attribute__((noinline)) static void
front_1layer(int nb, int nb_rx, bool rot, const int16_t *rx, const int16_t *ch, int cs, int l0, int sh, int16_t cr, int16_t ci)
{
  static const int16_t amps[5][3] = {{0, 0, 0},
                                     {0, 0, 0},
                                     {NRG_QAM16_N1, 0, 0},
                                     {NRG_QAM64_N1, NRG_QAM64_N2, 0},
                                     {NRG_QAM256_N1, NRG_QAM256_N2, NRG_QAM256_N3}};
  const int16_t *amp = amps[nb];
  const v16 ones = aie::broadcast<int16_t, V>(1);
  v16 compr, compi, mag[3];
  for (int a = 0; a < nb_rx; a++) {
    const auto [yr, yi] =
        aie::interleave_unzip(aie::load_v<V>(rx + 2 * (a * NRX_T + l0)), aie::load_v<V>(rx + 2 * (a * NRX_T + l0) + V), 1);
    const auto [hr, hi] =
        aie::interleave_unzip(aie::load_v<V>(ch + 2 * (a * cs + l0)), aie::load_v<V>(ch + 2 * (a * cs + l0) + V), 1);
    v16 ccr, cci;
    if (rot) { // cmul(c, cpe, 15)
      ccr = aie::mac(aie::mul(hr, cr), neg16(hi), ci).to_vector<int16_t>(15);
      cci = aie::mac(aie::mul(hi, cr), hr, ci).to_vector<int16_t>(15);
    } else { // x - 1 for x > 0, max(x, -32767) otherwise
      ccr = aie::select(aie::max(hr, (int16_t)-32767), aie::sub(hr, (int16_t)1), aie::gt(hr, (int16_t)0));
      cci = aie::select(aie::max(hi, (int16_t)-32767), aie::sub(hi, (int16_t)1), aie::gt(hi, (int16_t)0));
    }
    // cmul_conj(cc, y, sh)
    const v16 tr = aie::mac(aie::mul(ccr, yr), cci, yi).to_vector<int16_t>(sh);
    const v16 ti = aie::mac(aie::mul(neg16(cci), yr), ccr, yi).to_vector<int16_t>(sh);
    compr = a ? aie::add(compr, tr) : tr;
    compi = a ? aie::add(compi, ti) : ti;
    if (nb > 1) {
      const v16 m = aie::mac(aie::mul(hr, hr), hi, hi).to_vector<int16_t>(sh);
      for (int k = 0; k < nb - 1; k++) {
        const v16 t = aie::mac(aie::mul(m, amp[k]), ones, (int16_t)0x4000).to_vector<int16_t>(15);
        mag[k] = a ? aie::add(mag[k], t) : t;
      }
    }
  }
  aie::store_v(&comp_s[0][l0], compr);
  aie::store_v(&comp_s[1][l0], compi);
  for (int k = 0; k < nb - 1; k++)
    aie::store_v(&mag_s[k][l0], mag[k]);
}

// the blocks of 32 REs of a chunk, the LLRs specialized on the modulation (NB levels); the antennas a run-time loop of
// the shared front end (program memory: 16 KB per core)
template <int NB>
static void
blocks(int nb_rx, bool rot, const int16_t *rx, const int16_t *ch, int cs, int n, int sh, int16_t cr, int16_t ci, int16_t *out)
{
  constexpr int nb = NB, os = NB == 3 ? 8 : 2 * NB; // os: int16 per RE in out
  for (int l0 = 0; l0 < n; l0 += V) {
    front_1layer(NB, nb_rx, rot, rx, ch, cs, l0, sh, cr, ci);
    const v16 compr = aie::load_v<V>(&comp_s[0][l0]), compi = aie::load_v<V>(&comp_s[1][l0]);
    v16 mag[3];
    for (int k = 0; k < NB - 1; k++)
      mag[k] = aie::load_v<V>(&mag_s[k][l0]);
    v16 lr[4], li[4];
    if constexpr (NB == 1) {
      lr[0] = aie::downshift(compr, 4);
      li[0] = aie::downshift(compi, 4);
    } else {
      lr[0] = compr;
      li[0] = compi;
      for (int k = 1; k < nb; k++) {
        lr[k] = pam(mag[k - 1], lr[k - 1]);
        li[k] = pam(mag[k - 1], li[k - 1]);
      }
    }
    // per RE the I/Q pair of each level; 64QAM in slots of 4 pairs (the host's output DMA drops the fourth)
    int16_t *o = out + l0 * os;
    if constexpr (NB == 3) {
      lr[3] = lr[2];
      li[3] = li[2];
    }
    v16 p[4][2];
    for (int k = 0; k < (NB == 3 ? 4 : NB); k++) {
      const auto [a, b] = aie::interleave_zip(lr[k], li[k], 1);
      p[k][0] = a;
      p[k][1] = b;
    }
    if constexpr (NB == 1) {
      aie::store_v(o, p[0][0]);
      aie::store_v(o + V, p[0][1]);
    } else if constexpr (NB == 2) {
      for (int j = 0; j < 2; j++) {
        const auto [a, b] = aie::interleave_zip(p[0][j], p[1][j], 2);
        aie::store_v(o + 2 * V * j, a);
        aie::store_v(o + 2 * V * j + V, b);
      }
    } else {
      for (int j = 0; j < 2; j++) {
        const auto [a01, b01] = aie::interleave_zip(p[0][j], p[1][j], 2);
        const auto [a23, b23] = aie::interleave_zip(p[2][j], p[3][j], 2);
        const auto [x0, x1] = aie::interleave_zip(a01, a23, 4);
        const auto [x2, x3] = aie::interleave_zip(b01, b23, 4);
        aie::store_v(o + 4 * V * j, x0);
        aie::store_v(o + 4 * V * j + V, x1);
        aie::store_v(o + 4 * V * j + 2 * V, x2);
        aie::store_v(o + 4 * V * j + 3 * V, x3);
      }
    }
  }
}

extern "C" void nr_irx_aie_1layer(int32_t *rec, int32_t *chw, int16_t *out)
{
  aie::set_rounding(aie::rounding_mode::floor);
  aie::set_saturation(aie::saturation_mode::saturate);
  int32_t *ctl = rec + NR_IRX_AIE_OFF_HDR(NRX);
  const nr_irx_aie_hdr_t *h = (const nr_irx_aie_hdr_t *)ctl;
  const uint16_t *map = (const uint16_t *)(ctl + NR_IRX_AIE_OFF_MAP);
  const uint32_t *scr = (const uint32_t *)(ctl + h->scr_off);
  const int16_t *rx = (const int16_t *)rec;
  const int n = h->n, qm = h->qm, nb = qm / 2, sh = h->sh, nb_rx = h->nb_rx;
  const int os = nb == 3 ? 8 : qm; // int16 per RE in out
  const int16_t cr = h->cpe_r, ci = h->cpe_i;
  const bool rot = !(cr == 32767 && ci == 0);
  int cs;
  const int16_t *ch = chunk_channel(h, map, chw, nb_rx, &cs);
  switch (nb) {
    case 1:
      blocks<1>(nb_rx, rot, rx, ch, cs, n, sh, cr, ci, out);
      break;
    case 2:
      blocks<2>(nb_rx, rot, rx, ch, cs, n, sh, cr, ci, out);
      break;
    case 3:
      blocks<3>(nb_rx, rot, rx, ch, cs, n, sh, cr, ci, out);
      break;
    default:
      blocks<4>(nb_rx, rot, rx, ch, cs, n, sh, cr, ci, out);
  }
  // the symbol's tail REs (the scalar loop of nr_compute_llr)
  const int tail = (int)(h->length & ~3u) - h->i0;
  if (nb > 1 && tail < n)
    for (int l = tail < 0 ? 0 : tail; l < n; l++)
      for (int c = 0; c < 2; c++) {
        int16_t x = comp_s[c][l];
        for (int k = 1; k < nb; k++) {
          x = pam_tail(mag_s[k - 1][l], x);
          out[l * os + 2 * k + c] = x;
        }
      }
  if (h->flags & NR_IRX_AIE_SCR)
    descramble(out, n * os, os, nb == 3, scr, h->scr_shift);
}

#endif

#if WITH_2L

template <unsigned N>
using vN = aie::vector<int16_t, N>;
// paddsw / psubsw in the vector registers: the wrapped result, replaced by the bound of a's sign on overflow (aie::
// saturating_add goes through an accumulator, and Peano's register allocator gives up on the 16QAM metric's dozens)
template <unsigned N>
static inline vN<N> sat_bound(vN<N> a)
{
  return aie::bit_xor(aie::broadcast<int16_t, N>(32767), aie::downshift(a, 15));
}
template <unsigned N>
static inline vN<N> adds(vN<N> a, vN<N> b)
{
  const vN<N> s = aie::add(a, b);
  const vN<N> ov = aie::bit_and(aie::bit_xor(a, s), aie::bit_xor(b, s));
  return aie::select(s, sat_bound(a), aie::lt(ov, (int16_t)0));
}
template <unsigned N>
static inline vN<N> subs(vN<N> a, vN<N> b)
{
  const vN<N> s = aie::sub(a, b);
  const vN<N> ov = aie::bit_and(aie::bit_xor(a, b), aie::bit_xor(a, s));
  return aie::select(s, sat_bound(a), aie::lt(ov, (int16_t)0));
}
// pmulhw
template <unsigned N>
static inline vN<N> mulhi(vN<N> a, int16_t k)
{
  return aie::mul(a, k).template to_vector<int16_t>(16);
}
template <unsigned N>
static inline vN<N> mulhi(vN<N> a, vN<N> b)
{
  return aie::mul(a, b).template to_vector<int16_t>(16);
}
// psllw by 1 (wraps)
template <unsigned N>
static inline vN<N> sll1(vN<N> x)
{
  return aie::add(x, x);
}
// pabsw: |-32768| = -32768
template <unsigned N>
static inline vN<N> abs16(vN<N> x)
{
  return aie::select(x, aie::sub(aie::zeros<int16_t, N>(), x), aie::lt(x, (int16_t)0));
}

// exact max-log ML for 2-layer QPSK, target layer (qpsk_2layer_re of nr_irx_int.cl): z0 target / z1 other MF output,
// rho = h0^H h1; llr = {I bit, Q bit}, before the >> 4 of nr_compute_ML_llr
// one hypothesis: sat(sat(sat(|sat(a + b)| + |sat(c + d)|) + e) + f), the CPU's chain of paddsw / psubsw with the
// subtracted operands negated by the caller (their magnitudes stay below 2^15: |y1| <= 2^14, |y0| <= 23170, so a
// saturating add of the negation is the saturating subtraction); one copy for the four (program memory)
__attribute__((noinline)) static v16 qpsk_term(v16 a, v16 b, v16 c, v16 d, v16 e, v16 f)
{
  return adds(adds(adds(abs16(adds(a, b)), abs16(adds(c, d))), e), f);
}

static inline void qpsk_2layer(v16 z0r, v16 z0i, v16 z1r, v16 z1i, v16 rr, v16 ri, v16 llr[2])
{
  const int16_t K = 23170; // round(2^16 / (2 sqrt(2)))
  const v16 y0r = sll1(mulhi(z0r, K)), y0i = sll1(mulhi(z0i, K));
  const v16 y1r = aie::downshift(z1r, 1), y1i = aie::downshift(z1i, 1);
  const v16 rho_p = mulhi(adds(rr, ri), K), rho_m = mulhi(subs(rr, ri), K);
  const v16 ny0r = neg16(y0r), ny0i = neg16(y0i), ny1r = neg16(y1r), ny1i = neg16(y1i);
  // |rho -+ y1| pairs of each hypothesis, then -+ y0
  const v16 num_re_p = qpsk_term(rho_p, ny1r, rho_m, ny1i, y0r, y0i);
  const v16 num_re_m = qpsk_term(rho_m, ny1r, rho_p, y1i, y0r, ny0i);
  const v16 den_re_p = qpsk_term(rho_m, y1r, rho_p, ny1i, ny0r, y0i);
  const v16 den_re_m = qpsk_term(rho_p, y1r, rho_m, y1i, ny0r, ny0i);
  llr[0] = subs(aie::max(num_re_p, num_re_m), aie::max(den_re_p, den_re_m));
  llr[1] = subs(aie::max(num_re_p, den_re_p), aie::max(num_re_m, den_re_m));
}

// max-log ML for 2-layer 16QAM, target layer (qam16_2layer_re of nr_irx_int.cl): mag0 / mag1 the target / other layer
// magnitudes; llr = {I MSB, I LSB, Q MSB, Q LSB}. In plain adds (AIE2P has no saturating int16 vector add: emulated,
// each costs 8 operations): on blocks where no step can overflow, the CPU's result; otherwise on the inputs shifted right
// by the fewest bits s that make it so, and the LLRs shifted back left (saturating), where the CPU clips intermediate
// sums. Validated by BLER against the CPU (nr_ulsim). In phases that do not inline, passing
// their vectors through tile memory: Peano's register allocator fails on the whole of it (the products of each pmulhw
// hold accumulators).
constexpr int16_t ONE_OVER_SQRT_10 = 20724, ONE_OVER_SQRT_10_Q15 = 10362, THREE_OVER_SQRT_10 = 31086;
constexpr int16_t SQRT_10_OVER_FOUR = 25905, ONE_OVER_TWO_SQRT_10 = 10362, NINE_OVER_TWO_SQRT_10 = 23315;
// rho scalings rho_rs[0..7], then y0_s[0..7], chm {m10, m2, m910}, the |a|^2 powers {sq1, sq3}, z1, mag1
enum { Q_RHO = 0, Q_Y0 = 8, Q_CHM = 16, Q_SQ = 19, Q_Z1 = 21, Q_MAG1 = 23, Q_N = 24 };
#if NL == 12
static_assert((Q_N + 16) * V <= 5 * NRX_T, "the 16QAM scratch shares the 1-layer one");
static int16_t (*const q16)[V] = (int16_t (*)[V])scratch_s;
static int16_t (*const met16)[V] = (int16_t (*)[V])(scratch_s + Q_N * V);
#else
alignas(64) static int16_t q16[Q_N][V];
alignas(64) static int16_t met16[16][V];
#endif

// the fewest bits s the 16QAM inputs (z0r, z0i, z1r, z1i, mag0, mag1, rr, ri in rows of V) are shifted right by for no
// step to overflow int16: the metrics are at most 2 (R + Z) + 2 S + Y + C, with |rho_rs| <= R <= |rr| + |ri|, |z1| <= Z,
// the |a|^2 powers S <= 0.72 |mag1|, |y0_s| <= Y <= |z0r| + |z0i|, chm <= C <= 1.43 |mag0|, and every step before them
// below that
__attribute__((noinline)) static int qam16_shift(const int16_t *in)
{
  int32_t a[8];
  for (int i = 0; i < 8; i++) {
    const v16 x = aie::load_v<V>(in + i * V);
    a[i] = std::max((int32_t)aie::reduce_max(x), -(int32_t)aie::reduce_min(x));
  }
  const int32_t b = 2 * (a[6] + a[7] + std::max(a[2], a[3])) + 3 * a[5] / 2 + a[0] + a[1] + 3 * a[4] / 2 + 16;
  int s = 0;
  while ((b >> s) >= 32768)
    s++;
  return s;
}

// with no step overflowing (qam16_shift): the plain adds
__attribute__((noinline)) static void qam16_pre(const int16_t *in) // z0r, z0i, z1r, z1i, mag0, mag1, rr, ri
{
  const auto adds = [](v16 a, v16 b) { return aie::add(a, b); };
  const auto subs = [](v16 a, v16 b) { return aie::sub(a, b); };
  const v16 z0r = aie::load_v<V>(in), z0i = aie::load_v<V>(in + V), mag0 = aie::load_v<V>(in + 4 * V),
            mag1 = aie::load_v<V>(in + 5 * V), rr = aie::load_v<V>(in + 6 * V), ri = aie::load_v<V>(in + 7 * V);
  const v16 rho_rpi = adds(rr, ri), rho_rmi = subs(rr, ri);
  aie::store_v(q16[Q_RHO + 0], mulhi(rho_rpi, ONE_OVER_SQRT_10));
  aie::store_v(q16[Q_RHO + 4], mulhi(rho_rmi, ONE_OVER_SQRT_10));
  aie::store_v(q16[Q_RHO + 3], sll1(mulhi(rho_rpi, THREE_OVER_SQRT_10)));
  aie::store_v(q16[Q_RHO + 7], sll1(mulhi(rho_rmi, THREE_OVER_SQRT_10)));
  const v16 x4 = mulhi(rr, ONE_OVER_SQRT_10), x5 = sll1(mulhi(ri, THREE_OVER_SQRT_10));
  aie::store_v(q16[Q_RHO + 1], adds(x4, x5));
  aie::store_v(q16[Q_RHO + 5], subs(x4, x5));
  const v16 x6 = sll1(mulhi(rr, THREE_OVER_SQRT_10)), x7 = mulhi(ri, ONE_OVER_SQRT_10);
  aie::store_v(q16[Q_RHO + 2], adds(x6, x7));
  aie::store_v(q16[Q_RHO + 6], subs(x6, x7));
  const v16 y0r_1 = mulhi(z0r, ONE_OVER_SQRT_10), y0i_1 = mulhi(z0i, ONE_OVER_SQRT_10);
  const v16 y0r_3 = sll1(mulhi(z0r, THREE_OVER_SQRT_10)), y0i_3 = sll1(mulhi(z0i, THREE_OVER_SQRT_10));
  aie::store_v(q16[Q_Y0 + 0], adds(y0r_1, y0i_1));
  aie::store_v(q16[Q_Y0 + 1], adds(y0r_1, y0i_3));
  aie::store_v(q16[Q_Y0 + 2], adds(y0r_3, y0i_1));
  aie::store_v(q16[Q_Y0 + 3], adds(y0r_3, y0i_3));
  aie::store_v(q16[Q_Y0 + 4], subs(y0r_1, y0i_1));
  aie::store_v(q16[Q_Y0 + 5], subs(y0r_1, y0i_3));
  aie::store_v(q16[Q_Y0 + 6], subs(y0r_3, y0i_1));
  aie::store_v(q16[Q_Y0 + 7], subs(y0r_3, y0i_3));
  aie::store_v(q16[Q_CHM + 0], mulhi(mag0, ONE_OVER_TWO_SQRT_10));
  aie::store_v(q16[Q_CHM + 1], sll1(mulhi(mag0, SQRT_10_OVER_FOUR)));
  aie::store_v(q16[Q_CHM + 2], sll1(sll1(mulhi(mag0, NINE_OVER_TWO_SQRT_10))));
  // |a|^2 power (square_a_epi16) for a = 1 / 3 over sqrt(10)
  constexpr int16_t A1 = ONE_OVER_SQRT_10_Q15, A3 = THREE_OVER_SQRT_10;
  constexpr int16_t q1 = (int16_t)((((int32_t)A1 * A1) >> 16) * 2), q3 = (int16_t)((((int32_t)A3 * A3) >> 16) * 2);
  constexpr int16_t s1 = (int16_t)((((int32_t)q1 * SQRT_10_OVER_FOUR) >> 16) * 2);
  constexpr int16_t s3 = (int16_t)((((int32_t)q3 * SQRT_10_OVER_FOUR) >> 16) * 2);
  aie::store_v(q16[Q_SQ + 0], sll1(mulhi(mag1, s1)));
  aie::store_v(q16[Q_SQ + 1], sll1(mulhi(mag1, s3)));
  aie::store_v(q16[Q_Z1 + 0], aie::load_v<V>(in + 2 * V));
  aie::store_v(q16[Q_Z1 + 1], aie::load_v<V>(in + 3 * V));
  aie::store_v(q16[Q_MAG1], mag1);
}

// metric j: LO = j < 8 (psi_r of rho_rs[r] - z1r and + y0, else rho_rs[r] + z1r and - y0), IM = (j & 4) == 0 (psi_i of
// rho_rs[i] - z1i, else + z1i); the rows r, i, y, c of rho_rs, y0_s and chm as offsets: 4 variants of constant code
// with no step overflowing (qam16_shift): the plain adds
template <bool LO, bool IM>
__attribute__((noinline)) static void qam16_metric(int j, int r, int i, int y, int c)
{
  const auto adds = [](v16 a, v16 b) { return aie::add(a, b); };
  const auto subs = [](v16 a, v16 b) { return aie::sub(a, b); };
  const v16 z1r = aie::load_v<V>(q16[Q_Z1]), z1i = aie::load_v<V>(q16[Q_Z1 + 1]), mag1 = aie::load_v<V>(q16[Q_MAG1]);
  const v16 rs_r = aie::load_v<V>(q16[Q_RHO + r]), rs_i = aie::load_v<V>(q16[Q_RHO + i]);
  const v16 psi_r = abs16(LO ? subs(rs_r, z1r) : adds(rs_r, z1r));
  const v16 psi_i = abs16(IM ? subs(rs_i, z1i) : adds(rs_i, z1i));
  // optimal interfering symbol magnitude (interference_abs_epi16), psi . a (prodsum_psi_a_epi16)
  const auto lr = aie::lt(psi_r, mag1), li = aie::lt(psi_i, mag1);
  const v16 a1 = aie::broadcast<int16_t, V>(ONE_OVER_SQRT_10_Q15), a3 = aie::broadcast<int16_t, V>(THREE_OVER_SQRT_10);
  const v16 psi_a = adds(sll1(mulhi(psi_r, aie::select(a3, a1, lr))), sll1(mulhi(psi_i, aie::select(a3, a1, li))));
  const v16 sq1 = aie::load_v<V>(q16[Q_SQ]), sq3 = aie::load_v<V>(q16[Q_SQ + 1]);
  const v16 a_sq = adds(aie::select(sq3, sq1, lr), aie::select(sq3, sq1, li));
  const v16 y0 = aie::load_v<V>(q16[Q_Y0 + y]), chm = aie::load_v<V>(q16[Q_CHM + c]);
  const v16 d = subs(psi_a, a_sq);
  aie::store_v(met16[j], subs(LO ? adds(d, y0) : subs(d, y0), chm));
}

static void qam16_metrics(void)
{
  static constexpr uint8_t idx[16] = {4, 6, 5, 7, 0, 2, 1, 3, 0, 2, 1, 3, 4, 6, 5, 7};
  for (int j = 0; j < 16; j++) {
    const int r = j < 8 ? j : (j - 4) & 7, c = (j & 3) == 0 ? 0 : (j & 3) == 3 ? 2 : 1;
    if (j < 8)
      (j & 4) ? qam16_metric<true, false>(j, r, idx[j], r, c) : qam16_metric<true, true>(j, r, idx[j], r, c);
    else
      (j & 4) ? qam16_metric<false, false>(j, r, idx[j], r, c) : qam16_metric<false, true>(j, r, idx[j], r, c);
  }
}

// max-log per bit: bit k is 0 for the metrics j < 8 (k 0), (j & 4) == 0 (k 1), (j & 2) == 0 (k 2), j even (k 3)
__attribute__((noinline)) static void qam16_llr(int16_t *llr)
{
  for (int k = 0; k < 4; k++) {
    const int bit = k == 0 ? 8 : k == 1 ? 4 : k == 2 ? 2 : 1;
    v16 m0 = aie::broadcast<int16_t, V>(-32768), m1 = m0;
    for (int j = 0; j < 16; j++) {
      const v16 m = aie::load_v<V>(met16[j]);
      if (j & bit)
        m1 = aie::max(m1, m);
      else
        m0 = aie::max(m0, m);
    }
    aie::store_v(llr + k * V, subs(m0, m1));
  }
}

// the inputs staged in met16 (free until the metrics), shifted right by qam16_shift; the LLRs in the rho_rs rows of q16
// (dead after the metrics)
static inline void qam16_2layer(v16 z0r, v16 z0i, v16 z1r, v16 z1i, v16 mag0, v16 mag1, v16 rr, v16 ri, v16 llr[4])
{
  const v16 v[8] = {z0r, z0i, z1r, z1i, mag0, mag1, rr, ri};
  for (int i = 0; i < 8; i++)
    aie::store_v(met16[i], v[i]);
  const int s = qam16_shift(&met16[0][0]);
  for (int i = 0; s && i < 8; i++)
    aie::store_v(met16[i], aie::downshift(v[i], s));
  qam16_pre(&met16[0][0]);
  qam16_metrics();
  qam16_llr(&q16[Q_RHO][0]);
  for (int k = 0; k < 4; k++) {
    v16 x = aie::load_v<V>(q16[Q_RHO + k]);
    for (int i = 0; i < s; i++)
      x = adds(x, x);
    llr[k] = x;
  }
}

// the blocks of 32 REs of a chunk: compensation (matched filters with the CPE-rotated channel, wrapping sums; rho01 =
// h0^H h1 and rho10 from the raw channel, saturating sums; 16QAM magnitudes), both layers' ML, per RE layer 0 then 1
// (the antennas at run time: program memory does not hold a variant per count)
static void
blocks2(int NB, int NA, bool rot, const int16_t *rx, const int16_t *ch, int cs, int n, int sh, int16_t cr, int16_t ci, int16_t *out)
{
  const int os = 4 * NB; // int16 per RE: 2 layers x Qm
  const v16 ones = aie::broadcast<int16_t, V>(1);
  for (int l0 = 0; l0 < n; l0 += V) {
    v16 c0r, c0i, c1r, c1i, r01r, r01i, r10r, r10i, mag0, mag1;
    for (int a = 0; a < NA; a++) {
      v16 yr, yi, h0r, h0i, h1r, h1i, cc0r, cc0i, cc1r, cc1i, t0r, t0i, t1r, t1i, q0r, q0i, q1r, q1i;
      load_c16(rx + 2 * (a * NRX_T + l0), yr, yi);
      load_c16(ch + 2 * (a * cs + l0), h0r, h0i);
      load_c16(ch + 2 * ((NA + a) * cs + l0), h1r, h1i);
      cpe_rot(rot, h0r, h0i, cr, ci, cc0r, cc0i);
      cpe_rot(rot, h1r, h1i, cr, ci, cc1r, cc1i);
      cmul_conj(cc0r, cc0i, yr, yi, sh, t0r, t0i);
      cmul_conj(cc1r, cc1i, yr, yi, sh, t1r, t1i);
      cmul_conj(h0r, h0i, h1r, h1i, sh, q0r, q0i);
      cmul_conj(h1r, h1i, h0r, h0i, sh, q1r, q1i);
      if (a == 0) {
        c0r = t0r, c0i = t0i, c1r = t1r, c1i = t1i;
        r01r = q0r, r01i = q0i, r10r = q1r, r10i = q1i;
      } else {
        c0r = aie::add(c0r, t0r), c0i = aie::add(c0i, t0i), c1r = aie::add(c1r, t1r), c1i = aie::add(c1i, t1i);
        r01r = adds(r01r, q0r), r01i = adds(r01i, q0i), r10r = adds(r10r, q1r), r10i = adds(r10i, q1i);
      }
      if (NB == 2) {
        const v16 m0 = aie::mac(aie::mul(h0r, h0r), h0i, h0i).to_vector<int16_t>(sh);
        const v16 m1 = aie::mac(aie::mul(h1r, h1r), h1i, h1i).to_vector<int16_t>(sh);
        const v16 u0 = aie::mac(aie::mul(m0, (int16_t)NRG_QAM16_N1), ones, (int16_t)0x4000).to_vector<int16_t>(15);
        const v16 u1 = aie::mac(aie::mul(m1, (int16_t)NRG_QAM16_N1), ones, (int16_t)0x4000).to_vector<int16_t>(15);
        mag0 = a ? aie::add(mag0, u0) : u0;
        mag1 = a ? aie::add(mag1, u1) : u1;
      }
    }
    v16 pa[4], pb[4];
    if (NB == 1) {
      v16 la[2], lb[2];
      qpsk_2layer(c0r, c0i, c1r, c1i, r01r, r01i, la);
      qpsk_2layer(c1r, c1i, c0r, c0i, r10r, r10i, lb);
      pa[0] = aie::downshift(la[0], 4), pb[0] = aie::downshift(la[1], 4);
      pa[1] = aie::downshift(lb[0], 4), pb[1] = aie::downshift(lb[1], 4);
      store_pairs<2>(out + l0 * os, pa, pb);
    } else {
      v16 la[4], lb[4];
      qam16_2layer(c0r, c0i, c1r, c1i, mag0, mag1, r01r, r01i, la);
      qam16_2layer(c1r, c1i, c0r, c0i, mag1, mag0, r10r, r10i, lb);
      pa[0] = la[0], pb[0] = la[1], pa[1] = la[2], pb[1] = la[3];
      pa[2] = lb[0], pb[2] = lb[1], pa[3] = lb[2], pb[3] = lb[3];
      store_pairs<4>(out + l0 * os, pa, pb);
    }
  }
}

// chw: the channel window [2][nb_rx][W] (rows of layer l, antenna a: l nb_rx + a)
extern "C" void nr_irx_aie_2layer(int32_t *rec, int32_t *chw, int16_t *out)
{
  aie::set_rounding(aie::rounding_mode::floor);
  aie::set_saturation(aie::saturation_mode::saturate);
  int32_t *ctl = rec + NR_IRX_AIE_OFF_HDR(NRX);
  const nr_irx_aie_hdr_t *h = (const nr_irx_aie_hdr_t *)ctl;
  const uint16_t *map = (const uint16_t *)(ctl + NR_IRX_AIE_OFF_MAP);
  const uint32_t *scr = (const uint32_t *)(ctl + h->scr_off);
  const int16_t *rx = (const int16_t *)rec;
  const int n = h->n, qm = h->qm, sh = h->sh, nb_rx = h->nb_rx;
  const int16_t cr = h->cpe_r, ci = h->cpe_i;
  const bool rot = !(cr == 32767 && ci == 0);
  int cs;
  const int16_t *ch = chunk_channel(h, map, chw, 2 * nb_rx, &cs);
  blocks2(qm / 2, nb_rx, rot, rx, ch, cs, n, sh, cr, ci, out);
  if (h->flags & NR_IRX_AIE_SCR)
    descramble(out, n * 2 * qm, 2 * qm, false, scr, h->scr_shift);
}

#endif

#if NL == 12
extern "C" void nr_irx_aie_kernel(int32_t *rec, int32_t *chw, int16_t *out)
{
  const nr_irx_aie_hdr_t *h = (const nr_irx_aie_hdr_t *)(rec + NR_IRX_AIE_OFF_HDR(NRX));
  if (h->flags & NR_IRX_AIE_2L)
    nr_irx_aie_2layer(rec, chw, out);
  else
    nr_irx_aie_1layer(rec, chw, out);
}
#endif
