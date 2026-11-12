/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "nr_compute_llr.h"
#include <stdlib.h>
#include <math.h>
#include "PHY/impl_defs_top.h"
#include "PHY/TOOLS/tools_defs.h"
#include "nr_lbest_simd.h"
#if defined(NR_LBEST_F16)
#include "nr_lbest_f16.h"
#if defined(__aarch64__)
#include <sys/auxv.h>
#include <asm/hwcap.h>
#elif defined(__riscv)
#include <sys/hwprobe.h>
#endif
#endif
#if defined(__riscv) && defined(__riscv_vector)
#include <riscv_vector.h>
/* Shared RVV helpers for the 2-layer QAM LLRs (mirror the SIMDe helpers). vl is
 * passed explicitly (no globals -> reentrant). mulhi = (x*c)>>16 (arithmetic
 * narrow); prodsum/interf/square replicate prodsum_psi_a / interference_abs /
 * square_a exactly. */
static inline vint16m1_t rvq_mulhi(vint16m1_t x, int16_t c, size_t vl)
{
  return __riscv_vnsra_wx_i16m1(__riscv_vwmul_vx_i32m2(x, c, vl), 16, vl);
}
static inline vint16m1_t rvq_mulhiv(vint16m1_t x, vint16m1_t y, size_t vl)
{
  return __riscv_vnsra_wx_i16m1(__riscv_vwmul_vv_i32m2(x, y, vl), 16, vl);
}
static inline vint16m1_t rvq_prodsum(vint16m1_t pr, vint16m1_t ar, vint16m1_t pi, vint16m1_t ai, size_t vl)
{
  return __riscv_vsadd_vv_i16m1(__riscv_vsll_vx_i16m1(rvq_mulhiv(pr, ar, vl), 1, vl),
                                __riscv_vsll_vx_i16m1(rvq_mulhiv(pi, ai, vl), 1, vl), vl);
}
static inline vint16m1_t rvq_interf(vint16m1_t psi, vint16m1_t icm, int16_t c1, int16_t c2, size_t vl)
{
  vbool16_t m = __riscv_vmslt_vv_i16m1_b16(psi, icm, vl); /* psi < icm ? c1 : c2 */
  return __riscv_vmerge_vvm_i16m1(__riscv_vmv_v_x_i16m1(c2, vl), __riscv_vmv_v_x_i16m1(c1, vl), m, vl);
}
static inline vint16m1_t rvq_square(vint16m1_t ar, vint16m1_t ai, vint16m1_t icm, int16_t sf, size_t vl)
{
  vint16m1_t t = __riscv_vsll_vx_i16m1(rvq_mulhiv(ar, ar, vl), 1, vl);
  t = __riscv_vsll_vx_i16m1(rvq_mulhi(t, sf, vl), 1, vl);
  t = __riscv_vsll_vx_i16m1(rvq_mulhiv(t, icm, vl), 1, vl);
  vint16m1_t u = __riscv_vsll_vx_i16m1(rvq_mulhiv(ai, ai, vl), 1, vl);
  u = __riscv_vsll_vx_i16m1(rvq_mulhi(u, sf, vl), 1, vl);
  u = __riscv_vsll_vx_i16m1(rvq_mulhiv(u, icm, vl), 1, vl);
  return __riscv_vsadd_vv_i16m1(t, u, vl);
}
/* 64QAM 4-way interference select: psi<m1?c1 : psi<m2?c3 : psi<=m3?c5 : c7 */
static inline vint16m1_t rvq_interf4(vint16m1_t psi, vint16m1_t m1, vint16m1_t m2, vint16m1_t m3,
                                     int16_t c1, int16_t c3, int16_t c5, int16_t c7, size_t vl)
{
  vint16m1_t r = __riscv_vmv_v_x_i16m1(c1, vl);
  r = __riscv_vmerge_vvm_i16m1(r, __riscv_vmv_v_x_i16m1(c3, vl), __riscv_vmsge_vv_i16m1_b16(psi, m1, vl), vl);
  r = __riscv_vmerge_vvm_i16m1(r, __riscv_vmv_v_x_i16m1(c5, vl), __riscv_vmsge_vv_i16m1_b16(psi, m2, vl), vl);
  r = __riscv_vmerge_vvm_i16m1(r, __riscv_vmv_v_x_i16m1(c7, vl), __riscv_vmsgt_vv_i16m1_b16(psi, m3, vl), vl);
  return r;
}
/* 64QAM square_a: middle shift is <<3 (not <<1) */
static inline vint16m1_t rvq_square64(vint16m1_t ar, vint16m1_t ai, vint16m1_t icm, int16_t sf, size_t vl)
{
  vint16m1_t t = __riscv_vsll_vx_i16m1(rvq_mulhiv(ar, ar, vl), 1, vl);
  t = __riscv_vsll_vx_i16m1(rvq_mulhi(t, sf, vl), 3, vl);
  t = __riscv_vsll_vx_i16m1(rvq_mulhiv(t, icm, vl), 1, vl);
  vint16m1_t u = __riscv_vsll_vx_i16m1(rvq_mulhiv(ai, ai, vl), 1, vl);
  u = __riscv_vsll_vx_i16m1(rvq_mulhi(u, sf, vl), 3, vl);
  u = __riscv_vsll_vx_i16m1(rvq_mulhiv(u, icm, vl), 1, vl);
  return __riscv_vsadd_vv_i16m1(t, u, vl);
}
#endif
#ifdef __aarch64__
#define USE_128BIT
#endif

// log2_maxh offset for the 2-layer ML / L-best receivers, before the antenna-gain term log2(nb_rx/2)
// the caller adds. Empirical optima from nr_ulsim/nr_dlsim offset sweeps (TDL-A, 2 layers, 2 and 4 RX,
// 200 TBs per point, each Qm at its high MCS): a uniform -2, tuned for 256QAM, over-heats
// QPSK/16/64QAM and loses the ML gain (QPSK/16QAM ML even fall below linear MMSE).
// L-best seed regularization in the compensated (Pp, rho) units: the Gram is |h|^2 >> shift and the
// matched-filter noise is |h|^2 * nvar >> shift, so the MMSE term is nvar / 2^shift (fractional: at high SNR
// it is below one unit). NR_2LAYER_CSI_EPS adds the channel-estimation error in the kernels.
float nr_2layer_seed_lambda(uint32_t nvar, int shift)
{
  return ldexpf((float)nvar, -shift);
}

int nr_llr8_shift(int mod_order, int nb_layers)
{
  // Unshifted, 65% of the 16QAM single-layer LLRs (no >>4 as for QPSK) saturate int8, an error floor at low
  // code rate, and ~30% of the 64QAM ones; QPSK, 256QAM and the 2-layer 16QAM units do best unshifted (ulsim /
  // dlsim TDL-A).
  if (mod_order == 4 && nb_layers == 1)
    return 2;
  return mod_order == 6 ? 1 : 0;
}

int nr_ml_llr_maxh_off(int mod_order, int lbest)
{
  switch (mod_order) {
    case 2:
      return 0; // QPSK
    case 4:
      return 1; // 16QAM
    // 64QAM: hot for int16 metric precision; nr_compute_ML_llr cools the output by 1 bit. L-best
    // (graded fallback) wants one bit cooler than full ML: TDL-A, 200 trials, -3 matches ML at 4 RX
    // (MCS 27) and is ~1 dB from ML at 2 RX (MCS 20), where -2 floors at BLER ~0.1; -4 is worse.
    case 6:
      return lbest ? -3 : -2;
    case 8:
      return -3; // 256QAM (with the antenna-gain term => effective -2, the prior gNB value)
    default:
      return -2;
  }
}

// Channel-level part of log2_maxh for the 2-layer receivers, from avgs = the largest per-antenna,
// per-layer channel energy |h|^2. The usual (log2 avgs) / 2 lets rxdataF_comp, ch_mag and rho grow
// with the channel amplitude; the 2-layer metrics (ML / L-best search, MMSE Gram inverse) are
// quadratic in them and overflow int16 once the input runs hotter than the level the offsets above
// were tuned at (log2 avgs ~ 18 in nr_ulsim). Above that level, track the full log2 avgs, which holds
// the input level constant. nr_ulsim -K, fixed noise floor, 4 RX 64QAM MCS 27 L-best: UE power
// +12 dB took the first-round BLER from 0.19 to 0.95 with (log2 avgs) / 2 alone, and to 0 with the cap.
// ML / L-best at QPSK/16QAM keep (log2 avgs) / 2: the metrics have headroom, and the extra shift only
// costs precision on weak RX antennas (nr_ulsim -J, 16QAM L-best). The MMSE Gram inverse overflows at
// every order and is always capped.
int nr_2layer_log2_maxh(int avgs, int mod_order, bool mmse)
{
  const int l = log2_approx(avgs);
  if (!mmse && mod_order < 6)
    return l >> 1;
  return max(l >> 1, l - NR_2LAYER_LOG2_AVGS_NOMINAL / 2);
}

void nr_compute_llr(c16_t *rxdataF_comp,
                    c16_t *ch_mag,
                    c16_t *ch_magb,
                    c16_t *ch_magc,
                    int16_t *llr,
                    uint32_t nb_re,
                    uint8_t symbol,
                    uint8_t mod_order)
{
  switch (mod_order) {
    case 2:
      nr_qpsk_llr(rxdataF_comp, llr, nb_re);
      break;
    case 4:
      nr_16qam_llr(rxdataF_comp, ch_mag, llr, nb_re);
      break;
    case 6:
      nr_64qam_llr(rxdataF_comp, ch_mag, ch_magb, llr, nb_re);
      break;
    case 8:
      nr_256qam_llr(rxdataF_comp, ch_mag, ch_magb, ch_magc, llr, nb_re);
      break;
    default:
      AssertFatal(false, "nr_compute_llr: invalid mod_order, symbol=%d, Qm=%d\n", symbol, mod_order);
      break;
  }
}

/*
 * This function computes the LLRs of stream 0 (s_0) in presence of the interfering stream 1 (s_1) assuming that both symbols are
 * QPSK. It can be used for both MU-MIMO interference-aware receiver or for SU-MIMO receivers.
 *
 * Input:
 *   stream0_in:  MF filter output for 1st stream, i.e., y0' = h0'*y0
 *   stream1_in:  MF filter output for 2nd stream, i.e., y1' = h1'*y0
 *   rho01:       Channel cross correlation, i.e., rho01 = h0'*h1
 *   length:      Number of resource elements
 *
 * Output:
 *   stream0_out: Output LLRs for 1st stream
 */
void nr_qpsk_llr_2layer(c16_t *stream0_in, c16_t *stream1_in, int16_t *stream0_out, c16_t *rho01, uint32_t length)
{
#if defined(__riscv) && defined(__riscv_vector)
  /* Per-RE 2-layer QPSK LLR. vlseg2 gives the re/im deinterleave (free), vsseg2
   * the [L1,L2] interleave out. y0/sqrt2 = (mulhi(.,23170))<<1; y1/2 = .>>1;
   * rho_{p,m} = mulhi(sat(rhor +/- rhoi), 23170); |psi| = |sat(rho -/+ y1)|;
   * bit-metrics = saturating sums (order matters); L = sat(max_num - max_den). */
  const int16_t *p0 = (const int16_t *)stream0_in, *p1 = (const int16_t *)stream1_in, *pr = (const int16_t *)rho01;
  for (uint32_t k = 0; k < length;) {
    size_t vl = __riscv_vsetvl_e16m1(length - k);
    uint32_t o = 2 * k;
    vint16m1x2_t S0 = __riscv_vlseg2e16_v_i16m1x2(p0 + o, vl);
    vint16m1x2_t S1 = __riscv_vlseg2e16_v_i16m1x2(p1 + o, vl);
    vint16m1x2_t RH = __riscv_vlseg2e16_v_i16m1x2(pr + o, vl);
    vint16m1_t s0r = __riscv_vget_v_i16m1x2_i16m1(S0, 0), s0i = __riscv_vget_v_i16m1x2_i16m1(S0, 1);
    vint16m1_t s1r = __riscv_vget_v_i16m1x2_i16m1(S1, 0), s1i = __riscv_vget_v_i16m1x2_i16m1(S1, 1);
    vint16m1_t rr = __riscv_vget_v_i16m1x2_i16m1(RH, 0), ri = __riscv_vget_v_i16m1x2_i16m1(RH, 1);
#define RV_MULHI(X) __riscv_vnsra_wx_i16m1(__riscv_vwmul_vx_i32m2((X), 23170, vl), 16, vl)
#define RV_ABS(X)   __riscv_vmax_vv_i16m1((X), __riscv_vneg_v_i16m1((X), vl), vl)
#define RV_ADD(A, B) __riscv_vsadd_vv_i16m1((A), (B), vl)
#define RV_SUB(A, B) __riscv_vssub_vv_i16m1((A), (B), vl)
    vint16m1_t y0r = __riscv_vsll_vx_i16m1(RV_MULHI(s0r), 1, vl), y0i = __riscv_vsll_vx_i16m1(RV_MULHI(s0i), 1, vl);
    vint16m1_t y1r = __riscv_vsra_vx_i16m1(s1r, 1, vl), y1i = __riscv_vsra_vx_i16m1(s1i, 1, vl);
    vint16m1_t rho_p = RV_MULHI(RV_ADD(rr, ri)), rho_m = RV_MULHI(RV_SUB(rr, ri));
    vint16m1_t a_rpm = RV_ABS(RV_SUB(rho_p, y1r)), a_imm = RV_ABS(RV_SUB(rho_m, y1i));
    vint16m1_t a_rmm = RV_ABS(RV_SUB(rho_m, y1r)), a_ipm = RV_ABS(RV_SUB(rho_p, y1i));
    vint16m1_t a_rpp = RV_ABS(RV_ADD(rho_p, y1r)), a_imp = RV_ABS(RV_ADD(rho_m, y1i));
    vint16m1_t a_rmp = RV_ABS(RV_ADD(rho_m, y1r)), a_ipp = RV_ABS(RV_ADD(rho_p, y1i));
    vint16m1_t num_re_p = RV_ADD(RV_ADD(RV_ADD(a_rpm, a_imm), y0r), y0i);
    vint16m1_t num_re_m = RV_SUB(RV_ADD(RV_ADD(a_rmm, a_ipp), y0r), y0i);
    vint16m1_t den_re_p = RV_ADD(RV_SUB(RV_ADD(a_rmp, a_ipm), y0r), y0i);
    vint16m1_t den_re_m = RV_SUB(RV_SUB(RV_ADD(a_rpp, a_imp), y0r), y0i);
    vint16m1_t num_im_p = RV_ADD(RV_ADD(RV_ADD(a_rpm, a_imm), y0r), y0i);
    vint16m1_t num_im_m = RV_ADD(RV_SUB(RV_ADD(a_rmp, a_ipm), y0r), y0i);
    vint16m1_t den_im_p = RV_SUB(RV_ADD(RV_ADD(a_rmm, a_ipp), y0r), y0i);
    vint16m1_t den_im_m = RV_SUB(RV_SUB(RV_ADD(a_rpp, a_imp), y0r), y0i);
    vint16m1_t L1 = RV_SUB(__riscv_vmax_vv_i16m1(num_re_p, num_re_m, vl), __riscv_vmax_vv_i16m1(den_re_p, den_re_m, vl));
    vint16m1_t L2 = RV_SUB(__riscv_vmax_vv_i16m1(num_im_p, num_im_m, vl), __riscv_vmax_vv_i16m1(den_im_p, den_im_m, vl));
    __riscv_vsseg2e16_v_i16m1x2(stream0_out + o, __riscv_vcreate_v_i16m1x2(L1, L2), vl);
#undef RV_MULHI
#undef RV_ABS
#undef RV_ADD
#undef RV_SUB
    k += (uint32_t)vl;
  }
#elif defined(USE_128BIT)
  simde__m128i *rho01_128i = (simde__m128i *)rho01;
  simde__m128i *stream0_128i_in = (simde__m128i *)stream0_in;
  simde__m128i *stream1_128i_in = (simde__m128i *)stream1_in;
  simde__m128i ONE_OVER_2_SQRT_2 = simde_mm_set1_epi16(23170); // round(2 ^ 16 / (2 * sqrt(2)))

  // In each iteration, we take 8 complex symbols
  for (int i = 0; i < (length + 3) >> 2; i += 2) {
    /// Compute real and imaginary parts of MF output for stream 0 (desired stream)
    simde__m128i y0r, y0i;
    oai_mm_separate_real_imag_parts(&y0r, &y0i, stream0_128i_in[i], stream0_128i_in[i + 1]);
    simde__m128i y0r_over2 = simde_mm_mulhi_epi16(y0r, ONE_OVER_2_SQRT_2);
    y0r_over2 = simde_mm_slli_epi16(y0r_over2, 1); // y0r_over2 = Re(y0) / sqrt(2)
    simde__m128i y0i_over2 = simde_mm_mulhi_epi16(y0i, ONE_OVER_2_SQRT_2);
    y0i_over2 = simde_mm_slli_epi16(y0i_over2, 1); // y0i_over2 = Im(y0) / sqrt(2)

    /// Compute real and imaginary parts of MF output for stream 1 (interference stream)
    simde__m128i y1r_over2, y1i_over2;
    oai_mm_separate_real_imag_parts(&y1r_over2, &y1i_over2, stream1_128i_in[i], stream1_128i_in[i + 1]);
    y1r_over2 = simde_mm_srai_epi16(y1r_over2, 1); // y1r_over2 = Re(y1) / 2
    y1i_over2 = simde_mm_srai_epi16(y1i_over2, 1); // y1i_over2 = Im(y1) / 2

    /// Get real and imaginary parts of rho
    simde__m128i rhor, rhoi;
    oai_mm_separate_real_imag_parts(&rhor, &rhoi, rho01_128i[i], rho01_128i[i + 1]);

    /// Compute |psi_r| and |psi_i|

    // psi_r = rhor * xR + rhoi * xI
    // psi_i = rhor * xI - rhoi * xR

    // Put (rho_r + rho_i)/(2*sqrt(2)) in rho_p
    // rhor * xR + rhoi * xI  --> xR = 1/sqrt(2) and xI = 1/sqrt(2)
    // rhor * xI - rhoi * xR  --> xR = -1/sqrt(2) and xI = 1/sqrt(2)
    simde__m128i rho_p = simde_mm_adds_epi16(rhor, rhoi); // rho_p = Re(rho) + Im(rho)
    rho_p = simde_mm_mulhi_epi16(rho_p, ONE_OVER_2_SQRT_2); // rho_p = rho_p / (2*sqrt(2))

    // Put (rho_r - rho_i)/(2*sqrt(2)) in rho_m
    // rhor * xR + rhoi * xI  --> xR = 1/sqrt(2) and xI = -1/sqrt(2)
    // rhor * xI - rhoi * xR  --> xR = 1/sqrt(2) and xI = 1/sqrt(2)
    simde__m128i rho_m = simde_mm_subs_epi16(rhor, rhoi); // rho_m = Re(rho) - Im(rho)
    rho_m = simde_mm_mulhi_epi16(rho_m, ONE_OVER_2_SQRT_2); // rho_m = rho_m / (2*sqrt(2))

    // xR = 1/sqrt(2) and xI = 1/sqrt(2)
    simde__m128i abs_psi_rpm = simde_mm_subs_epi16(rho_p, y1r_over2); // psi_rpm = rho_p - y1r/2
    abs_psi_rpm = simde_mm_abs_epi16(abs_psi_rpm); // abs_psi_rpm = |psi_rpm|

    // xR = 1/sqrt(2) and xI = 1/sqrt(2)
    simde__m128i abs_psi_imm = simde_mm_subs_epi16(rho_m, y1i_over2); // psi_imm = rho_m - y1i/2
    abs_psi_imm = simde_mm_abs_epi16(abs_psi_imm); // abs_psi_imm = |psi_imm|

    // xR = 1/sqrt(2) and xI = -1/sqrt(2)
    simde__m128i abs_psi_rmm = simde_mm_subs_epi16(rho_m, y1r_over2); // psi_rmm = rho_m - y1r/2
    abs_psi_rmm = simde_mm_abs_epi16(abs_psi_rmm); // abs_psi_rmm = |psi_rmm|

    // xR = -1/sqrt(2) and xI = 1/sqrt(2)
    simde__m128i abs_psi_ipm = simde_mm_subs_epi16(rho_p, y1i_over2); // psi_ipm = rho_p - y1i/2
    abs_psi_ipm = simde_mm_abs_epi16(abs_psi_ipm); // abs_psi_ipm = |psi_ipm|

    // xR = -1/sqrt(2) and xI = -1/sqrt(2)
    simde__m128i abs_psi_rpp = simde_mm_adds_epi16(rho_p, y1r_over2); // psi_rpp = rho_p + y1r/2
    abs_psi_rpp = simde_mm_abs_epi16(abs_psi_rpp); // abs_psi_rpp = |psi_rpp|

    // xR = -1/sqrt(2) and xI = -1/sqrt(2)
    simde__m128i abs_psi_imp = simde_mm_adds_epi16(rho_m, y1i_over2); // psi_imp = rho_m + y1i/2
    abs_psi_imp = simde_mm_abs_epi16(abs_psi_imp); // abs_psi_imp = |psi_imp|

    // xR = -1/sqrt(2) and xI = 1/sqrt(2)
    simde__m128i abs_psi_rmp = simde_mm_adds_epi16(rho_m, y1r_over2); // psi_rmp = rho_m + y1r/2
    abs_psi_rmp = simde_mm_abs_epi16(abs_psi_rmp); // abs_psi_rmp = |psi_rmp|

    // xR = 1/sqrt(2) and xI = -1/sqrt(2)
    simde__m128i abs_psi_ipp = simde_mm_adds_epi16(rho_p, y1i_over2); // psi_ipm = rho_p + y1i/2
    abs_psi_ipp = simde_mm_abs_epi16(abs_psi_ipp); // abs_psi_ipp = |psi_ipm|

    /// Compute bit metrics (lambda)

    // lambda = max { |psi_r - y1r| * |x2R| + |psi_i - y1i| * |x2I| + y0r * xR + y0i * xI}

    // xR = 1/sqrt(2) and xI = 1/sqrt(2)
    // For numerator: bit_met_num_re_p = abs_psi_rpm + abs_psi_imm + y0r/sqrt(2) + y0i/sqrt(2)
    simde__m128i bit_met_num_re_p = simde_mm_adds_epi16(abs_psi_rpm, abs_psi_imm);
    bit_met_num_re_p = simde_mm_adds_epi16(bit_met_num_re_p, y0r_over2);
    bit_met_num_re_p = simde_mm_adds_epi16(bit_met_num_re_p, y0i_over2);

    // xR = 1/sqrt(2) and xI = -1/sqrt(2)
    // For numerator: bit_met_num_re_m = abs_psi_rmm + abs_psi_ipp + y0r/sqrt(2) - y0i/sqrt(2)
    simde__m128i bit_met_num_re_m = simde_mm_adds_epi16(abs_psi_rmm, abs_psi_ipp);
    bit_met_num_re_m = simde_mm_adds_epi16(bit_met_num_re_m, y0r_over2);
    bit_met_num_re_m = simde_mm_subs_epi16(bit_met_num_re_m, y0i_over2);

    // xR = -1/sqrt(2) and xI = 1/sqrt(2)
    // For denominator: bit_met_den_re_p = abs_psi_rmp + abs_psi_ipm - y0r/sqrt(2) + y0i/sqrt(2)
    simde__m128i bit_met_den_re_p = simde_mm_adds_epi16(abs_psi_rmp, abs_psi_ipm);
    bit_met_den_re_p = simde_mm_subs_epi16(bit_met_den_re_p, y0r_over2);
    bit_met_den_re_p = simde_mm_adds_epi16(bit_met_den_re_p, y0i_over2);

    // xR = -1/sqrt(2) and xI = -1/sqrt(2)
    // For denominator: bit_met_den_re_m = abs_psi_rpp + abs_psi_imp - y0r/sqrt(2) - y0i/sqrt(2)
    simde__m128i bit_met_den_re_m = simde_mm_adds_epi16(abs_psi_rpp, abs_psi_imp);
    bit_met_den_re_m = simde_mm_subs_epi16(bit_met_den_re_m, y0r_over2);
    bit_met_den_re_m = simde_mm_subs_epi16(bit_met_den_re_m, y0i_over2);

    // xR = 1/sqrt(2) and xI = 1/sqrt(2)
    // For numerator: bit_met_num_im_p = abs_psi_rpm + abs_psi_imm + y0r/sqrt(2) + y0i/sqrt(2)
    simde__m128i bit_met_num_im_p = simde_mm_adds_epi16(abs_psi_rpm, abs_psi_imm);
    bit_met_num_im_p = simde_mm_adds_epi16(bit_met_num_im_p, y0r_over2);
    bit_met_num_im_p = simde_mm_adds_epi16(bit_met_num_im_p, y0i_over2);

    // xR = -1/sqrt(2) and xI = 1/sqrt(2)
    // For numerator: bit_met_num_im_m = abs_psi_rmp + abs_psi_ipm - y0r/sqrt(2) + y0i/sqrt(2)
    simde__m128i bit_met_num_im_m = simde_mm_adds_epi16(abs_psi_rmp, abs_psi_ipm);
    bit_met_num_im_m = simde_mm_subs_epi16(bit_met_num_im_m, y0r_over2);
    bit_met_num_im_m = simde_mm_adds_epi16(bit_met_num_im_m, y0i_over2);

    // xR = 1/sqrt(2) and xI = -1/sqrt(2)
    // For denominator: bit_met_den_im_p = abs_psi_rmm + abs_psi_ipp + y0r/sqrt(2) - y0i/sqrt(2)
    simde__m128i bit_met_den_im_p = simde_mm_adds_epi16(abs_psi_rmm, abs_psi_ipp);
    bit_met_den_im_p = simde_mm_adds_epi16(bit_met_den_im_p, y0r_over2);
    bit_met_den_im_p = simde_mm_subs_epi16(bit_met_den_im_p, y0i_over2);

    // xR = -1/sqrt(2) and xI = -1/sqrt(2)
    // For denominator: bit_met_den_im_m = abs_psi_rpp + abs_psi_imp - y0r/sqrt(2)- y0i/sqrt(2)
    simde__m128i bit_met_den_im_m = simde_mm_adds_epi16(abs_psi_rpp, abs_psi_imp);
    bit_met_den_im_m = simde_mm_subs_epi16(bit_met_den_im_m, y0r_over2);
    bit_met_den_im_m = simde_mm_subs_epi16(bit_met_den_im_m, y0i_over2);

    /// Compute the LLRs

    // LLR = lambda(c==1) - lambda(c==0)

    simde__m128i logmax_num_re0 = simde_mm_max_epi16(bit_met_num_re_p, bit_met_num_re_m); // LLR of the first bit: Bit = 1
    simde__m128i logmax_den_re0 = simde_mm_max_epi16(bit_met_den_re_p, bit_met_den_re_m); // LLR of the first bit: Bit = 0
    simde__m128i logmax_num_im0 = simde_mm_max_epi16(bit_met_num_im_p, bit_met_num_im_m); // LLR of the second bit: Bit = 1
    simde__m128i logmax_den_im0 = simde_mm_max_epi16(bit_met_den_im_p, bit_met_den_im_m); // LLR of the second bit: Bit = 0

    y0r = simde_mm_subs_epi16(logmax_num_re0, logmax_den_re0); // LLR of first bit [L1(1), L1(2), L1(3), L1(4)]
    y0i = simde_mm_subs_epi16(logmax_num_im0, logmax_den_im0); // LLR of second bit [L2(1), L2(2), L2(3), L2(4)]

    // Interleave [L1,L2] per RE for the 8 REs [re_base, re_base+8), then store EXACTLY the valid
    // ones. RE-exact: never write past `length` (tile-safety; else the tail spills into the
    // adjacent layer's LLR buffer).
    simde__m128i out2[2];
    out2[0] = simde_mm_unpacklo_epi16(y0r, y0i); // REs re_base+0..3
    out2[1] = simde_mm_unpackhi_epi16(y0r, y0i); // REs re_base+4..7
    const uint32_t re_base = (uint32_t)i * 4;
    uint32_t rem = (length > re_base) ? (length - re_base) : 0;
    if (rem > 8)
      rem = 8;
    memcpy(&stream0_out[re_base * 2], out2, (size_t)rem * 2 * sizeof(int16_t));
  }
#else

  simde__m256i *rho01_256i = (simde__m256i *)rho01;
  simde__m256i *stream0_256i_in = (simde__m256i *)stream0_in;
  simde__m256i *stream1_256i_in = (simde__m256i *)stream1_in;
  simde__m256i ONE_OVER_2_SQRT_2 = simde_mm256_set1_epi16(23170); // round(2 ^ 16 / (2 * sqrt(2)))

  // In each iteration, we take 16 complex symbols
  for (int i = 0; i < (length + 7) >> 3; i += 2) {
    /// Compute real and imaginary parts of MF output for stream 0 (desired stream)
    simde__m256i y0r, y0i;
    oai_mm256_separate_real_imag_parts(&y0r, &y0i, stream0_256i_in[i], stream0_256i_in[i + 1]);
    simde__m256i y0r_over2 = simde_mm256_mulhi_epi16(y0r, ONE_OVER_2_SQRT_2);
    y0r_over2 = simde_mm256_slli_epi16(y0r_over2, 1); // y0r_over2 = Re(y0) / sqrt(2)
    simde__m256i y0i_over2 = simde_mm256_mulhi_epi16(y0i, ONE_OVER_2_SQRT_2);
    y0i_over2 = simde_mm256_slli_epi16(y0i_over2, 1); // y0i_over2 = Im(y0) / sqrt(2)

    /// Compute real and imaginary parts of MF output for stream 1 (interference stream)
    simde__m256i y1r_over2, y1i_over2;
    oai_mm256_separate_real_imag_parts(&y1r_over2, &y1i_over2, stream1_256i_in[i], stream1_256i_in[i + 1]);
    y1r_over2 = simde_mm256_srai_epi16(y1r_over2, 1); // y1r_over2 = Re(y1) / 2
    y1i_over2 = simde_mm256_srai_epi16(y1i_over2, 1); // y1i_over2 = Im(y1) / 2

    /// Get real and imaginary parts of rho
    simde__m256i rhor, rhoi;
    oai_mm256_separate_real_imag_parts(&rhor, &rhoi, rho01_256i[i], rho01_256i[i + 1]);

    /// Compute |psi_r| and |psi_i|

    // psi_r = rhor * xR + rhoi * xI
    // psi_i = rhor * xI - rhoi * xR

    // Put (rho_r + rho_i)/(2*sqrt(2)) in rho_p
    // rhor * xR + rhoi * xI  --> xR = 1/sqrt(2) and xI = 1/sqrt(2)
    // rhor * xI - rhoi * xR  --> xR = -1/sqrt(2) and xI = 1/sqrt(2)
    simde__m256i rho_p = simde_mm256_adds_epi16(rhor, rhoi); // rho_p = Re(rho) + Im(rho)
    rho_p = simde_mm256_mulhi_epi16(rho_p, ONE_OVER_2_SQRT_2); // rho_p = rho_p / (2*sqrt(2))

    // Put (rho_r - rho_i)/(2*sqrt(2)) in rho_m
    // rhor * xR + rhoi * xI  --> xR = 1/sqrt(2) and xI = -1/sqrt(2)
    // rhor * xI - rhoi * xR  --> xR = 1/sqrt(2) and xI = 1/sqrt(2)
    simde__m256i rho_m = simde_mm256_subs_epi16(rhor, rhoi); // rho_m = Re(rho) - Im(rho)
    rho_m = simde_mm256_mulhi_epi16(rho_m, ONE_OVER_2_SQRT_2); // rho_m = rho_m / (2*sqrt(2))

    // xR = 1/sqrt(2) and xI = 1/sqrt(2)
    simde__m256i abs_psi_rpm = simde_mm256_subs_epi16(rho_p, y1r_over2); // psi_rpm = rho_p - y1r/2
    abs_psi_rpm = simde_mm256_abs_epi16(abs_psi_rpm); // abs_psi_rpm = |psi_rpm|

    // xR = 1/sqrt(2) and xI = 1/sqrt(2)
    simde__m256i abs_psi_imm = simde_mm256_subs_epi16(rho_m, y1i_over2); // psi_imm = rho_m - y1i/2
    abs_psi_imm = simde_mm256_abs_epi16(abs_psi_imm); // abs_psi_imm = |psi_imm|

    // xR = 1/sqrt(2) and xI = -1/sqrt(2)
    simde__m256i abs_psi_rmm = simde_mm256_subs_epi16(rho_m, y1r_over2); // psi_rmm = rho_m - y1r/2
    abs_psi_rmm = simde_mm256_abs_epi16(abs_psi_rmm); // abs_psi_rmm = |psi_rmm|

    // xR = -1/sqrt(2) and xI = 1/sqrt(2)
    simde__m256i abs_psi_ipm = simde_mm256_subs_epi16(rho_p, y1i_over2); // psi_ipm = rho_p - y1i/2
    abs_psi_ipm = simde_mm256_abs_epi16(abs_psi_ipm); // abs_psi_ipm = |psi_ipm|

    // xR = -1/sqrt(2) and xI = -1/sqrt(2)
    simde__m256i abs_psi_rpp = simde_mm256_adds_epi16(rho_p, y1r_over2); // psi_rpp = rho_p + y1r/2
    abs_psi_rpp = simde_mm256_abs_epi16(abs_psi_rpp); // abs_psi_rpp = |psi_rpp|

    // xR = -1/sqrt(2) and xI = -1/sqrt(2)
    simde__m256i abs_psi_imp = simde_mm256_adds_epi16(rho_m, y1i_over2); // psi_imp = rho_m + y1i/2
    abs_psi_imp = simde_mm256_abs_epi16(abs_psi_imp); // abs_psi_imp = |psi_imp|

    // xR = -1/sqrt(2) and xI = 1/sqrt(2)
    simde__m256i abs_psi_rmp = simde_mm256_adds_epi16(rho_m, y1r_over2); // psi_rmp = rho_m + y1r/2
    abs_psi_rmp = simde_mm256_abs_epi16(abs_psi_rmp); // abs_psi_rmp = |psi_rmp|

    // xR = 1/sqrt(2) and xI = -1/sqrt(2)
    simde__m256i abs_psi_ipp = simde_mm256_adds_epi16(rho_p, y1i_over2); // psi_ipm = rho_p + y1i/2
    abs_psi_ipp = simde_mm256_abs_epi16(abs_psi_ipp); // abs_psi_ipp = |psi_ipm|

    /// Compute bit metrics (lambda)

    // lambda = max { |psi_r - y1r| * |x2R| + |psi_i - y1i| * |x2I| + y0r * xR + y0i * xI}

    // xR = 1/sqrt(2) and xI = 1/sqrt(2)
    // For numerator: bit_met_num_re_p = abs_psi_rpm + abs_psi_imm + y0r/sqrt(2) + y0i/sqrt(2)
    simde__m256i bit_met_num_re_p = simde_mm256_adds_epi16(abs_psi_rpm, abs_psi_imm);
    bit_met_num_re_p = simde_mm256_adds_epi16(bit_met_num_re_p, y0r_over2);
    bit_met_num_re_p = simde_mm256_adds_epi16(bit_met_num_re_p, y0i_over2);

    // xR = 1/sqrt(2) and xI = -1/sqrt(2)
    // For numerator: bit_met_num_re_m = abs_psi_rmm + abs_psi_ipp + y0r/sqrt(2) - y0i/sqrt(2)
    simde__m256i bit_met_num_re_m = simde_mm256_adds_epi16(abs_psi_rmm, abs_psi_ipp);
    bit_met_num_re_m = simde_mm256_adds_epi16(bit_met_num_re_m, y0r_over2);
    bit_met_num_re_m = simde_mm256_subs_epi16(bit_met_num_re_m, y0i_over2);

    // xR = -1/sqrt(2) and xI = 1/sqrt(2)
    // For denominator: bit_met_den_re_p = abs_psi_rmp + abs_psi_ipm - y0r/sqrt(2) + y0i/sqrt(2)
    simde__m256i bit_met_den_re_p = simde_mm256_adds_epi16(abs_psi_rmp, abs_psi_ipm);
    bit_met_den_re_p = simde_mm256_subs_epi16(bit_met_den_re_p, y0r_over2);
    bit_met_den_re_p = simde_mm256_adds_epi16(bit_met_den_re_p, y0i_over2);

    // xR = -1/sqrt(2) and xI = -1/sqrt(2)
    // For denominator: bit_met_den_re_m = abs_psi_rpp + abs_psi_imp - y0r/sqrt(2) - y0i/sqrt(2)
    simde__m256i bit_met_den_re_m = simde_mm256_adds_epi16(abs_psi_rpp, abs_psi_imp);
    bit_met_den_re_m = simde_mm256_subs_epi16(bit_met_den_re_m, y0r_over2);
    bit_met_den_re_m = simde_mm256_subs_epi16(bit_met_den_re_m, y0i_over2);

    // xR = 1/sqrt(2) and xI = 1/sqrt(2)
    // For numerator: bit_met_num_im_p = abs_psi_rpm + abs_psi_imm + y0r/sqrt(2) + y0i/sqrt(2)
    simde__m256i bit_met_num_im_p = simde_mm256_adds_epi16(abs_psi_rpm, abs_psi_imm);
    bit_met_num_im_p = simde_mm256_adds_epi16(bit_met_num_im_p, y0r_over2);
    bit_met_num_im_p = simde_mm256_adds_epi16(bit_met_num_im_p, y0i_over2);

    // xR = -1/sqrt(2) and xI = 1/sqrt(2)
    // For numerator: bit_met_num_im_m = abs_psi_rmp + abs_psi_ipm - y0r/sqrt(2) + y0i/sqrt(2)
    simde__m256i bit_met_num_im_m = simde_mm256_adds_epi16(abs_psi_rmp, abs_psi_ipm);
    bit_met_num_im_m = simde_mm256_subs_epi16(bit_met_num_im_m, y0r_over2);
    bit_met_num_im_m = simde_mm256_adds_epi16(bit_met_num_im_m, y0i_over2);

    // xR = 1/sqrt(2) and xI = -1/sqrt(2)
    // For denominator: bit_met_den_im_p = abs_psi_rmm + abs_psi_ipp + y0r/sqrt(2) - y0i/sqrt(2)
    simde__m256i bit_met_den_im_p = simde_mm256_adds_epi16(abs_psi_rmm, abs_psi_ipp);
    bit_met_den_im_p = simde_mm256_adds_epi16(bit_met_den_im_p, y0r_over2);
    bit_met_den_im_p = simde_mm256_subs_epi16(bit_met_den_im_p, y0i_over2);

    // xR = -1/sqrt(2) and xI = -1/sqrt(2)
    // For denominator: bit_met_den_im_m = abs_psi_rpp + abs_psi_imp - y0r/sqrt(2)- y0i/sqrt(2)
    simde__m256i bit_met_den_im_m = simde_mm256_adds_epi16(abs_psi_rpp, abs_psi_imp);
    bit_met_den_im_m = simde_mm256_subs_epi16(bit_met_den_im_m, y0r_over2);
    bit_met_den_im_m = simde_mm256_subs_epi16(bit_met_den_im_m, y0i_over2);

    /// Compute the LLRs

    // LLR = lambda(c==1) - lambda(c==0)

    simde__m256i logmax_num_re0 = simde_mm256_max_epi16(bit_met_num_re_p, bit_met_num_re_m); // LLR of the first bit: Bit = 1
    simde__m256i logmax_den_re0 = simde_mm256_max_epi16(bit_met_den_re_p, bit_met_den_re_m); // LLR of the first bit: Bit = 0
    simde__m256i logmax_num_im0 = simde_mm256_max_epi16(bit_met_num_im_p, bit_met_num_im_m); // LLR of the second bit: Bit = 1
    simde__m256i logmax_den_im0 = simde_mm256_max_epi16(bit_met_den_im_p, bit_met_den_im_m); // LLR of the second bit: Bit = 0

    y0r = simde_mm256_subs_epi16(logmax_num_re0,
                                 logmax_den_re0); // LLR of first bit [L1(1), L1(2), L1(3), L1(4), L1(5), L1(6), L1(7), L1(8)]
    y0i = simde_mm256_subs_epi16(logmax_num_im0,
                                 logmax_den_im0); // LLR of second bit [L2(1), L2(2), L2(3), L2(4), L2(5), L2(6), L2(7), L2(8)]

    // Interleave [L1,L2] per RE for the 16 REs [re_base, re_base+16), then store EXACTLY the valid
    // ones. RE-exact: never write past `length` — else the tail block spills into the adjacent
    // layer's LLR buffer, which corrupts RE-sub-range (tiled) calls (whole-symbol calls only spill
    // into harmless padding, hiding the bug).
    simde__m128i *y0r_128 = (simde__m128i *)&y0r;
    simde__m128i *y0i_128 = (simde__m128i *)&y0i;
    simde__m128i out4[4];
    out4[0] = simde_mm_unpacklo_epi16(y0r_128[0], y0i_128[0]); // REs re_base+0..3
    out4[1] = simde_mm_unpackhi_epi16(y0r_128[0], y0i_128[0]); // REs re_base+4..7
    out4[2] = simde_mm_unpacklo_epi16(y0r_128[1], y0i_128[1]); // REs re_base+8..11
    out4[3] = simde_mm_unpackhi_epi16(y0r_128[1], y0i_128[1]); // REs re_base+12..15
    const uint32_t re_base = (uint32_t)i * 8;
    uint32_t rem = (length > re_base) ? (length - re_base) : 0;
    if (rem > 16)
      rem = 16;
    memcpy(&stream0_out[re_base * 2], out4, (size_t)rem * 2 * sizeof(int16_t));
  }
#endif
}

#ifdef USE_128BIT
// calculate interference magnitude
// tmp_result = ones in shorts corr. to interval 2<=x<=4, tmp_result2 interval < 2, tmp_result3 interval 4<x<6 and tmp_result4
// interval x>6
static inline simde__m128i interference_abs_64qam_epi16(simde__m128i psi,
                                                        simde__m128i int_ch_mag,
                                                        simde__m128i int_two_ch_mag,
                                                        simde__m128i int_three_ch_mag,
                                                        simde__m128i c1,
                                                        simde__m128i c3,
                                                        simde__m128i c5,
                                                        simde__m128i c7)
{
  simde__m128i tmp_result = simde_mm_cmpgt_epi16(int_two_ch_mag, psi);
  simde__m128i tmp_result3 = simde_mm_xor_si128(tmp_result, allones128());
  simde__m128i tmp_result2 = simde_mm_cmpgt_epi16(int_ch_mag, psi);
  tmp_result = simde_mm_xor_si128(tmp_result, tmp_result2);
  simde__m128i tmp_result4 = simde_mm_cmpgt_epi16(psi, int_three_ch_mag);
  tmp_result3 = simde_mm_xor_si128(tmp_result3, tmp_result4);
  tmp_result = simde_mm_and_si128(tmp_result, c3);
  tmp_result2 = simde_mm_and_si128(tmp_result2, c1);
  tmp_result3 = simde_mm_and_si128(tmp_result3, c5);
  tmp_result4 = simde_mm_and_si128(tmp_result4, c7);
  tmp_result = simde_mm_or_si128(tmp_result, tmp_result2);
  tmp_result3 = simde_mm_or_si128(tmp_result3, tmp_result4);
  return simde_mm_or_si128(tmp_result, tmp_result3);
}

// Calculates psi_a = psi_r * a_r + psi_i * a_i
static inline simde__m128i prodsum_psi_a_epi16(simde__m128i psi_r, simde__m128i a_r, simde__m128i psi_i, simde__m128i a_i)
{
  simde__m128i tmp_result = simde_mm_mulhi_epi16(psi_r, a_r);
  tmp_result = simde_mm_slli_epi16(tmp_result, 1);
  simde__m128i tmp_result2 = simde_mm_mulhi_epi16(psi_i, a_i);
  tmp_result2 = simde_mm_slli_epi16(tmp_result2, 1);
  return simde_mm_adds_epi16(tmp_result, tmp_result2);
}

// Calculate interference magnitude
static inline simde__m128i interference_abs_epi16(simde__m128i psi, simde__m128i int_ch_mag, simde__m128i c1, simde__m128i c2)
{
  simde__m128i tmp_result = simde_mm_cmplt_epi16(psi, int_ch_mag);
  simde__m128i tmp_result2 = simde_mm_xor_si128(tmp_result, allones128());
  tmp_result = simde_mm_and_si128(tmp_result, c1);
  tmp_result2 = simde_mm_and_si128(tmp_result2, c2);
  return simde_mm_or_si128(tmp_result, tmp_result2);
}

// Calculates a_sq = int_ch_mag * (a_r^2 + a_i^2) * scale_factor
static inline simde__m128i square_a_epi16(simde__m128i a_r, simde__m128i a_i, simde__m128i int_ch_mag, simde__m128i scale_factor)
{
  simde__m128i tmp_result = simde_mm_mulhi_epi16(a_r, a_r);
  tmp_result = simde_mm_slli_epi16(tmp_result, 1);
  tmp_result = simde_mm_mulhi_epi16(tmp_result, scale_factor);
  tmp_result = simde_mm_slli_epi16(tmp_result, 1);
  tmp_result = simde_mm_mulhi_epi16(tmp_result, int_ch_mag);
  tmp_result = simde_mm_slli_epi16(tmp_result, 1);
  simde__m128i tmp_result2 = simde_mm_mulhi_epi16(a_i, a_i);
  tmp_result2 = simde_mm_slli_epi16(tmp_result2, 1);
  tmp_result2 = simde_mm_mulhi_epi16(tmp_result2, scale_factor);
  tmp_result2 = simde_mm_slli_epi16(tmp_result2, 1);
  tmp_result2 = simde_mm_mulhi_epi16(tmp_result2, int_ch_mag);
  tmp_result2 = simde_mm_slli_epi16(tmp_result2, 1);
  return simde_mm_adds_epi16(tmp_result, tmp_result2);
}

// calculates a_sq = int_ch_mag*(a_r^2 + a_i^2)*scale_factor for 64-QAM
static inline simde__m128i square_a_64qam_epi16(simde__m128i a_r,
                                                simde__m128i a_i,
                                                simde__m128i int_ch_mag,
                                                simde__m128i scale_factor)
{
  simde__m128i tmp_result = simde_mm_mulhi_epi16(a_r, a_r);
  tmp_result = simde_mm_slli_epi16(tmp_result, 1);
  tmp_result = simde_mm_mulhi_epi16(tmp_result, scale_factor);
  tmp_result = simde_mm_slli_epi16(tmp_result, 3);
  tmp_result = simde_mm_mulhi_epi16(tmp_result, int_ch_mag);
  tmp_result = simde_mm_slli_epi16(tmp_result, 1);
  simde__m128i tmp_result2 = simde_mm_mulhi_epi16(a_i, a_i);
  tmp_result2 = simde_mm_slli_epi16(tmp_result2, 1);
  tmp_result2 = simde_mm_mulhi_epi16(tmp_result2, scale_factor);
  tmp_result2 = simde_mm_slli_epi16(tmp_result2, 3);
  tmp_result2 = simde_mm_mulhi_epi16(tmp_result2, int_ch_mag);
  tmp_result2 = simde_mm_slli_epi16(tmp_result2, 1);
  return simde_mm_adds_epi16(tmp_result, tmp_result2);
}

static inline simde__m128i max_epi16(simde__m128i m0,
                                     simde__m128i m1,
                                     simde__m128i m2,
                                     simde__m128i m3,
                                     simde__m128i m4,
                                     simde__m128i m5,
                                     simde__m128i m6,
                                     simde__m128i m7)
{
  simde__m128i a0 = simde_mm_max_epi16(m0, m1);
  simde__m128i a1 = simde_mm_max_epi16(m2, m3);
  simde__m128i a2 = simde_mm_max_epi16(m4, m5);
  simde__m128i a3 = simde_mm_max_epi16(m6, m7);
  simde__m128i b0 = simde_mm_max_epi16(a0, a1);
  simde__m128i b1 = simde_mm_max_epi16(a2, a3);
  return simde_mm_max_epi16(b0, b1);
}

#else

// calculate interference magnitude
// tmp_result = ones in shorts corr. to interval 2<=x<=4, tmp_result2 interval < 2, tmp_result3 interval 4<x<6 and tmp_result4
// interval x>6
static inline simde__m256i interference_abs_64qam_epi16_256(simde__m256i psi,
                                                            simde__m256i int_ch_mag,
                                                            simde__m256i int_two_ch_mag,
                                                            simde__m256i int_three_ch_mag,
                                                            simde__m256i c1,
                                                            simde__m256i c3,
                                                            simde__m256i c5,
                                                            simde__m256i c7)
{
  simde__m256i tmp_result = simde_mm256_cmpgt_epi16(int_two_ch_mag, psi);
  simde__m256i tmp_result3 = simde_mm256_xor_si256(tmp_result, allones256());
  simde__m256i tmp_result2 = simde_mm256_cmpgt_epi16(int_ch_mag, psi);
  tmp_result = simde_mm256_xor_si256(tmp_result, tmp_result2);
  simde__m256i tmp_result4 = simde_mm256_cmpgt_epi16(psi, int_three_ch_mag);
  tmp_result3 = simde_mm256_xor_si256(tmp_result3, tmp_result4);
  tmp_result = simde_mm256_and_si256(tmp_result, c3);
  tmp_result2 = simde_mm256_and_si256(tmp_result2, c1);
  tmp_result3 = simde_mm256_and_si256(tmp_result3, c5);
  tmp_result4 = simde_mm256_and_si256(tmp_result4, c7);
  tmp_result = simde_mm256_or_si256(tmp_result, tmp_result2);
  tmp_result3 = simde_mm256_or_si256(tmp_result3, tmp_result4);
  return simde_mm256_or_si256(tmp_result, tmp_result3);
}

// calculates psi_a = psi_r*a_r + psi_i*a_i
static inline simde__m256i prodsum_psi_a_epi16_256(simde__m256i psi_r, simde__m256i a_r, simde__m256i psi_i, simde__m256i a_i)
{
  simde__m256i tmp_result = simde_mm256_mulhi_epi16(psi_r, a_r);
  tmp_result = simde_mm256_slli_epi16(tmp_result, 1);
  simde__m256i tmp_result2 = simde_mm256_mulhi_epi16(psi_i, a_i);
  tmp_result2 = simde_mm256_slli_epi16(tmp_result2, 1);
  return simde_mm256_adds_epi16(tmp_result, tmp_result2);
}

// Calculate interference magnitude
static inline simde__m256i interference_abs_epi16_256(simde__m256i psi, simde__m256i int_ch_mag, simde__m256i c1, simde__m256i c2)
{
  simde__m256i tmp_result = simde_mm256_cmpgt_epi16(int_ch_mag, psi);
  simde__m256i tmp_result2 = simde_mm256_xor_si256(tmp_result, allones256());
  tmp_result = simde_mm256_and_si256(tmp_result, c1);
  tmp_result2 = simde_mm256_and_si256(tmp_result2, c2);
  return simde_mm256_or_si256(tmp_result, tmp_result2);
}

// Calculates a_sq = int_ch_mag * (a_r^2 + a_i^2) * scale_factor
static inline simde__m256i square_a_epi16_256(simde__m256i a_r,
                                              simde__m256i a_i,
                                              simde__m256i int_ch_mag,
                                              simde__m256i scale_factor)
{
  simde__m256i tmp_result = simde_mm256_mulhi_epi16(a_r, a_r);
  tmp_result = simde_mm256_slli_epi16(tmp_result, 1);
  tmp_result = simde_mm256_mulhi_epi16(tmp_result, scale_factor);
  tmp_result = simde_mm256_slli_epi16(tmp_result, 1);
  tmp_result = simde_mm256_mulhi_epi16(tmp_result, int_ch_mag);
  tmp_result = simde_mm256_slli_epi16(tmp_result, 1);
  simde__m256i tmp_result2 = simde_mm256_mulhi_epi16(a_i, a_i);
  tmp_result2 = simde_mm256_slli_epi16(tmp_result2, 1);
  tmp_result2 = simde_mm256_mulhi_epi16(tmp_result2, scale_factor);
  tmp_result2 = simde_mm256_slli_epi16(tmp_result2, 1);
  tmp_result2 = simde_mm256_mulhi_epi16(tmp_result2, int_ch_mag);
  tmp_result2 = simde_mm256_slli_epi16(tmp_result2, 1);
  return simde_mm256_adds_epi16(tmp_result, tmp_result2);
}

// calculates a_sq = int_ch_mag*(a_r^2 + a_i^2)*scale_factor for 64-QAM
static inline simde__m256i square_a_64qam_epi16_256(simde__m256i a_r,
                                                    simde__m256i a_i,
                                                    simde__m256i int_ch_mag,
                                                    simde__m256i scale_factor)
{
  simde__m256i tmp_result = simde_mm256_mulhi_epi16(a_r, a_r);
  tmp_result = simde_mm256_slli_epi16(tmp_result, 1);
  tmp_result = simde_mm256_mulhi_epi16(tmp_result, scale_factor);
  tmp_result = simde_mm256_slli_epi16(tmp_result, 3);
  tmp_result = simde_mm256_mulhi_epi16(tmp_result, int_ch_mag);
  tmp_result = simde_mm256_slli_epi16(tmp_result, 1);
  simde__m256i tmp_result2 = simde_mm256_mulhi_epi16(a_i, a_i);
  tmp_result2 = simde_mm256_slli_epi16(tmp_result2, 1);
  tmp_result2 = simde_mm256_mulhi_epi16(tmp_result2, scale_factor);
  tmp_result2 = simde_mm256_slli_epi16(tmp_result2, 3);
  tmp_result2 = simde_mm256_mulhi_epi16(tmp_result2, int_ch_mag);
  tmp_result2 = simde_mm256_slli_epi16(tmp_result2, 1);
  return simde_mm256_adds_epi16(tmp_result, tmp_result2);
}

static inline simde__m256i max_epi16_256(simde__m256i m0,
                                         simde__m256i m1,
                                         simde__m256i m2,
                                         simde__m256i m3,
                                         simde__m256i m4,
                                         simde__m256i m5,
                                         simde__m256i m6,
                                         simde__m256i m7)
{
  simde__m256i a0 = simde_mm256_max_epi16(m0, m1);
  simde__m256i a1 = simde_mm256_max_epi16(m2, m3);
  simde__m256i a2 = simde_mm256_max_epi16(m4, m5);
  simde__m256i a3 = simde_mm256_max_epi16(m6, m7);
  simde__m256i b0 = simde_mm256_max_epi16(a0, a1);
  simde__m256i b1 = simde_mm256_max_epi16(a2, a3);
  return simde_mm256_max_epi16(b0, b1);
}

#endif

/*
 * This function computes the LLRs of stream 0 (s_0) in presence of the interfering stream 1 (s_1) assuming that both symbols are
 * 16QAM. It can be used for both MU-MIMO interference-aware receiver or for SU-MIMO receivers.
 *
 * Input:
 *   stream0_in:  MF filter output for 1st stream, i.e., y0' = h0'*y0
 *   stream1_in:  MF filter output for 2nd stream, i.e., y1' = h1'*y0
 *   ch_mag:      2*h0/sqrt(10), [Re0 Im0 Re1 Im1] s.t. Im0=Re0, Im1=Re1, etc
 *   ch_mag_i:    2*h1/sqrt(10), [Re0 Im0 Re1 Im1] s.t. Im0=Re0, Im1=Re1, etc
 *   rho01:       Channel cross correlation, i.e., rho01 = h0'*h1
 *   length:      Number of resource elements
 *
 * Output:
 *   stream0_out: Output LLRs for 1st stream
 */
void nr_qam16_llr_2layer(c16_t *stream0_in,
                         c16_t *stream1_in,
                         c16_t *ch_mag,
                         c16_t *ch_mag_i,
                         int16_t *stream0_out,
                         c16_t *rho01,
                         uint32_t length)
{
#if defined(__riscv) && defined(__riscv_vector)
  /* 2-layer 16QAM LLR. vlseg2 = free re/im deinterleave, vsseg4e16 = 4 LLRs/RE.
   * rho_rs/psi/y0_s/bit-metrics spill to int16 scratch rows: sizeless RVV vectors
   * can't be arrayed AND 16 live bit-metrics exceed the 32 registers. Constants:
   * 1/sqrt10=20724(Q16)/10362(Q15), 3/sqrt10=31086(Q15), sqrt10/4=25905, 9/2/sqrt10=23315. */
  const int16_t *p0 = (const int16_t *)stream0_in, *p1 = (const int16_t *)stream1_in;
  const int16_t *pr = (const int16_t *)rho01, *pm = (const int16_t *)ch_mag, *pmi = (const int16_t *)ch_mag_i;
  const uint8_t idx[16] = {4, 6, 5, 7, 0, 2, 1, 3, 0, 2, 1, 3, 4, 6, 5, 7};
  enum { VM = 64 };
  int16_t rrs[8][VM], psi_rs[16][VM], psi_is[16][VM], y0s[8][VM], bm[16][VM];
  for (uint32_t nn = 0; nn < length;) {
    size_t vl = __riscv_vsetvl_e16m1(length - nn);
    uint32_t o = 2 * nn;
#define MH(x, c) rvq_mulhi((x), (c), vl)
#define SL1(x) __riscv_vsll_vx_i16m1((x), 1, vl)
#define SL2(x) __riscv_vsll_vx_i16m1((x), 2, vl)
#define AD(a, b) __riscv_vsadd_vv_i16m1((a), (b), vl)
#define SU(a, b) __riscv_vssub_vv_i16m1((a), (b), vl)
#define AB(x) __riscv_vmax_vv_i16m1((x), __riscv_vneg_v_i16m1((x), vl), vl)
#define MX(a, b) __riscv_vmax_vv_i16m1((a), (b), vl)
#define ST(buf, v) __riscv_vse16_v_i16m1((buf), (v), vl)
#define LD(buf) __riscv_vle16_v_i16m1((buf), vl)
#define MXb(a, c, d, e, f, g, h, k) \
  MX(MX(MX(LD(bm[a]), LD(bm[c])), MX(LD(bm[d]), LD(bm[e]))), MX(MX(LD(bm[f]), LD(bm[g])), MX(LD(bm[h]), LD(bm[k]))))
    vint16m1x2_t RH = __riscv_vlseg2e16_v_i16m1x2(pr + o, vl);
    vint16m1_t rr = __riscv_vget_v_i16m1x2_i16m1(RH, 0), ri = __riscv_vget_v_i16m1x2_i16m1(RH, 1);
    vint16m1_t rho_rpi = AD(rr, ri), rho_rmi = SU(rr, ri);
    ST(rrs[0], MH(rho_rpi, 20724)); ST(rrs[4], MH(rho_rmi, 20724));
    ST(rrs[3], SL1(MH(rho_rpi, 31086))); ST(rrs[7], SL1(MH(rho_rmi, 31086)));
    vint16m1_t x4 = MH(rr, 20724), x5 = SL1(MH(ri, 31086)); ST(rrs[1], AD(x4, x5)); ST(rrs[5], SU(x4, x5));
    vint16m1_t x6 = SL1(MH(rr, 31086)), x7 = MH(ri, 20724); ST(rrs[2], AD(x6, x7)); ST(rrs[6], SU(x6, x7));
    vint16m1x2_t S1 = __riscv_vlseg2e16_v_i16m1x2(p1 + o, vl);
    vint16m1_t y1r = __riscv_vget_v_i16m1x2_i16m1(S1, 0), y1i = __riscv_vget_v_i16m1x2_i16m1(S1, 1);
    for (int j = 0; j < 8; j++) ST(psi_rs[j], AB(SU(LD(rrs[j]), y1r)));
    for (int j = 8; j < 16; j++) ST(psi_rs[j], AB(AD(LD(rrs[(j - 4) & 7]), y1r)));
    for (int k = 0; k < 16; k += 8)
      for (int j = k; j < k + 4; j++) {
        ST(psi_is[j], AB(SU(LD(rrs[idx[j]]), y1i)));
        ST(psi_is[j + 4], AB(AD(LD(rrs[idx[j + 4]]), y1i)));
      }
    vint16m1x2_t S0 = __riscv_vlseg2e16_v_i16m1x2(p0 + o, vl);
    vint16m1_t y0r = __riscv_vget_v_i16m1x2_i16m1(S0, 0), y0i = __riscv_vget_v_i16m1x2_i16m1(S0, 1);
    vint16m1_t chd = __riscv_vget_v_i16m1x2_i16m1(__riscv_vlseg2e16_v_i16m1x2(pm + o, vl), 0);
    vint16m1_t chi = __riscv_vget_v_i16m1x2_i16m1(__riscv_vlseg2e16_v_i16m1x2(pmi + o, vl), 0);
    vint16m1_t y0ros = MH(y0r, 20724), y0ios = MH(y0i, 20724), y0r3 = SL1(MH(y0r, 31086)), y0i3 = SL1(MH(y0i, 31086));
    ST(y0s[0], AD(y0ros, y0ios)); ST(y0s[4], SU(y0ros, y0ios)); ST(y0s[1], AD(y0ros, y0i3)); ST(y0s[5], SU(y0ros, y0i3));
    ST(y0s[2], AD(y0r3, y0ios)); ST(y0s[6], SU(y0r3, y0ios)); ST(y0s[3], AD(y0r3, y0i3)); ST(y0s[7], SU(y0r3, y0i3));
    vint16m1_t cm10 = MH(chd, 10362), cm2 = SL1(MH(chd, 25905)), cm9 = SL2(MH(chd, 23315));
    for (int j = 0; j < 16; j++) {
      vint16m1_t prj = LD(psi_rs[j]), pij = LD(psi_is[j]);
      vint16m1_t ar = rvq_interf(prj, chi, 10362, 31086, vl), ai = rvq_interf(pij, chi, 10362, 31086, vl);
      vint16m1_t base = SU(rvq_prodsum(prj, ar, pij, ai, vl), rvq_square(ar, ai, chi, 25905, vl));
      vint16m1_t cm = ((j & 3) == 0) ? cm10 : ((j & 3) == 3) ? cm9 : cm2;
      vint16m1_t y = (j < 8) ? LD(y0s[j]) : LD(y0s[(j - 4) & 7]);
      ST(bm[j], (j < 8) ? SU(AD(base, y), cm) : SU(SU(base, y), cm));
    }
    vint16m1_t L1 = SU(MXb(0, 1, 2, 3, 4, 5, 6, 7), MXb(8, 9, 10, 11, 12, 13, 14, 15));
    vint16m1_t L2 = SU(MXb(0, 1, 3, 2, 8, 9, 10, 11), MXb(4, 5, 6, 7, 12, 13, 14, 15));
    vint16m1_t L3 = SU(MXb(0, 1, 4, 5, 8, 9, 12, 13), MXb(2, 3, 6, 7, 10, 11, 14, 15));
    vint16m1_t L4 = SU(MXb(0, 2, 4, 6, 8, 10, 12, 14), MXb(1, 3, 5, 7, 9, 11, 13, 15));
    __riscv_vsseg4e16_v_i16m1x4(stream0_out + 4 * nn, __riscv_vcreate_v_i16m1x4(L1, L2, L3, L4), vl);
#undef MH
#undef SL1
#undef SL2
#undef AD
#undef SU
#undef AB
#undef MX
#undef ST
#undef LD
#undef MXb
    nn += (uint32_t)vl;
  }
#elif defined(USE_128BIT)
  simde__m128i *rho01_128i = (simde__m128i *)rho01;
  simde__m128i *stream0_128i_in = (simde__m128i *)stream0_in;
  simde__m128i *stream1_128i_in = (simde__m128i *)stream1_in;
  simde__m128i *ch_mag_128i = (simde__m128i *)ch_mag;
  simde__m128i *ch_mag_128i_i = (simde__m128i *)ch_mag_i;

  simde__m128i ONE_OVER_SQRT_10 = simde_mm_set1_epi16(20724); // round(1/sqrt(10)*2^16)
  simde__m128i ONE_OVER_SQRT_10_Q15 = simde_mm_set1_epi16(10362); // round(1/sqrt(10)*2^15)
  simde__m128i THREE_OVER_SQRT_10 = simde_mm_set1_epi16(31086); // round(3/sqrt(10)*2^15)
  simde__m128i SQRT_10_OVER_FOUR = simde_mm_set1_epi16(25905); // round(sqrt(10)/4*2^15)
  simde__m128i ONE_OVER_TWO_SQRT_10 = simde_mm_set1_epi16(10362); // round(1/2/sqrt(10)*2^16)
  simde__m128i NINE_OVER_TWO_SQRT_10 = simde_mm_set1_epi16(23315); // round(9/2/sqrt(10)*2^14)
  simde__m128i ch_mag_des, ch_mag_int;
  simde__m128i y0r_over_sqrt10;
  simde__m128i y0i_over_sqrt10;
  simde__m128i y0r_three_over_sqrt10;
  simde__m128i y0i_three_over_sqrt10;
  simde__m128i ch_mag_over_10;
  simde__m128i ch_mag_over_2;
  simde__m128i ch_mag_9_over_10;

  simde__m128i xmm0;
  simde__m128i xmm1;
  simde__m128i xmm2;
  simde__m128i xmm3;
  simde__m128i xmm4;
  simde__m128i xmm5;
  simde__m128i xmm6;
  simde__m128i xmm7;

  simde__m128i rho_rpi;
  simde__m128i rho_rmi;
  simde__m128i rho_rs[8];
  simde__m128i psi_rs[16];
  simde__m128i psi_is[16];
  simde__m128i a_rs[16];
  simde__m128i a_is[16];
  simde__m128i psi_as[16];
  simde__m128i a_sqs[16];
  simde__m128i y0_s[8];

  simde__m128i y0r;
  simde__m128i y0i;
  simde__m128i y1r;
  simde__m128i y1i;

  // In one iteration, we deal with 8 REs
  for (int i = 0; i < (length + 3) >> 2; i += 2) {
    // Get rho
    oai_mm_separate_real_imag_parts(&xmm2, &xmm3, rho01_128i[i], rho01_128i[i + 1]);
    rho_rpi = simde_mm_adds_epi16(xmm2, xmm3); // rho = Re(rho) + Im(rho)
    rho_rmi = simde_mm_subs_epi16(xmm2, xmm3); // rho* = Re(rho) - Im(rho)

    // Compute the different rhos
    rho_rs[0] = simde_mm_mulhi_epi16(rho_rpi, ONE_OVER_SQRT_10);
    rho_rs[4] = simde_mm_mulhi_epi16(rho_rmi, ONE_OVER_SQRT_10);
    rho_rs[3] = simde_mm_slli_epi16(simde_mm_mulhi_epi16(rho_rpi, THREE_OVER_SQRT_10), 1);
    rho_rs[7] = simde_mm_slli_epi16(simde_mm_mulhi_epi16(rho_rmi, THREE_OVER_SQRT_10), 1);

    xmm4 = simde_mm_mulhi_epi16(xmm2, ONE_OVER_SQRT_10); // Re(rho)
    xmm5 = simde_mm_mulhi_epi16(xmm3, THREE_OVER_SQRT_10); // Im(rho)
    xmm5 = simde_mm_slli_epi16(xmm5, 1);

    rho_rs[1] = simde_mm_adds_epi16(xmm4, xmm5);
    rho_rs[5] = simde_mm_subs_epi16(xmm4, xmm5);

    xmm6 = simde_mm_mulhi_epi16(xmm2, THREE_OVER_SQRT_10); // Re(rho)
    xmm7 = simde_mm_mulhi_epi16(xmm3, ONE_OVER_SQRT_10); // Im(rho)
    xmm6 = simde_mm_slli_epi16(xmm6, 1);

    rho_rs[2] = simde_mm_adds_epi16(xmm6, xmm7);
    rho_rs[6] = simde_mm_subs_epi16(xmm6, xmm7);

    // Rearrange interfering MF output
    oai_mm_separate_real_imag_parts(&y1r, &y1i, stream1_128i_in[i], stream1_128i_in[i + 1]);

    // |  [Re(rho)+ Im(rho)]/sqrt(10) - y1r  |
    for (int j = 0; j < 8; j++) { // psi_rs[0~7], rho_rs[0~7]
      psi_rs[j] = simde_mm_abs_epi16(simde_mm_subs_epi16(rho_rs[j], y1r));
    }
    for (int j = 8; j < 16; j++) { // psi_rs[8~16], rho_rs[4,5,6,7,0,1,2,3]
      psi_rs[j] = simde_mm_abs_epi16(simde_mm_adds_epi16(rho_rs[(j - 4) & 7], y1r));
    }
    const uint8_t rho_rs_indexes[16] = {4, 6, 5, 7, 0, 2, 1, 3, 0, 2, 1, 3, 4, 6, 5, 7};
    for (int k = 0; k < 16;
         k += 8) { // psi_is[0~15], sub(rho_rs[4,6,5,7]), add(rho_rs[0,2,1,3]), sub(rho_rs[0,2,1,3]), add(rho_rs[4,6,5,7])
      for (int j = k; j < k + 4; j++) {
        psi_is[j] = simde_mm_abs_epi16(simde_mm_subs_epi16(rho_rs[rho_rs_indexes[j]], y1i));
        psi_is[j + 4] = simde_mm_abs_epi16(simde_mm_adds_epi16(rho_rs[rho_rs_indexes[j + 4]], y1i));
      }
    }

    // Rearrange desired MF output
    oai_mm_separate_real_imag_parts(&y0r, &y0i, stream0_128i_in[i], stream0_128i_in[i + 1]);

    // Rearrange desired channel magnitudes
    // [|h|^2(1),|h|^2(2),|h|^2(3),|h|^2(4)]*(2/sqrt(10))
    oai_mm_separate_real_imag_parts(&ch_mag_des, &xmm2, ch_mag_128i[i], ch_mag_128i[i + 1]);

    // Rearrange interfering channel magnitudes
    oai_mm_separate_real_imag_parts(&ch_mag_int, &xmm2, ch_mag_128i_i[i], ch_mag_128i_i[i + 1]);

    // Scale MF output of desired signal
    y0r_over_sqrt10 = simde_mm_mulhi_epi16(y0r, ONE_OVER_SQRT_10);
    y0i_over_sqrt10 = simde_mm_mulhi_epi16(y0i, ONE_OVER_SQRT_10);
    y0r_three_over_sqrt10 = simde_mm_slli_epi16(simde_mm_mulhi_epi16(y0r, THREE_OVER_SQRT_10), 1);
    y0i_three_over_sqrt10 = simde_mm_slli_epi16(simde_mm_mulhi_epi16(y0i, THREE_OVER_SQRT_10), 1);

    // Compute necessary combination of required terms
    y0_s[0] = simde_mm_adds_epi16(y0r_over_sqrt10, y0i_over_sqrt10);
    y0_s[4] = simde_mm_subs_epi16(y0r_over_sqrt10, y0i_over_sqrt10);

    y0_s[1] = simde_mm_adds_epi16(y0r_over_sqrt10, y0i_three_over_sqrt10);
    y0_s[5] = simde_mm_subs_epi16(y0r_over_sqrt10, y0i_three_over_sqrt10);

    y0_s[2] = simde_mm_adds_epi16(y0r_three_over_sqrt10, y0i_over_sqrt10);
    y0_s[6] = simde_mm_subs_epi16(y0r_three_over_sqrt10, y0i_over_sqrt10);

    y0_s[3] = simde_mm_adds_epi16(y0r_three_over_sqrt10, y0i_three_over_sqrt10);
    y0_s[7] = simde_mm_subs_epi16(y0r_three_over_sqrt10, y0i_three_over_sqrt10);

    for (int j = 0; j < 16; j++) {
      // Compute optimal interfering symbol magnitude
      a_rs[j] = interference_abs_epi16(psi_rs[j], ch_mag_int, ONE_OVER_SQRT_10_Q15, THREE_OVER_SQRT_10);
      a_is[j] = interference_abs_epi16(psi_is[j], ch_mag_int, ONE_OVER_SQRT_10_Q15, THREE_OVER_SQRT_10);

      // Calculation of groups of two terms in the bit metric involving product of psi and interference magnitude
      psi_as[j] = prodsum_psi_a_epi16(psi_rs[j], a_rs[j], psi_is[j], a_is[j]);

      // squared interference magnitude times int. ch. power
      a_sqs[j] = square_a_epi16(a_rs[j], a_is[j], ch_mag_int, SQRT_10_OVER_FOUR);
    }

    // Computing different multiples of channel norms
    ch_mag_over_10 = simde_mm_mulhi_epi16(ch_mag_des, ONE_OVER_TWO_SQRT_10);
    ch_mag_over_2 = simde_mm_mulhi_epi16(ch_mag_des, SQRT_10_OVER_FOUR);
    ch_mag_over_2 = simde_mm_slli_epi16(ch_mag_over_2, 1);
    ch_mag_9_over_10 = simde_mm_mulhi_epi16(ch_mag_des, NINE_OVER_TWO_SQRT_10);
    ch_mag_9_over_10 = simde_mm_slli_epi16(ch_mag_9_over_10, 2);

    /// Compute bit metrics (lambda)
    simde__m128i bit_mets[16];
    for (int j = 0; j < 8; j += 4) {
      bit_mets[j + 0] = simde_mm_subs_epi16(psi_as[j + 0], a_sqs[j + 0]);
      bit_mets[j + 0] = simde_mm_adds_epi16(bit_mets[j + 0], y0_s[j + 0]);
      bit_mets[j + 0] = simde_mm_subs_epi16(bit_mets[j + 0], ch_mag_over_10);

      bit_mets[j + 1] = simde_mm_subs_epi16(psi_as[j + 1], a_sqs[j + 1]);
      bit_mets[j + 1] = simde_mm_adds_epi16(bit_mets[j + 1], y0_s[j + 1]);
      bit_mets[j + 1] = simde_mm_subs_epi16(bit_mets[j + 1], ch_mag_over_2);
      bit_mets[j + 2] = simde_mm_subs_epi16(psi_as[j + 2], a_sqs[j + 2]);
      bit_mets[j + 2] = simde_mm_adds_epi16(bit_mets[j + 2], y0_s[j + 2]);
      bit_mets[j + 2] = simde_mm_subs_epi16(bit_mets[j + 2], ch_mag_over_2);

      bit_mets[j + 3] = simde_mm_subs_epi16(psi_as[j + 3], a_sqs[j + 3]);
      bit_mets[j + 3] = simde_mm_adds_epi16(bit_mets[j + 3], y0_s[j + 3]);
      bit_mets[j + 3] = simde_mm_subs_epi16(bit_mets[j + 3], ch_mag_9_over_10);
    }
    for (int j = 8; j < 16; j += 4) {
      bit_mets[j + 0] = simde_mm_subs_epi16(psi_as[j + 0], a_sqs[j + 0]);
      bit_mets[j + 0] = simde_mm_subs_epi16(bit_mets[j + 0], y0_s[(j - 4) & 0x07]);
      bit_mets[j + 0] = simde_mm_subs_epi16(bit_mets[j + 0], ch_mag_over_10);

      bit_mets[j + 1] = simde_mm_subs_epi16(psi_as[j + 1], a_sqs[j + 1]);
      bit_mets[j + 1] = simde_mm_subs_epi16(bit_mets[j + 1], y0_s[(j - 3) & 0x07]);
      bit_mets[j + 1] = simde_mm_subs_epi16(bit_mets[j + 1], ch_mag_over_2);
      bit_mets[j + 2] = simde_mm_subs_epi16(psi_as[j + 2], a_sqs[j + 2]);
      bit_mets[j + 2] = simde_mm_subs_epi16(bit_mets[j + 2], y0_s[(j - 2) & 0x07]);
      bit_mets[j + 2] = simde_mm_subs_epi16(bit_mets[j + 2], ch_mag_over_2);

      bit_mets[j + 3] = simde_mm_subs_epi16(psi_as[j + 3], a_sqs[j + 3]);
      bit_mets[j + 3] = simde_mm_subs_epi16(bit_mets[j + 3], y0_s[(j - 1) & 0x07]);
      bit_mets[j + 3] = simde_mm_subs_epi16(bit_mets[j + 3], ch_mag_9_over_10);
    }
    /// Compute the LLRs

    // LLR = lambda(c==1) - lambda(c==0)

    // LLR of the first bit: Bit = 1
    simde__m128i logmax_num_re0 =
        max_epi16(bit_mets[8], bit_mets[9], bit_mets[10], bit_mets[11], bit_mets[12], bit_mets[13], bit_mets[14], bit_mets[15]);
    // LLR of the first bit: Bit = 0
    simde__m128i logmax_den_re0 =
        max_epi16(bit_mets[0], bit_mets[1], bit_mets[2], bit_mets[3], bit_mets[4], bit_mets[5], bit_mets[6], bit_mets[7]);
    // LLR of the second bit: Bit = 1
    simde__m128i logmax_num_re1 =
        max_epi16(bit_mets[4], bit_mets[5], bit_mets[6], bit_mets[7], bit_mets[12], bit_mets[13], bit_mets[14], bit_mets[15]);
    // LLR of the second bit: Bit = 0
    simde__m128i logmax_den_re1 =
        max_epi16(bit_mets[0], bit_mets[1], bit_mets[3], bit_mets[2], bit_mets[8], bit_mets[9], bit_mets[10], bit_mets[11]);
    // LLR of the third bit: Bit = 1
    simde__m128i logmax_num_im0 =
        max_epi16(bit_mets[2], bit_mets[3], bit_mets[6], bit_mets[7], bit_mets[10], bit_mets[11], bit_mets[14], bit_mets[15]);
    // LLR of the third bit: Bit = 0
    simde__m128i logmax_den_im0 =
        max_epi16(bit_mets[0], bit_mets[1], bit_mets[4], bit_mets[5], bit_mets[8], bit_mets[9], bit_mets[12], bit_mets[13]);
    // LLR of the fourth bit: Bit = 1
    simde__m128i logmax_num_im1 =
        max_epi16(bit_mets[1], bit_mets[3], bit_mets[5], bit_mets[7], bit_mets[9], bit_mets[11], bit_mets[13], bit_mets[15]);
    // LLR of the fourth bit: Bit = 0
    simde__m128i logmax_den_im1 =
        max_epi16(bit_mets[0], bit_mets[2], bit_mets[4], bit_mets[6], bit_mets[8], bit_mets[10], bit_mets[12], bit_mets[14]);

    y0r = simde_mm_subs_epi16(logmax_den_re0,
                              logmax_num_re0); // LLR of first bit  [L1(1), L1(2), L1(3), L1(4), L1(5), L1(6), L1(7), L1(8)]
    y1r = simde_mm_subs_epi16(logmax_den_re1,
                              logmax_num_re1); // LLR of second bit [L2(1), L2(2), L2(3), L2(4), L2(5), L2(6), L2(7), L2(8)]
    y0i = simde_mm_subs_epi16(logmax_den_im0,
                              logmax_num_im0); // LLR of third bit  [L3(1), L3(2), L3(3), L3(4), L3(5), L3(6), L3(7), L3(8)]
    y1i = simde_mm_subs_epi16(logmax_den_im1,
                              logmax_num_im1); // LLR of fourth bit [L4(1), L4(2), L4(3), L4(4), L4(5), L4(6), L4(7), L4(8)]

    // Pack LLRs in output
    xmm0 = simde_mm_unpacklo_epi16(y0r, y1r); // [L1(1), L2(1), L1(2), L2(2), L1(3), L2(3), L1(4), L2(4)]
    xmm1 = simde_mm_unpackhi_epi16(y0r, y1r); // [L1(5), L2(5), L1(6), L2(6), L1(7), L2(7), L1(8), L2(8)]
    xmm2 = simde_mm_unpacklo_epi16(y0i, y1i); // [L3(1), L4(1), L3(2), L4(2), L3(3), L4(3), L3(4), L4(4)]
    xmm3 = simde_mm_unpackhi_epi16(y0i, y1i); // [L3(5), L4(5), L3(6), L4(6), L3(7), L4(7), L3(8), L4(8)]
    // RE-exact: interleave the 8 REs [re_base, re_base+8) (2 REs per __m128i) and store only the
    // valid ones (never past `length`) so the tail does not spill into the adjacent layer (tile-safety).
    simde__m128i out4[4];
    out4[0] = simde_mm_unpacklo_epi32(xmm0, xmm2); // REs re_base+0..1
    out4[1] = simde_mm_unpackhi_epi32(xmm0, xmm2); // REs re_base+2..3
    out4[2] = simde_mm_unpacklo_epi32(xmm1, xmm3); // REs re_base+4..5
    out4[3] = simde_mm_unpackhi_epi32(xmm1, xmm3); // REs re_base+6..7
    const uint32_t re_base = (uint32_t)i * 4;
    uint32_t rem = (length > re_base) ? (length - re_base) : 0;
    if (rem > 8)
      rem = 8;
    memcpy(&stream0_out[re_base * 4], out4, (size_t)rem * 4 * sizeof(int16_t));
  }
#else
  simde__m256i *rho01_256i = (simde__m256i *)rho01;
  simde__m256i *stream0_256i_in = (simde__m256i *)stream0_in;
  simde__m256i *stream1_256i_in = (simde__m256i *)stream1_in;
  simde__m256i *ch_mag_256i = (simde__m256i *)ch_mag;
  simde__m256i *ch_mag_256i_i = (simde__m256i *)ch_mag_i;

  simde__m256i ONE_OVER_SQRT_10 = simde_mm256_set1_epi16(20724); // round(1/sqrt(10)*2^16)
  simde__m256i ONE_OVER_SQRT_10_Q15 = simde_mm256_set1_epi16(10362); // round(1/sqrt(10)*2^15)
  simde__m256i THREE_OVER_SQRT_10 = simde_mm256_set1_epi16(31086); // round(3/sqrt(10)*2^15)
  simde__m256i SQRT_10_OVER_FOUR = simde_mm256_set1_epi16(25905); // round(sqrt(10)/4*2^15)
  simde__m256i ONE_OVER_TWO_SQRT_10 = simde_mm256_set1_epi16(10362); // round(1/2/sqrt(10)*2^16)
  simde__m256i NINE_OVER_TWO_SQRT_10 = simde_mm256_set1_epi16(23315); // round(9/2/sqrt(10)*2^14)
  simde__m256i ch_mag_des, ch_mag_int;
  simde__m256i y0r_over_sqrt10;
  simde__m256i y0i_over_sqrt10;
  simde__m256i y0r_three_over_sqrt10;
  simde__m256i y0i_three_over_sqrt10;
  simde__m256i ch_mag_over_10;
  simde__m256i ch_mag_over_2;
  simde__m256i ch_mag_9_over_10;

  simde__m256i xmm2;
  simde__m256i xmm3;
  simde__m256i xmm4;
  simde__m256i xmm5;
  simde__m256i xmm6;
  simde__m256i xmm7;

  simde__m256i rho_rpi;
  simde__m256i rho_rmi;
  simde__m256i rho_rs[8];
  simde__m256i psi_rs[16];
  simde__m256i psi_is[16];
  simde__m256i a_rs[16];
  simde__m256i a_is[16];
  simde__m256i psi_as[16];
  simde__m256i a_sqs[16];
  simde__m256i y0_s[8];

  simde__m256i y0r;
  simde__m256i y0i;
  simde__m256i y1r;
  simde__m256i y1i;

  // In one iteration, we deal with 8 REs
  for (int i = 0; i < (length + 7) >> 3; i += 2) {
    // Get rho
    oai_mm256_separate_real_imag_parts(&xmm2, &xmm3, rho01_256i[i], rho01_256i[i + 1]);
    rho_rpi = simde_mm256_adds_epi16(xmm2, xmm3); // rho = Re(rho) + Im(rho)
    rho_rmi = simde_mm256_subs_epi16(xmm2, xmm3); // rho* = Re(rho) - Im(rho)

    // Compute the different rhos
    rho_rs[0] = simde_mm256_mulhi_epi16(rho_rpi, ONE_OVER_SQRT_10);
    rho_rs[4] = simde_mm256_mulhi_epi16(rho_rmi, ONE_OVER_SQRT_10);
    rho_rs[3] = simde_mm256_slli_epi16(simde_mm256_mulhi_epi16(rho_rpi, THREE_OVER_SQRT_10), 1);
    rho_rs[7] = simde_mm256_slli_epi16(simde_mm256_mulhi_epi16(rho_rmi, THREE_OVER_SQRT_10), 1);

    xmm4 = simde_mm256_mulhi_epi16(xmm2, ONE_OVER_SQRT_10); // Re(rho)
    xmm5 = simde_mm256_mulhi_epi16(xmm3, THREE_OVER_SQRT_10); // Im(rho)
    xmm5 = simde_mm256_slli_epi16(xmm5, 1);

    rho_rs[1] = simde_mm256_adds_epi16(xmm4, xmm5);
    rho_rs[5] = simde_mm256_subs_epi16(xmm4, xmm5);

    xmm6 = simde_mm256_mulhi_epi16(xmm2, THREE_OVER_SQRT_10); // Re(rho)
    xmm7 = simde_mm256_mulhi_epi16(xmm3, ONE_OVER_SQRT_10); // Im(rho)
    xmm6 = simde_mm256_slli_epi16(xmm6, 1);

    rho_rs[2] = simde_mm256_adds_epi16(xmm6, xmm7);
    rho_rs[6] = simde_mm256_subs_epi16(xmm6, xmm7);

    // Rearrange interfering MF output
    oai_mm256_separate_real_imag_parts(&y1r, &y1i, stream1_256i_in[i], stream1_256i_in[i + 1]);

    // |  [Re(rho)+ Im(rho)]/sqrt(10) - y1r  |
    for (int j = 0; j < 8; j++) { // psi_rs[0~7], rho_rs[0~7]
      psi_rs[j] = simde_mm256_abs_epi16(simde_mm256_subs_epi16(rho_rs[j], y1r));
    }
    for (int j = 8; j < 16; j++) { // psi_rs[8~16], rho_rs[4,5,6,7,0,1,2,3]
      psi_rs[j] = simde_mm256_abs_epi16(simde_mm256_adds_epi16(rho_rs[(j - 4) & 7], y1r));
    }
    const uint8_t rho_rs_indexes[16] = {4, 6, 5, 7, 0, 2, 1, 3, 0, 2, 1, 3, 4, 6, 5, 7};
    for (int k = 0; k < 16;
         k += 8) { // psi_is[0~15], sub(rho_rs[4,6,5,7]), add(rho_rs[0,2,1,3]), sub(rho_rs[0,2,1,3]), add(rho_rs[4,6,5,7])
      for (int j = k; j < k + 4; j++) {
        psi_is[j] = simde_mm256_abs_epi16(simde_mm256_subs_epi16(rho_rs[rho_rs_indexes[j]], y1i));
        psi_is[j + 4] = simde_mm256_abs_epi16(simde_mm256_adds_epi16(rho_rs[rho_rs_indexes[j + 4]], y1i));
      }
    }

    // Rearrange desired MF output
    oai_mm256_separate_real_imag_parts(&y0r, &y0i, stream0_256i_in[i], stream0_256i_in[i + 1]);

    // Rearrange desired channel magnitudes
    // [|h|^2(1),|h|^2(2),|h|^2(3),|h|^2(4)]*(2/sqrt(10))
    oai_mm256_separate_real_imag_parts(&ch_mag_des, &xmm2, ch_mag_256i[i], ch_mag_256i[i + 1]);

    // Rearrange interfering channel magnitudes
    oai_mm256_separate_real_imag_parts(&ch_mag_int, &xmm2, ch_mag_256i_i[i], ch_mag_256i_i[i + 1]);

    // Scale MF output of desired signal
    y0r_over_sqrt10 = simde_mm256_mulhi_epi16(y0r, ONE_OVER_SQRT_10);
    y0i_over_sqrt10 = simde_mm256_mulhi_epi16(y0i, ONE_OVER_SQRT_10);
    y0r_three_over_sqrt10 = simde_mm256_slli_epi16(simde_mm256_mulhi_epi16(y0r, THREE_OVER_SQRT_10), 1);
    y0i_three_over_sqrt10 = simde_mm256_slli_epi16(simde_mm256_mulhi_epi16(y0i, THREE_OVER_SQRT_10), 1);

    // Compute necessary combination of required terms
    y0_s[0] = simde_mm256_adds_epi16(y0r_over_sqrt10, y0i_over_sqrt10);
    y0_s[4] = simde_mm256_subs_epi16(y0r_over_sqrt10, y0i_over_sqrt10);

    y0_s[1] = simde_mm256_adds_epi16(y0r_over_sqrt10, y0i_three_over_sqrt10);
    y0_s[5] = simde_mm256_subs_epi16(y0r_over_sqrt10, y0i_three_over_sqrt10);

    y0_s[2] = simde_mm256_adds_epi16(y0r_three_over_sqrt10, y0i_over_sqrt10);
    y0_s[6] = simde_mm256_subs_epi16(y0r_three_over_sqrt10, y0i_over_sqrt10);

    y0_s[3] = simde_mm256_adds_epi16(y0r_three_over_sqrt10, y0i_three_over_sqrt10);
    y0_s[7] = simde_mm256_subs_epi16(y0r_three_over_sqrt10, y0i_three_over_sqrt10);

    for (int j = 0; j < 16; j++) {
      // Compute optimal interfering symbol magnitude
      a_rs[j] = interference_abs_epi16_256(psi_rs[j], ch_mag_int, ONE_OVER_SQRT_10_Q15, THREE_OVER_SQRT_10);
      a_is[j] = interference_abs_epi16_256(psi_is[j], ch_mag_int, ONE_OVER_SQRT_10_Q15, THREE_OVER_SQRT_10);

      // Calculation of groups of two terms in the bit metric involving product of psi and interference magnitude
      psi_as[j] = prodsum_psi_a_epi16_256(psi_rs[j], a_rs[j], psi_is[j], a_is[j]);

      // squared interference magnitude times int. ch. power
      a_sqs[j] = square_a_epi16_256(a_rs[j], a_is[j], ch_mag_int, SQRT_10_OVER_FOUR);
    }

    // Computing different multiples of channel norms
    ch_mag_over_10 = simde_mm256_mulhi_epi16(ch_mag_des, ONE_OVER_TWO_SQRT_10);
    ch_mag_over_2 = simde_mm256_mulhi_epi16(ch_mag_des, SQRT_10_OVER_FOUR);
    ch_mag_over_2 = simde_mm256_slli_epi16(ch_mag_over_2, 1);
    ch_mag_9_over_10 = simde_mm256_mulhi_epi16(ch_mag_des, NINE_OVER_TWO_SQRT_10);
    ch_mag_9_over_10 = simde_mm256_slli_epi16(ch_mag_9_over_10, 2);

    /// Compute bit metrics (lambda)

    simde__m256i bit_mets[16];
    for (int j = 0; j < 8; j += 4) {
      bit_mets[j + 0] = simde_mm256_subs_epi16(psi_as[j + 0], a_sqs[j + 0]);
      bit_mets[j + 0] = simde_mm256_adds_epi16(bit_mets[j + 0], y0_s[j + 0]);
      bit_mets[j + 0] = simde_mm256_subs_epi16(bit_mets[j + 0], ch_mag_over_10);

      bit_mets[j + 1] = simde_mm256_subs_epi16(psi_as[j + 1], a_sqs[j + 1]);
      bit_mets[j + 1] = simde_mm256_adds_epi16(bit_mets[j + 1], y0_s[j + 1]);
      bit_mets[j + 1] = simde_mm256_subs_epi16(bit_mets[j + 1], ch_mag_over_2);
      bit_mets[j + 2] = simde_mm256_subs_epi16(psi_as[j + 2], a_sqs[j + 2]);
      bit_mets[j + 2] = simde_mm256_adds_epi16(bit_mets[j + 2], y0_s[j + 2]);
      bit_mets[j + 2] = simde_mm256_subs_epi16(bit_mets[j + 2], ch_mag_over_2);

      bit_mets[j + 3] = simde_mm256_subs_epi16(psi_as[j + 3], a_sqs[j + 3]);
      bit_mets[j + 3] = simde_mm256_adds_epi16(bit_mets[j + 3], y0_s[j + 3]);
      bit_mets[j + 3] = simde_mm256_subs_epi16(bit_mets[j + 3], ch_mag_9_over_10);
    }
    for (int j = 8; j < 16; j += 4) {
      bit_mets[j + 0] = simde_mm256_subs_epi16(psi_as[j + 0], a_sqs[j + 0]);
      bit_mets[j + 0] = simde_mm256_subs_epi16(bit_mets[j + 0], y0_s[(j - 4) & 0x07]);
      bit_mets[j + 0] = simde_mm256_subs_epi16(bit_mets[j + 0], ch_mag_over_10);

      bit_mets[j + 1] = simde_mm256_subs_epi16(psi_as[j + 1], a_sqs[j + 1]);
      bit_mets[j + 1] = simde_mm256_subs_epi16(bit_mets[j + 1], y0_s[(j - 3) & 0x07]);
      bit_mets[j + 1] = simde_mm256_subs_epi16(bit_mets[j + 1], ch_mag_over_2);
      bit_mets[j + 2] = simde_mm256_subs_epi16(psi_as[j + 2], a_sqs[j + 2]);
      bit_mets[j + 2] = simde_mm256_subs_epi16(bit_mets[j + 2], y0_s[(j - 2) & 0x07]);
      bit_mets[j + 2] = simde_mm256_subs_epi16(bit_mets[j + 2], ch_mag_over_2);

      bit_mets[j + 3] = simde_mm256_subs_epi16(psi_as[j + 3], a_sqs[j + 3]);
      bit_mets[j + 3] = simde_mm256_subs_epi16(bit_mets[j + 3], y0_s[(j - 1) & 0x07]);
      bit_mets[j + 3] = simde_mm256_subs_epi16(bit_mets[j + 3], ch_mag_9_over_10);
    }

    /// Compute the LLRs

    // LLR = lambda(c==1) - lambda(c==0)

    // LLR of the first bit: Bit = 1
    simde__m256i logmax_num_re0 =
        max_epi16_256(bit_mets[8], bit_mets[9], bit_mets[10], bit_mets[11], bit_mets[12], bit_mets[13], bit_mets[14], bit_mets[15]);
    // LLR of the first bit: Bit = 0
    simde__m256i logmax_den_re0 =
        max_epi16_256(bit_mets[0], bit_mets[1], bit_mets[2], bit_mets[3], bit_mets[4], bit_mets[5], bit_mets[6], bit_mets[7]);
    // LLR of the second bit: Bit = 1
    simde__m256i logmax_num_re1 =
        max_epi16_256(bit_mets[4], bit_mets[5], bit_mets[6], bit_mets[7], bit_mets[12], bit_mets[13], bit_mets[14], bit_mets[15]);
    // LLR of the second bit: Bit = 0
    simde__m256i logmax_den_re1 =
        max_epi16_256(bit_mets[0], bit_mets[1], bit_mets[3], bit_mets[2], bit_mets[8], bit_mets[9], bit_mets[10], bit_mets[11]);
    // LLR of the third bit: Bit = 1
    simde__m256i logmax_num_im0 =
        max_epi16_256(bit_mets[2], bit_mets[3], bit_mets[6], bit_mets[7], bit_mets[10], bit_mets[11], bit_mets[14], bit_mets[15]);
    // LLR of the third bit: Bit = 0
    simde__m256i logmax_den_im0 =
        max_epi16_256(bit_mets[0], bit_mets[1], bit_mets[4], bit_mets[5], bit_mets[8], bit_mets[9], bit_mets[12], bit_mets[13]);
    // LLR of the fourth bit: Bit = 1
    simde__m256i logmax_num_im1 =
        max_epi16_256(bit_mets[1], bit_mets[3], bit_mets[5], bit_mets[7], bit_mets[9], bit_mets[11], bit_mets[13], bit_mets[15]);
    // LLR of the fourth bit: Bit = 0
    simde__m256i logmax_den_im1 =
        max_epi16_256(bit_mets[0], bit_mets[2], bit_mets[4], bit_mets[6], bit_mets[8], bit_mets[10], bit_mets[12], bit_mets[14]);

    y0r = simde_mm256_subs_epi16(logmax_den_re0,
                                 logmax_num_re0); // LLR of first bit  [L1(1), L1(2), L1(3), L1(4), L1(5), L1(6), L1(7), L1(8)...]
    y1r = simde_mm256_subs_epi16(logmax_den_re1,
                                 logmax_num_re1); // LLR of second bit [L2(1), L2(2), L2(3), L2(4), L2(5), L2(6), L2(7), L2(8)...]
    y0i = simde_mm256_subs_epi16(logmax_den_im0,
                                 logmax_num_im0); // LLR of third bit  [L3(1), L3(2), L3(3), L3(4), L3(5), L3(6), L3(7), L3(8)...]
    y1i = simde_mm256_subs_epi16(logmax_den_im1,
                                 logmax_num_im1); // LLR of fourth bit [L4(1), L4(2), L4(3), L4(4), L4(5), L4(6), L4(7), L4(8)...]

    // Pack LLRs in output
    simde__m128i *y0r_128 = (simde__m128i *)&y0r;
    simde__m128i *y1r_128 = (simde__m128i *)&y1r;
    simde__m128i *y0i_128 = (simde__m128i *)&y0i;
    simde__m128i *y1i_128 = (simde__m128i *)&y1i;
    // Interleave the 4 LLRs/RE for the 16 REs [re_base, re_base+16) into out8 (RE order, 2 REs per
    // __m128i), then store EXACTLY the valid REs. RE-exact: never write past `length` so the tail
    // does not spill into the adjacent layer's LLR buffer (tile-safety).
    simde__m128i out8[8];
    for (int h = 0; h < 2; h++) {
      simde__m128i a = simde_mm_unpacklo_epi16(y0r_128[h], y1r_128[h]);
      simde__m128i b = simde_mm_unpackhi_epi16(y0r_128[h], y1r_128[h]);
      simde__m128i c = simde_mm_unpacklo_epi16(y0i_128[h], y1i_128[h]);
      simde__m128i d = simde_mm_unpackhi_epi16(y0i_128[h], y1i_128[h]);
      out8[h * 4 + 0] = simde_mm_unpacklo_epi32(a, c); // 2 REs
      out8[h * 4 + 1] = simde_mm_unpackhi_epi32(a, c); // 2 REs
      out8[h * 4 + 2] = simde_mm_unpacklo_epi32(b, d); // 2 REs
      out8[h * 4 + 3] = simde_mm_unpackhi_epi32(b, d); // 2 REs
    }
    const uint32_t re_base = (uint32_t)i * 8;
    uint32_t rem = (length > re_base) ? (length - re_base) : 0;
    if (rem > 16)
      rem = 16;
    memcpy(&stream0_out[re_base * 4], out8, (size_t)rem * 4 * sizeof(int16_t));
  }
#endif
}

/*
 * This function computes the LLRs of stream 0 (s_0) in presence of the interfering stream 1 (s_1) assuming that both symbols are
 * 64QAM. It can be used for both MU-MIMO interference-aware receiver or for SU-MIMO receivers.
 *
 * Input:
 *   stream0_in:  MF filter output for 1st stream, i.e., y0' = h0'*y0
 *   stream1_in:  MF filter output for 2nd stream, i.e., y1' = h1'*y0
 *   ch_mag:      4*h0/sqrt(42), [Re0 Im0 Re1 Im1] s.t. Im0=Re0, Im1=Re1, etc
 *   ch_mag_i:    4*h0/sqrt(42), [Re0 Im0 Re1 Im1] s.t. Im0=Re0, Im1=Re1, etc
 *   rho01:       Channel cross correlation, i.e., rho01 = h0'*h1
 *   length:      Number of resource elements
 *
 * Output:
 *   stream0_out: Output LLRs for 1st stream
 */
void nr_qam64_llr_2layer(c16_t *stream0_in,
                         c16_t *stream1_in,
                         c16_t *ch_mag,
                         c16_t *ch_mag_i,
                         int16_t *stream0_out,
                         c16_t *rho01,
                         uint32_t length)
{
#if defined(__riscv) && defined(__riscv_vector)
  /* 2-layer 64QAM LLR. vlseg2 in; 6 LLRs/RE via strided vsse16. 32 rho_rs + 64
   * bit-metrics spill to int16 scratch (sizeless RVV vectors can't be arrayed;
   * 64 metrics far exceed the register file); psi is computed fused (no psi
   * scratch). Interference amplitude = 4-way interval select (rvq_interf4).
   * Constants: {1,3,5,7}/sqrt42, {1,3,5,7}/sqrt(2*42), n/(4 sqrt42), sqrt42/4. */
  const int16_t *p0=(const int16_t*)stream0_in,*p1=(const int16_t*)stream1_in,*prr=(const int16_t*)rho01,*pm=(const int16_t*)ch_mag,*pmi=(const int16_t*)ch_mag_i;
  static const uint8_t rho_idx[32]={7,15,23,31,24,16,8,0, 6,14,22,30,25,17,9,1, 5,13,21,29,26,18,10,2, 4,12,20,28,27,19,11,3};
  static const uint8_t cmtab[32]={8,7,5,6,6,5,7,8, 7,6,4,2,2,4,6,7, 5,4,3,1,1,3,4,5, 6,2,1,0,0,1,2,6};
  enum{VM=64};
  int16_t rrs[32][VM], y0s[32][VM], cm[9][VM], bm[64][VM];
  for(uint32_t nn=0;nn<length;){
    size_t vl=__riscv_vsetvl_e16m1(length-nn); uint32_t o=2*nn;
#define MH(x,c) rvq_mulhi((x),(c),vl)
#define MV(x,y) rvq_mulhiv((x),(y),vl)
#define L1s(x) __riscv_vsll_vx_i16m1((x),1,vl)
#define L2s(x) __riscv_vsll_vx_i16m1((x),2,vl)
#define AD(a,b) __riscv_vsadd_vv_i16m1((a),(b),vl)
#define SU(a,b) __riscv_vssub_vv_i16m1((a),(b),vl)
#define AB(x) __riscv_vmax_vv_i16m1((x),__riscv_vneg_v_i16m1((x),vl),vl)
#define MX(a,b) __riscv_vmax_vv_i16m1((a),(b),vl)
#define ST(b,v) __riscv_vse16_v_i16m1((b),(v),vl)
#define LD(b) __riscv_vle16_v_i16m1((b),vl)
    vint16m1x2_t RH=__riscv_vlseg2e16_v_i16m1x2(prr+o,vl); vint16m1_t xr=__riscv_vget_v_i16m1x2_i16m1(RH,0),xi=__riscv_vget_v_i16m1x2_i16m1(RH,1);
    vint16m1_t rp=AD(xr,xi),rm=SU(xr,xi);
    ST(rrs[27],MH(rp,10112)); ST(rrs[28],MH(rm,10112)); ST(rrs[18],MH(rp,30337)); ST(rrs[21],MH(rm,30337));
    ST(rrs[9],L1s(MH(rp,25281))); ST(rrs[14],L1s(MH(rm,25281))); ST(rrs[0],L2s(MH(rp,17697))); ST(rrs[7],L2s(MH(rm,17697)));
    vint16m1_t q4=MH(xr,10112),q5=MH(xi,10112),q6=MH(xi,30337),q7=L1s(MH(xi,25281)),q8=L2s(MH(xi,17697));
    ST(rrs[26],AD(q4,q6)); ST(rrs[29],SU(q4,q6)); ST(rrs[25],AD(q4,q7)); ST(rrs[30],SU(q4,q7)); ST(rrs[24],AD(q4,q8)); ST(rrs[31],SU(q4,q8));
    q4=MH(xr,30337); ST(rrs[19],AD(q4,q5)); ST(rrs[20],SU(q4,q5)); ST(rrs[17],AD(q4,q7)); ST(rrs[22],SU(q4,q7)); ST(rrs[16],AD(q4,q8)); ST(rrs[23],SU(q4,q8));
    q4=L1s(MH(xr,25281)); ST(rrs[11],AD(q4,q5)); ST(rrs[12],SU(q4,q5)); ST(rrs[10],AD(q4,q6)); ST(rrs[13],SU(q4,q6)); ST(rrs[8],AD(q4,q8)); ST(rrs[15],SU(q4,q8));
    q4=L2s(MH(xr,17697)); ST(rrs[3],AD(q4,q5)); ST(rrs[4],SU(q4,q5)); ST(rrs[2],AD(q4,q6)); ST(rrs[5],SU(q4,q6)); ST(rrs[1],AD(q4,q7)); ST(rrs[6],SU(q4,q7));
    vint16m1x2_t Sy1=__riscv_vlseg2e16_v_i16m1x2(p1+o,vl); vint16m1_t y1r=__riscv_vget_v_i16m1x2_i16m1(Sy1,0),y1i=__riscv_vget_v_i16m1x2_i16m1(Sy1,1);
    vint16m1x2_t Sy0=__riscv_vlseg2e16_v_i16m1x2(p0+o,vl); vint16m1_t y0r=__riscv_vget_v_i16m1x2_i16m1(Sy0,0),y0i=__riscv_vget_v_i16m1x2_i16m1(Sy0,1);
    vint16m1_t chd=__riscv_vget_v_i16m1x2_i16m1(__riscv_vlseg2e16_v_i16m1x2(pm+o,vl),0);
    vint16m1_t chi=__riscv_vget_v_i16m1x2_i16m1(__riscv_vlseg2e16_v_i16m1x2(pmi+o,vl),0);
    vint16m1_t y0r1=MH(y0r,10112),y0r3=MH(y0r,30337),y0r5=L1s(MH(y0r,25281)),y0r7=L2s(MH(y0r,17697));
    vint16m1_t y0i1=MH(y0i,10112),y0i3=MH(y0i,30337),y0i5=L1s(MH(y0i,25281)),y0i7=L2s(MH(y0i,17697));
    for(int j=0;j<32;j+=8){ vint16m1_t v=(j==0)?y0r7:(j==8)?y0r5:(j==16)?y0r3:y0r1;
      ST(y0s[j+0],AD(v,y0i7)); ST(y0s[j+1],AD(v,y0i5)); ST(y0s[j+2],AD(v,y0i3)); ST(y0s[j+3],AD(v,y0i1));
      ST(y0s[j+4],SU(v,y0i1)); ST(y0s[j+5],SU(v,y0i3)); ST(y0s[j+6],SU(v,y0i5)); ST(y0s[j+7],SU(v,y0i7)); }
    vint16m1_t m1=__riscv_vsra_vx_i16m1(chi,1,vl),m2=chi,m3=AD(m1,m2);
    ST(cm[0],L1s(MH(chd,1264))); ST(cm[1],L1s(MH(chd,6320))); ST(cm[2],L1s(MH(chd,16433))); ST(cm[6],L1s(MH(chd,31601)));
    ST(cm[3],L1s(MH(chd,11376))); ST(cm[4],L1s(MH(chd,21489))); ST(cm[5],L2s(MH(chd,18329))); ST(cm[7],L2s(MH(chd,23385))); ST(cm[8],L2s(MH(chd,30969)));
    for(int j=0;j<64;j++){
      int rb=(j<32)?j:63-j;
      vint16m1_t pr=AB((j<32)?SU(LD(rrs[rb]),y1r):AD(LD(rrs[rb]),y1r));
      int ii=rho_idx[rb];
      vint16m1_t pi=AB(((j&7)<4)?SU(LD(rrs[ii]),y1i):AD(LD(rrs[ii]),y1i));
      vint16m1_t ar=rvq_interf4(pr,m1,m2,m3,3575,10726,17876,25027,vl), ai=rvq_interf4(pi,m1,m2,m3,3575,10726,17876,25027,vl);
      vint16m1_t pa=L2s(MH(rvq_prodsum(pr,ar,pi,ai,vl),23170));
      vint16m1_t asq=rvq_square64(ar,ai,chi,13272,vl);
      int t=(j<32)?j:63-j; vint16m1_t y=LD(y0s[t]), c=LD(cm[cmtab[t]]);
      ST(bm[j], (j<32)? SU(AD(SU(pa,asq),y),c) : SU(SU(SU(pa,asq),y),c));
    }
#define B8(a,b,c,d,e,f,g,h) MX(MX(MX(LD(bm[a]),LD(bm[b])),MX(LD(bm[c]),LD(bm[d]))),MX(MX(LD(bm[e]),LD(bm[f])),MX(LD(bm[g]),LD(bm[h]))))
#define B4(w,x,y,z) MX(MX((w),(x)),MX((y),(z)))
    vint16m1_t L0=SU(B4(B8(0,1,2,3,4,5,6,7),B8(8,9,10,11,12,13,14,15),B8(16,17,18,19,20,21,22,23),B8(24,25,26,27,28,29,30,31)),
                     B4(B8(56,57,58,59,60,61,62,63),B8(48,49,50,51,52,53,54,55),B8(40,41,42,43,44,45,46,47),B8(32,33,34,35,36,37,38,39)));
    vint16m1_t L1=SU(B4(B8(3,11,19,27,35,43,51,59),B8(2,10,18,26,34,42,50,58),B8(1,9,17,25,33,41,49,57),B8(0,8,16,24,32,40,48,56)),
                     B4(B8(4,12,20,28,36,44,52,60),B8(5,13,21,29,37,45,53,61),B8(6,14,22,30,38,46,54,62),B8(7,15,23,31,39,47,55,63)));
    vint16m1_t L2=SU(B4(B8(47,46,45,44,43,42,41,40),B8(39,38,37,36,35,34,33,32),B8(31,30,29,28,27,26,25,24),B8(23,22,21,20,19,18,17,16)),
                     B4(B8(63,62,61,60,59,58,57,56),B8(55,54,53,52,51,50,49,48),B8(15,14,13,12,11,10,9,8),B8(7,6,5,4,3,2,1,0)));
    vint16m1_t L3=SU(B4(B8(4,12,20,28,36,44,52,60),B8(5,13,21,29,37,45,53,61),B8(3,11,19,27,35,43,51,59),B8(2,10,18,26,34,42,50,58)),
                     B4(B8(0,8,16,24,32,40,48,56),B8(1,9,17,25,33,41,49,57),B8(6,14,22,30,38,46,54,62),B8(7,15,23,31,39,47,55,63)));
    vint16m1_t L4=SU(B4(B8(55,54,53,52,51,50,49,48),B8(47,46,45,44,43,42,41,40),B8(23,22,21,20,19,18,17,16),B8(15,14,13,12,11,10,9,8)),
                     B4(B8(63,62,61,60,59,58,57,56),B8(39,38,37,36,35,34,33,32),B8(31,30,29,28,27,26,25,24),B8(7,6,5,4,3,2,1,0)));
    vint16m1_t L5=SU(B4(B8(6,14,22,30,38,46,54,62),B8(5,13,21,29,37,45,53,61),B8(2,10,18,26,34,42,50,58),B8(1,9,17,25,33,41,49,57)),
                     B4(B8(0,8,16,24,32,40,48,56),B8(3,11,19,27,35,43,51,59),B8(4,12,20,28,36,44,52,60),B8(7,15,23,31,39,47,55,63)));
#undef B8
#undef B4
    int16_t *ob=stream0_out+6*nn;
    __riscv_vsse16_v_i16m1(ob+0,6*sizeof(int16_t),L0,vl); __riscv_vsse16_v_i16m1(ob+1,6*sizeof(int16_t),L1,vl);
    __riscv_vsse16_v_i16m1(ob+2,6*sizeof(int16_t),L2,vl); __riscv_vsse16_v_i16m1(ob+3,6*sizeof(int16_t),L3,vl);
    __riscv_vsse16_v_i16m1(ob+4,6*sizeof(int16_t),L4,vl); __riscv_vsse16_v_i16m1(ob+5,6*sizeof(int16_t),L5,vl);
#undef MH
#undef MV
#undef L1s
#undef L2s
#undef AD
#undef SU
#undef AB
#undef MX
#undef ST
#undef LD
    nn+=(uint32_t)vl;
  }
#elif defined(USE_128BIT)
  simde__m128i *rho01_128i = (simde__m128i *)rho01;
  simde__m128i *stream0_128i_in = (simde__m128i *)stream0_in;
  simde__m128i *stream1_128i_in = (simde__m128i *)stream1_in;
  simde__m128i *ch_mag_128i = (simde__m128i *)ch_mag;
  simde__m128i *ch_mag_128i_i = (simde__m128i *)ch_mag_i;

  simde__m128i ONE_OVER_SQRT_42 = simde_mm_set1_epi16(10112); // round(1/sqrt(42)*2^16)
  simde__m128i THREE_OVER_SQRT_42 = simde_mm_set1_epi16(30337); // round(3/sqrt(42)*2^16)
  simde__m128i FIVE_OVER_SQRT_42 = simde_mm_set1_epi16(25281); // round(5/sqrt(42)*2^15)
  simde__m128i SEVEN_OVER_SQRT_42 = simde_mm_set1_epi16(17697); // round(7/sqrt(42)*2^14) Q2.14
  simde__m128i ONE_OVER_SQRT_2 = simde_mm_set1_epi16(23170); // round(1/sqrt(2)*2^15)
  simde__m128i ONE_OVER_SQRT_2_42 = simde_mm_set1_epi16(3575); // round(1/sqrt(2*42)*2^15)
  simde__m128i THREE_OVER_SQRT_2_42 = simde_mm_set1_epi16(10726); // round(3/sqrt(2*42)*2^15)
  simde__m128i FIVE_OVER_SQRT_2_42 = simde_mm_set1_epi16(17876); // round(5/sqrt(2*42)*2^15)
  simde__m128i SEVEN_OVER_SQRT_2_42 = simde_mm_set1_epi16(25027); // round(7/sqrt(2*42)*2^15)
  simde__m128i FORTYNINE_OVER_FOUR_SQRT_42 = simde_mm_set1_epi16(30969); // round(49/(4*sqrt(42))*2^14), Q2.14
  simde__m128i THIRTYSEVEN_OVER_FOUR_SQRT_42 = simde_mm_set1_epi16(23385); // round(37/(4*sqrt(42))*2^14), Q2.14
  simde__m128i TWENTYFIVE_OVER_FOUR_SQRT_42 = simde_mm_set1_epi16(31601); // round(25/(4*sqrt(42))*2^15)
  simde__m128i TWENTYNINE_OVER_FOUR_SQRT_42 = simde_mm_set1_epi16(18329); // round(29/(4*sqrt(42))*2^15), Q2.14
  simde__m128i SEVENTEEN_OVER_FOUR_SQRT_42 = simde_mm_set1_epi16(21489); // round(17/(4*sqrt(42))*2^15)
  simde__m128i NINE_OVER_FOUR_SQRT_42 = simde_mm_set1_epi16(11376); // round(9/(4*sqrt(42))*2^15)
  simde__m128i THIRTEEN_OVER_FOUR_SQRT_42 = simde_mm_set1_epi16(16433); // round(13/(4*sqrt(42))*2^15)
  simde__m128i FIVE_OVER_FOUR_SQRT_42 = simde_mm_set1_epi16(6320); // round(5/(4*sqrt(42))*2^15)
  simde__m128i ONE_OVER_FOUR_SQRT_42 = simde_mm_set1_epi16(1264); // round(1/(4*sqrt(42))*2^15)
  simde__m128i SQRT_42_OVER_FOUR = simde_mm_set1_epi16(13272); // round(sqrt(42)/4*2^13), Q3.12

  simde__m128i ch_mag_des;
  simde__m128i ch_mag_int;
  simde__m128i y0r_one_over_sqrt_21;
  simde__m128i y0r_three_over_sqrt_21;
  simde__m128i y0r_five_over_sqrt_21;
  simde__m128i y0r_seven_over_sqrt_21;
  simde__m128i y0i_one_over_sqrt_21;
  simde__m128i y0i_three_over_sqrt_21;
  simde__m128i y0i_five_over_sqrt_21;
  simde__m128i y0i_seven_over_sqrt_21;
  simde__m128i ch_mag_int_with_sigma2;
  simde__m128i two_ch_mag_int_with_sigma2;
  simde__m128i three_ch_mag_int_with_sigma2;

  for (int i = 0; i < (length + 3) >> 2; i += 2) {
    // Get rho
    simde__m128i xmm0, xmm1, xmm2, xmm3, xmm4, xmm5, xmm6, xmm7, xmm8;
    oai_mm_separate_real_imag_parts(&xmm2, &xmm3, rho01_128i[i], rho01_128i[i + 1]);

    simde__m128i rho_rpi = simde_mm_adds_epi16(xmm2, xmm3); // rho = Re(rho) + Im(rho)
    simde__m128i rho_rmi = simde_mm_subs_epi16(xmm2, xmm3); // rho* = Re(rho) - Im(rho)

    // Compute the different rhos
    simde__m128i rho_rs[32];
    rho_rs[27] = simde_mm_mulhi_epi16(rho_rpi, ONE_OVER_SQRT_42);
    rho_rs[28] = simde_mm_mulhi_epi16(rho_rmi, ONE_OVER_SQRT_42);
    rho_rs[18] = simde_mm_mulhi_epi16(rho_rpi, THREE_OVER_SQRT_42);
    rho_rs[21] = simde_mm_mulhi_epi16(rho_rmi, THREE_OVER_SQRT_42);
    rho_rs[9] = simde_mm_mulhi_epi16(rho_rpi, FIVE_OVER_SQRT_42);
    rho_rs[14] = simde_mm_mulhi_epi16(rho_rmi, FIVE_OVER_SQRT_42);
    rho_rs[0] = simde_mm_mulhi_epi16(rho_rpi, SEVEN_OVER_SQRT_42);
    rho_rs[7] = simde_mm_mulhi_epi16(rho_rmi, SEVEN_OVER_SQRT_42);

    rho_rs[9] = simde_mm_slli_epi16(rho_rs[9], 1);
    rho_rs[14] = simde_mm_slli_epi16(rho_rs[14], 1);
    rho_rs[0] = simde_mm_slli_epi16(rho_rs[0], 2);
    rho_rs[7] = simde_mm_slli_epi16(rho_rs[7], 2);

    xmm4 = simde_mm_mulhi_epi16(xmm2, ONE_OVER_SQRT_42);
    xmm5 = simde_mm_mulhi_epi16(xmm3, ONE_OVER_SQRT_42);
    xmm6 = simde_mm_mulhi_epi16(xmm3, THREE_OVER_SQRT_42);
    xmm7 = simde_mm_mulhi_epi16(xmm3, FIVE_OVER_SQRT_42);
    xmm8 = simde_mm_mulhi_epi16(xmm3, SEVEN_OVER_SQRT_42);
    xmm7 = simde_mm_slli_epi16(xmm7, 1);
    xmm8 = simde_mm_slli_epi16(xmm8, 2);

    rho_rs[26] = simde_mm_adds_epi16(xmm4, xmm6);
    rho_rs[29] = simde_mm_subs_epi16(xmm4, xmm6);
    rho_rs[25] = simde_mm_adds_epi16(xmm4, xmm7);
    rho_rs[30] = simde_mm_subs_epi16(xmm4, xmm7);
    rho_rs[24] = simde_mm_adds_epi16(xmm4, xmm8);
    rho_rs[31] = simde_mm_subs_epi16(xmm4, xmm8);

    xmm4 = simde_mm_mulhi_epi16(xmm2, THREE_OVER_SQRT_42);
    rho_rs[19] = simde_mm_adds_epi16(xmm4, xmm5);
    rho_rs[20] = simde_mm_subs_epi16(xmm4, xmm5);
    rho_rs[17] = simde_mm_adds_epi16(xmm4, xmm7);
    rho_rs[22] = simde_mm_subs_epi16(xmm4, xmm7);
    rho_rs[16] = simde_mm_adds_epi16(xmm4, xmm8);
    rho_rs[23] = simde_mm_subs_epi16(xmm4, xmm8);

    xmm4 = simde_mm_mulhi_epi16(xmm2, FIVE_OVER_SQRT_42);
    xmm4 = simde_mm_slli_epi16(xmm4, 1);
    rho_rs[11] = simde_mm_adds_epi16(xmm4, xmm5);
    rho_rs[12] = simde_mm_subs_epi16(xmm4, xmm5);
    rho_rs[10] = simde_mm_adds_epi16(xmm4, xmm6);
    rho_rs[13] = simde_mm_subs_epi16(xmm4, xmm6);
    rho_rs[8] = simde_mm_adds_epi16(xmm4, xmm8);
    rho_rs[15] = simde_mm_subs_epi16(xmm4, xmm8);

    xmm4 = simde_mm_mulhi_epi16(xmm2, SEVEN_OVER_SQRT_42);
    xmm4 = simde_mm_slli_epi16(xmm4, 2);
    rho_rs[3] = simde_mm_adds_epi16(xmm4, xmm5);
    rho_rs[4] = simde_mm_subs_epi16(xmm4, xmm5);
    rho_rs[2] = simde_mm_adds_epi16(xmm4, xmm6);
    rho_rs[5] = simde_mm_subs_epi16(xmm4, xmm6);
    rho_rs[1] = simde_mm_adds_epi16(xmm4, xmm7);
    rho_rs[6] = simde_mm_subs_epi16(xmm4, xmm7);

    // Rearrange interfering MF output
    simde__m128i y1r, y1i;
    oai_mm_separate_real_imag_parts(&y1r, &y1i, stream1_128i_in[i], stream1_128i_in[i + 1]);

    // Psi_r calculation from rho_rpi or rho_rmi
    xmm0 = simde_mm_set1_epi16(0); // ZERO for abs_pi16
    xmm2 = simde_mm_subs_epi16(rho_rs[0], y1r);

    simde__m128i psi_r_s[64];
    for (int j = 0; j < 32; j++) // psi_r_s[0~31], rho_rs[0~31]
      psi_r_s[j] = simde_mm_abs_epi16(simde_mm_subs_epi16(rho_rs[j], y1r));
    for (int j = 32; j < 64; j++) // psi_r_s[32~64], rho_rs[31~0]
      psi_r_s[j] = simde_mm_abs_epi16(simde_mm_adds_epi16(rho_rs[63 - j], y1r));

    // simde__m128i psi_i calculation from rho_rpi or rho_rmi
    simde__m128i psi_i_s[64];
    const uint8_t rho_rs_index[32] = {7, 15, 23, 31, 24, 16, 8,  0, 6, 14, 22, 30, 25, 17, 9,  1,
                                      5, 13, 21, 29, 26, 18, 10, 2, 4, 12, 20, 28, 27, 19, 11, 3};
    for (int k = 0; k < 32; k += 8) { // psi_i_s[0~31]
      for (int j = k; j < k + 4; j++)
        psi_i_s[j] = simde_mm_abs_epi16(simde_mm_subs_epi16(rho_rs[rho_rs_index[j]], y1i));
      for (int j = k + 4; j < k + 8; j++)
        psi_i_s[j] = simde_mm_abs_epi16(simde_mm_adds_epi16(rho_rs[rho_rs_index[j]], y1i));
    }
    for (int k = 32; k < 64; k += 8) { // psi_i_s[32~64]
      for (int j = k; j < k + 4; j++)
        psi_i_s[j] = simde_mm_abs_epi16(simde_mm_subs_epi16(rho_rs[rho_rs_index[63 - j]], y1i));
      for (int j = k + 4; j < k + 8; j++)
        psi_i_s[j] = simde_mm_abs_epi16(simde_mm_adds_epi16(rho_rs[rho_rs_index[63 - j]], y1i));
    }

    // Rearrange desired MF output
    simde__m128i y0r, y0i;
    oai_mm_separate_real_imag_parts(&y0r, &y0i, stream0_128i_in[i], stream0_128i_in[i + 1]);

    // Rearrange desired channel magnitudes
    // [|h|^2(1),|h|^2(1),|h|^2(2),|h|^2(2),...,,|h|^2(7),|h|^2(7)]*(2/sqrt(10))
    // xmm2 is dummy variable that contains the same values as ch_mag_des
    oai_mm_separate_real_imag_parts(&ch_mag_des, &xmm2, ch_mag_128i[i], ch_mag_128i[i + 1]);

    // Rearrange interfering channel magnitudes
    oai_mm_separate_real_imag_parts(&ch_mag_int, &xmm2, ch_mag_128i_i[i], ch_mag_128i_i[i + 1]);

    y0r_one_over_sqrt_21 = simde_mm_mulhi_epi16(y0r, ONE_OVER_SQRT_42);
    y0r_three_over_sqrt_21 = simde_mm_mulhi_epi16(y0r, THREE_OVER_SQRT_42);
    y0r_five_over_sqrt_21 = simde_mm_mulhi_epi16(y0r, FIVE_OVER_SQRT_42);
    y0r_five_over_sqrt_21 = simde_mm_slli_epi16(y0r_five_over_sqrt_21, 1);
    y0r_seven_over_sqrt_21 = simde_mm_mulhi_epi16(y0r, SEVEN_OVER_SQRT_42);
    y0r_seven_over_sqrt_21 = simde_mm_slli_epi16(y0r_seven_over_sqrt_21, 2); // Q2.14

    y0i_one_over_sqrt_21 = simde_mm_mulhi_epi16(y0i, ONE_OVER_SQRT_42);
    y0i_three_over_sqrt_21 = simde_mm_mulhi_epi16(y0i, THREE_OVER_SQRT_42);
    y0i_five_over_sqrt_21 = simde_mm_mulhi_epi16(y0i, FIVE_OVER_SQRT_42);
    y0i_five_over_sqrt_21 = simde_mm_slli_epi16(y0i_five_over_sqrt_21, 1);
    y0i_seven_over_sqrt_21 = simde_mm_mulhi_epi16(y0i, SEVEN_OVER_SQRT_42);
    y0i_seven_over_sqrt_21 = simde_mm_slli_epi16(y0i_seven_over_sqrt_21, 2); // Q2.14

    simde__m128i y0_s[64];
    const simde__m128i y0r_over_s[8] = {y0r_seven_over_sqrt_21,
                                        y0r_five_over_sqrt_21,
                                        y0r_three_over_sqrt_21,
                                        y0r_one_over_sqrt_21};
    for (int j = 0; j < 32; j += 8) {
      y0_s[j + 0] = simde_mm_adds_epi16(y0r_over_s[j >> 3], y0i_seven_over_sqrt_21);
      y0_s[j + 1] = simde_mm_adds_epi16(y0r_over_s[j >> 3], y0i_five_over_sqrt_21);
      y0_s[j + 2] = simde_mm_adds_epi16(y0r_over_s[j >> 3], y0i_three_over_sqrt_21);
      y0_s[j + 3] = simde_mm_adds_epi16(y0r_over_s[j >> 3], y0i_one_over_sqrt_21);
      y0_s[j + 4] = simde_mm_subs_epi16(y0r_over_s[j >> 3], y0i_one_over_sqrt_21);
      y0_s[j + 5] = simde_mm_subs_epi16(y0r_over_s[j >> 3], y0i_three_over_sqrt_21);
      y0_s[j + 6] = simde_mm_subs_epi16(y0r_over_s[j >> 3], y0i_five_over_sqrt_21);
      y0_s[j + 7] = simde_mm_subs_epi16(y0r_over_s[j >> 3], y0i_seven_over_sqrt_21);
    }

    ch_mag_int_with_sigma2 = simde_mm_srai_epi16(ch_mag_int, 1); // *2
    two_ch_mag_int_with_sigma2 = ch_mag_int; // *4
    three_ch_mag_int_with_sigma2 = simde_mm_adds_epi16(ch_mag_int_with_sigma2, two_ch_mag_int_with_sigma2); // *6
    simde__m128i a_r_s[64];
    simde__m128i a_i_s[64];
    simde__m128i psi_a_s[64];
    simde__m128i a_sq_s[64];
    for (int j = 0; j < 64; j++) {
      // Detection of interference term
      a_r_s[j] = interference_abs_64qam_epi16(psi_r_s[j],
                                              ch_mag_int_with_sigma2,
                                              two_ch_mag_int_with_sigma2,
                                              three_ch_mag_int_with_sigma2,
                                              ONE_OVER_SQRT_2_42,
                                              THREE_OVER_SQRT_2_42,
                                              FIVE_OVER_SQRT_2_42,
                                              SEVEN_OVER_SQRT_2_42);
      a_i_s[j] = interference_abs_64qam_epi16(psi_i_s[j],
                                              ch_mag_int_with_sigma2,
                                              two_ch_mag_int_with_sigma2,
                                              three_ch_mag_int_with_sigma2,
                                              ONE_OVER_SQRT_2_42,
                                              THREE_OVER_SQRT_2_42,
                                              FIVE_OVER_SQRT_2_42,
                                              SEVEN_OVER_SQRT_2_42);

      // Calculation of a group of two terms in the bit metric involving product of psi and interference
      psi_a_s[j] = prodsum_psi_a_epi16(psi_r_s[j], a_r_s[j], psi_i_s[j], a_i_s[j]);

      // Multiply by sqrt(2)
      psi_a_s[j] = simde_mm_slli_epi16(simde_mm_mulhi_epi16(psi_a_s[j], ONE_OVER_SQRT_2), 2);

      // Calculation of a group of two terms in the bit metric involving squares of interference
      a_sq_s[j] = square_a_64qam_epi16(a_r_s[j], a_i_s[j], ch_mag_int, SQRT_42_OVER_FOUR);
    }

    // Computing different multiples of ||h0||^2
    simde__m128i ch_mag_with_sigma2[10];
    enum ch_mag_over_42with_sigma2_vals { mag2 = 0, mag10, mag26, mag18, mag34, mag58, mag50, mag74, mag98 };
    // x=1, y=1
    ch_mag_with_sigma2[mag2] = simde_mm_slli_epi16(simde_mm_mulhi_epi16(ch_mag_des, ONE_OVER_FOUR_SQRT_42), 1);
    // x=1, y=3
    ch_mag_with_sigma2[mag10] = simde_mm_slli_epi16(simde_mm_mulhi_epi16(ch_mag_des, FIVE_OVER_FOUR_SQRT_42), 1);
    // x=1, x=5
    ch_mag_with_sigma2[mag26] = simde_mm_slli_epi16(simde_mm_mulhi_epi16(ch_mag_des, THIRTEEN_OVER_FOUR_SQRT_42), 1);
    // x=1, y=7
    ch_mag_with_sigma2[mag50] = simde_mm_slli_epi16(simde_mm_mulhi_epi16(ch_mag_des, TWENTYFIVE_OVER_FOUR_SQRT_42), 1);
    // x=3, y=3
    ch_mag_with_sigma2[mag18] = simde_mm_slli_epi16(simde_mm_mulhi_epi16(ch_mag_des, NINE_OVER_FOUR_SQRT_42), 1);
    // x=3, y=5
    ch_mag_with_sigma2[mag34] = simde_mm_slli_epi16(simde_mm_mulhi_epi16(ch_mag_des, SEVENTEEN_OVER_FOUR_SQRT_42), 1);
    // x=3, y=7
    ch_mag_with_sigma2[mag58] = simde_mm_slli_epi16(simde_mm_mulhi_epi16(ch_mag_des, TWENTYNINE_OVER_FOUR_SQRT_42), 2);
    // x=5, y=5
    ch_mag_with_sigma2[mag50] = simde_mm_slli_epi16(simde_mm_mulhi_epi16(ch_mag_des, TWENTYFIVE_OVER_FOUR_SQRT_42), 1);
    // x=5, y=7
    ch_mag_with_sigma2[mag74] = simde_mm_slli_epi16(simde_mm_mulhi_epi16(ch_mag_des, THIRTYSEVEN_OVER_FOUR_SQRT_42), 2);
    // x=7, y=7
    ch_mag_with_sigma2[mag98] = simde_mm_slli_epi16(simde_mm_mulhi_epi16(ch_mag_des, FORTYNINE_OVER_FOUR_SQRT_42), 2);

    // Computing Metrics
    simde__m128i bit_met_s[64];
    const enum ch_mag_over_42with_sigma2_vals table[] = {
        mag98, mag74, mag58, mag50, mag50, mag58, mag74, mag98, mag74, mag50, mag34, mag26, mag26, mag34, mag50, mag74,
        mag58, mag34, mag18, mag10, mag10, mag18, mag34, mag58, mag50, mag26, mag10, mag2,  mag2,  mag10, mag26, mag50};

    for (int i = 0; i < 32; i++) {
      const simde__m128i x = simde_mm_adds_epi16(simde_mm_subs_epi16(psi_a_s[i], a_sq_s[i]), y0_s[i]);
      bit_met_s[i] = simde_mm_subs_epi16(x, ch_mag_with_sigma2[table[i]]);
    }
    for (int i = 0; i < 32; i++) {
      const simde__m128i x = simde_mm_subs_epi16(simde_mm_subs_epi16(psi_a_s[32 + i], a_sq_s[32 + i]), y0_s[31 - i]);
      bit_met_s[32 + i] = simde_mm_subs_epi16(x, ch_mag_with_sigma2[table[31 - i]]);
    }

    // Detection for bits
    simde__m128i logmax_den_re0;
    simde__m128i logmax_num_re0;
    // Detection for 1st bit
    // bit = 1
    xmm0 = max_epi16(bit_met_s[56],
                     bit_met_s[57],
                     bit_met_s[58],
                     bit_met_s[59],
                     bit_met_s[60],
                     bit_met_s[61],
                     bit_met_s[62],
                     bit_met_s[63]);
    xmm1 = max_epi16(bit_met_s[48],
                     bit_met_s[49],
                     bit_met_s[50],
                     bit_met_s[51],
                     bit_met_s[52],
                     bit_met_s[53],
                     bit_met_s[54],
                     bit_met_s[55]);
    xmm2 = max_epi16(bit_met_s[40],
                     bit_met_s[41],
                     bit_met_s[42],
                     bit_met_s[43],
                     bit_met_s[44],
                     bit_met_s[45],
                     bit_met_s[46],
                     bit_met_s[47]);
    xmm3 = max_epi16(bit_met_s[32],
                     bit_met_s[33],
                     bit_met_s[34],
                     bit_met_s[35],
                     bit_met_s[36],
                     bit_met_s[37],
                     bit_met_s[38],
                     bit_met_s[39]);
    logmax_den_re0 = simde_mm_max_epi16(simde_mm_max_epi16(xmm0, xmm1), simde_mm_max_epi16(xmm2, xmm3));

    // bit = 0
    xmm0 =
        max_epi16(bit_met_s[0], bit_met_s[1], bit_met_s[2], bit_met_s[3], bit_met_s[4], bit_met_s[5], bit_met_s[6], bit_met_s[7]);
    xmm1 = max_epi16(bit_met_s[8],
                     bit_met_s[9],
                     bit_met_s[10],
                     bit_met_s[11],
                     bit_met_s[12],
                     bit_met_s[13],
                     bit_met_s[14],
                     bit_met_s[15]);
    xmm2 = max_epi16(bit_met_s[16],
                     bit_met_s[17],
                     bit_met_s[18],
                     bit_met_s[19],
                     bit_met_s[20],
                     bit_met_s[21],
                     bit_met_s[22],
                     bit_met_s[23]);
    xmm3 = max_epi16(bit_met_s[24],
                     bit_met_s[25],
                     bit_met_s[26],
                     bit_met_s[27],
                     bit_met_s[28],
                     bit_met_s[29],
                     bit_met_s[30],
                     bit_met_s[31]);
    logmax_num_re0 = simde_mm_max_epi16(simde_mm_max_epi16(xmm0, xmm1), simde_mm_max_epi16(xmm2, xmm3));

    y0r = simde_mm_subs_epi16(logmax_num_re0, logmax_den_re0);

    // Detection for 2nd bit
    // bit = 1
    xmm0 = max_epi16(bit_met_s[4],
                     bit_met_s[12],
                     bit_met_s[20],
                     bit_met_s[28],
                     bit_met_s[36],
                     bit_met_s[44],
                     bit_met_s[52],
                     bit_met_s[60]);
    xmm1 = max_epi16(bit_met_s[5],
                     bit_met_s[13],
                     bit_met_s[21],
                     bit_met_s[29],
                     bit_met_s[37],
                     bit_met_s[45],
                     bit_met_s[53],
                     bit_met_s[61]);
    xmm2 = max_epi16(bit_met_s[6],
                     bit_met_s[14],
                     bit_met_s[22],
                     bit_met_s[30],
                     bit_met_s[38],
                     bit_met_s[46],
                     bit_met_s[54],
                     bit_met_s[62]);
    xmm3 = max_epi16(bit_met_s[7],
                     bit_met_s[15],
                     bit_met_s[23],
                     bit_met_s[31],
                     bit_met_s[39],
                     bit_met_s[47],
                     bit_met_s[55],
                     bit_met_s[63]);
    logmax_den_re0 = simde_mm_max_epi16(simde_mm_max_epi16(xmm0, xmm1), simde_mm_max_epi16(xmm2, xmm3));

    // bit = 0
    xmm0 = max_epi16(bit_met_s[3],
                     bit_met_s[11],
                     bit_met_s[19],
                     bit_met_s[27],
                     bit_met_s[35],
                     bit_met_s[43],
                     bit_met_s[51],
                     bit_met_s[59]);
    xmm1 = max_epi16(bit_met_s[2],
                     bit_met_s[10],
                     bit_met_s[18],
                     bit_met_s[26],
                     bit_met_s[34],
                     bit_met_s[42],
                     bit_met_s[50],
                     bit_met_s[58]);
    xmm2 = max_epi16(bit_met_s[1],
                     bit_met_s[9],
                     bit_met_s[17],
                     bit_met_s[25],
                     bit_met_s[33],
                     bit_met_s[41],
                     bit_met_s[49],
                     bit_met_s[57]);
    xmm3 = max_epi16(bit_met_s[0],
                     bit_met_s[8],
                     bit_met_s[16],
                     bit_met_s[24],
                     bit_met_s[32],
                     bit_met_s[40],
                     bit_met_s[48],
                     bit_met_s[56]);
    logmax_num_re0 = simde_mm_max_epi16(simde_mm_max_epi16(xmm0, xmm1), simde_mm_max_epi16(xmm2, xmm3));

    y1r = simde_mm_subs_epi16(logmax_num_re0, logmax_den_re0);

    // Detection for 3rd bit
    xmm0 = max_epi16(bit_met_s[63],
                     bit_met_s[62],
                     bit_met_s[61],
                     bit_met_s[60],
                     bit_met_s[59],
                     bit_met_s[58],
                     bit_met_s[57],
                     bit_met_s[56]);
    xmm1 = max_epi16(bit_met_s[55],
                     bit_met_s[54],
                     bit_met_s[53],
                     bit_met_s[52],
                     bit_met_s[51],
                     bit_met_s[50],
                     bit_met_s[49],
                     bit_met_s[48]);
    xmm2 = max_epi16(bit_met_s[15],
                     bit_met_s[14],
                     bit_met_s[13],
                     bit_met_s[12],
                     bit_met_s[11],
                     bit_met_s[10],
                     bit_met_s[9],
                     bit_met_s[8]);
    xmm3 =
        max_epi16(bit_met_s[7], bit_met_s[6], bit_met_s[5], bit_met_s[4], bit_met_s[3], bit_met_s[2], bit_met_s[1], bit_met_s[0]);
    logmax_den_re0 = simde_mm_max_epi16(simde_mm_max_epi16(xmm0, xmm1), simde_mm_max_epi16(xmm2, xmm3));

    xmm0 = max_epi16(bit_met_s[47],
                     bit_met_s[46],
                     bit_met_s[45],
                     bit_met_s[44],
                     bit_met_s[43],
                     bit_met_s[42],
                     bit_met_s[41],
                     bit_met_s[40]);
    xmm1 = max_epi16(bit_met_s[39],
                     bit_met_s[38],
                     bit_met_s[37],
                     bit_met_s[36],
                     bit_met_s[35],
                     bit_met_s[34],
                     bit_met_s[33],
                     bit_met_s[32]);
    xmm2 = max_epi16(bit_met_s[31],
                     bit_met_s[30],
                     bit_met_s[29],
                     bit_met_s[28],
                     bit_met_s[27],
                     bit_met_s[26],
                     bit_met_s[25],
                     bit_met_s[24]);
    xmm3 = max_epi16(bit_met_s[23],
                     bit_met_s[22],
                     bit_met_s[21],
                     bit_met_s[20],
                     bit_met_s[19],
                     bit_met_s[18],
                     bit_met_s[17],
                     bit_met_s[16]);
    logmax_num_re0 = simde_mm_max_epi16(simde_mm_max_epi16(xmm0, xmm1), simde_mm_max_epi16(xmm2, xmm3));

    simde__m128i y2r = simde_mm_subs_epi16(logmax_num_re0, logmax_den_re0);

    // Detection for 4th bit
    xmm0 = max_epi16(bit_met_s[0],
                     bit_met_s[8],
                     bit_met_s[16],
                     bit_met_s[24],
                     bit_met_s[32],
                     bit_met_s[40],
                     bit_met_s[48],
                     bit_met_s[56]);
    xmm1 = max_epi16(bit_met_s[1],
                     bit_met_s[9],
                     bit_met_s[17],
                     bit_met_s[25],
                     bit_met_s[33],
                     bit_met_s[41],
                     bit_met_s[49],
                     bit_met_s[57]);
    xmm2 = max_epi16(bit_met_s[6],
                     bit_met_s[14],
                     bit_met_s[22],
                     bit_met_s[30],
                     bit_met_s[38],
                     bit_met_s[46],
                     bit_met_s[54],
                     bit_met_s[62]);
    xmm3 = max_epi16(bit_met_s[7],
                     bit_met_s[15],
                     bit_met_s[23],
                     bit_met_s[31],
                     bit_met_s[39],
                     bit_met_s[47],
                     bit_met_s[55],
                     bit_met_s[63]);
    logmax_den_re0 = simde_mm_max_epi16(simde_mm_max_epi16(xmm0, xmm1), simde_mm_max_epi16(xmm2, xmm3));

    xmm0 = max_epi16(bit_met_s[4],
                     bit_met_s[12],
                     bit_met_s[20],
                     bit_met_s[28],
                     bit_met_s[36],
                     bit_met_s[44],
                     bit_met_s[52],
                     bit_met_s[60]);
    xmm1 = max_epi16(bit_met_s[5],
                     bit_met_s[13],
                     bit_met_s[21],
                     bit_met_s[29],
                     bit_met_s[37],
                     bit_met_s[45],
                     bit_met_s[53],
                     bit_met_s[61]);
    xmm2 = max_epi16(bit_met_s[3],
                     bit_met_s[11],
                     bit_met_s[19],
                     bit_met_s[27],
                     bit_met_s[35],
                     bit_met_s[43],
                     bit_met_s[51],
                     bit_met_s[59]);
    xmm3 = max_epi16(bit_met_s[2],
                     bit_met_s[10],
                     bit_met_s[18],
                     bit_met_s[26],
                     bit_met_s[34],
                     bit_met_s[42],
                     bit_met_s[50],
                     bit_met_s[58]);
    logmax_num_re0 = simde_mm_max_epi16(simde_mm_max_epi16(xmm0, xmm1), simde_mm_max_epi16(xmm2, xmm3));

    y0i = simde_mm_subs_epi16(logmax_num_re0, logmax_den_re0);

    // Detection for 5th bit
    xmm0 = max_epi16(bit_met_s[63],
                     bit_met_s[62],
                     bit_met_s[61],
                     bit_met_s[60],
                     bit_met_s[59],
                     bit_met_s[58],
                     bit_met_s[57],
                     bit_met_s[56]);
    xmm1 = max_epi16(bit_met_s[39],
                     bit_met_s[38],
                     bit_met_s[37],
                     bit_met_s[36],
                     bit_met_s[35],
                     bit_met_s[34],
                     bit_met_s[33],
                     bit_met_s[32]);
    xmm2 = max_epi16(bit_met_s[31],
                     bit_met_s[30],
                     bit_met_s[29],
                     bit_met_s[28],
                     bit_met_s[27],
                     bit_met_s[26],
                     bit_met_s[25],
                     bit_met_s[24]);
    xmm3 =
        max_epi16(bit_met_s[7], bit_met_s[6], bit_met_s[5], bit_met_s[4], bit_met_s[3], bit_met_s[2], bit_met_s[1], bit_met_s[0]);
    logmax_den_re0 = simde_mm_max_epi16(simde_mm_max_epi16(xmm0, xmm1), simde_mm_max_epi16(xmm2, xmm3));

    xmm0 = max_epi16(bit_met_s[55],
                     bit_met_s[54],
                     bit_met_s[53],
                     bit_met_s[52],
                     bit_met_s[51],
                     bit_met_s[50],
                     bit_met_s[49],
                     bit_met_s[48]);
    xmm1 = max_epi16(bit_met_s[47],
                     bit_met_s[46],
                     bit_met_s[45],
                     bit_met_s[44],
                     bit_met_s[43],
                     bit_met_s[42],
                     bit_met_s[41],
                     bit_met_s[40]);
    xmm2 = max_epi16(bit_met_s[23],
                     bit_met_s[22],
                     bit_met_s[21],
                     bit_met_s[20],
                     bit_met_s[19],
                     bit_met_s[18],
                     bit_met_s[17],
                     bit_met_s[16]);
    xmm3 = max_epi16(bit_met_s[15],
                     bit_met_s[14],
                     bit_met_s[13],
                     bit_met_s[12],
                     bit_met_s[11],
                     bit_met_s[10],
                     bit_met_s[9],
                     bit_met_s[8]);
    logmax_num_re0 = simde_mm_max_epi16(simde_mm_max_epi16(xmm0, xmm1), simde_mm_max_epi16(xmm2, xmm3));

    y1i = simde_mm_subs_epi16(logmax_num_re0, logmax_den_re0);

    // Detection for 6th bit
    xmm0 = max_epi16(bit_met_s[0],
                     bit_met_s[8],
                     bit_met_s[16],
                     bit_met_s[24],
                     bit_met_s[32],
                     bit_met_s[40],
                     bit_met_s[48],
                     bit_met_s[56]);
    xmm1 = max_epi16(bit_met_s[3],
                     bit_met_s[11],
                     bit_met_s[19],
                     bit_met_s[27],
                     bit_met_s[35],
                     bit_met_s[43],
                     bit_met_s[51],
                     bit_met_s[59]);
    xmm2 = max_epi16(bit_met_s[4],
                     bit_met_s[12],
                     bit_met_s[20],
                     bit_met_s[28],
                     bit_met_s[36],
                     bit_met_s[44],
                     bit_met_s[52],
                     bit_met_s[60]);
    xmm3 = max_epi16(bit_met_s[7],
                     bit_met_s[15],
                     bit_met_s[23],
                     bit_met_s[31],
                     bit_met_s[39],
                     bit_met_s[47],
                     bit_met_s[55],
                     bit_met_s[63]);
    logmax_den_re0 = simde_mm_max_epi16(simde_mm_max_epi16(xmm0, xmm1), simde_mm_max_epi16(xmm2, xmm3));

    xmm0 = max_epi16(bit_met_s[6],
                     bit_met_s[14],
                     bit_met_s[22],
                     bit_met_s[30],
                     bit_met_s[38],
                     bit_met_s[46],
                     bit_met_s[54],
                     bit_met_s[62]);
    xmm1 = max_epi16(bit_met_s[5],
                     bit_met_s[13],
                     bit_met_s[21],
                     bit_met_s[29],
                     bit_met_s[37],
                     bit_met_s[45],
                     bit_met_s[53],
                     bit_met_s[61]);
    xmm2 = max_epi16(bit_met_s[2],
                     bit_met_s[10],
                     bit_met_s[18],
                     bit_met_s[26],
                     bit_met_s[34],
                     bit_met_s[42],
                     bit_met_s[50],
                     bit_met_s[58]);
    xmm3 = max_epi16(bit_met_s[1],
                     bit_met_s[9],
                     bit_met_s[17],
                     bit_met_s[25],
                     bit_met_s[33],
                     bit_met_s[41],
                     bit_met_s[49],
                     bit_met_s[57]);
    logmax_num_re0 = simde_mm_max_epi16(simde_mm_max_epi16(xmm0, xmm1), simde_mm_max_epi16(xmm2, xmm3));

    simde__m128i y2i = simde_mm_subs_epi16(logmax_num_re0, logmax_den_re0);

    // Map to output stream. RE-exact: this iter covers REs [i*4, i*4+8); write only those < length
    // so the tail never spills past nb_re into the adjacent layer's buffer (tile-safety).
    for (int re = 0; re < 8 && (uint32_t)(i * 4 + re) < length; re++) {
      *stream0_out++ = ((short *)&y0r)[re];
      *stream0_out++ = ((short *)&y1r)[re];
      *stream0_out++ = ((short *)&y2r)[re];
      *stream0_out++ = ((short *)&y0i)[re];
      *stream0_out++ = ((short *)&y1i)[re];
      *stream0_out++ = ((short *)&y2i)[re];
    }
  }
#else
  simde__m256i *rho01_256i = (simde__m256i *)rho01;
  simde__m256i *stream0_256i_in = (simde__m256i *)stream0_in;
  simde__m256i *stream1_256i_in = (simde__m256i *)stream1_in;
  simde__m256i *ch_mag_256i = (simde__m256i *)ch_mag;
  simde__m256i *ch_mag_256i_i = (simde__m256i *)ch_mag_i;

  simde__m256i ONE_OVER_SQRT_42 = simde_mm256_broadcastw_epi16(simde_mm_set1_epi16(10112)); // round(1/sqrt(42)*2^16)
  simde__m256i THREE_OVER_SQRT_42 = simde_mm256_broadcastw_epi16(simde_mm_set1_epi16(30337)); // round(3/sqrt(42)*2^16)
  simde__m256i FIVE_OVER_SQRT_42 = simde_mm256_broadcastw_epi16(simde_mm_set1_epi16(25281)); // round(5/sqrt(42)*2^15)
  simde__m256i SEVEN_OVER_SQRT_42 = simde_mm256_broadcastw_epi16(simde_mm_set1_epi16(17697)); // round(7/sqrt(42)*2^14) Q2.14
  simde__m256i ONE_OVER_SQRT_2 = simde_mm256_broadcastw_epi16(simde_mm_set1_epi16(23170)); // round(1/sqrt(2)*2^15)
  simde__m256i ONE_OVER_SQRT_2_42 = simde_mm256_broadcastw_epi16(simde_mm_set1_epi16(3575)); // round(1/sqrt(2*42)*2^15)
  simde__m256i THREE_OVER_SQRT_2_42 = simde_mm256_broadcastw_epi16(simde_mm_set1_epi16(10726)); // round(3/sqrt(2*42)*2^15)
  simde__m256i FIVE_OVER_SQRT_2_42 = simde_mm256_broadcastw_epi16(simde_mm_set1_epi16(17876)); // round(5/sqrt(2*42)*2^15)
  simde__m256i SEVEN_OVER_SQRT_2_42 = simde_mm256_broadcastw_epi16(simde_mm_set1_epi16(25027)); // round(7/sqrt(2*42)*2^15)
  simde__m256i FORTYNINE_OVER_FOUR_SQRT_42 =
      simde_mm256_broadcastw_epi16(simde_mm_set1_epi16(30969)); // round(49/(4*sqrt(42))*2^14), Q2.14
  simde__m256i THIRTYSEVEN_OVER_FOUR_SQRT_42 =
      simde_mm256_broadcastw_epi16(simde_mm_set1_epi16(23385)); // round(37/(4*sqrt(42))*2^14), Q2.14
  simde__m256i TWENTYFIVE_OVER_FOUR_SQRT_42 =
      simde_mm256_broadcastw_epi16(simde_mm_set1_epi16(31601)); // round(25/(4*sqrt(42))*2^15)
  simde__m256i TWENTYNINE_OVER_FOUR_SQRT_42 =
      simde_mm256_broadcastw_epi16(simde_mm_set1_epi16(18329)); // round(29/(4*sqrt(42))*2^15), Q2.14
  simde__m256i SEVENTEEN_OVER_FOUR_SQRT_42 =
      simde_mm256_broadcastw_epi16(simde_mm_set1_epi16(21489)); // round(17/(4*sqrt(42))*2^15)
  simde__m256i NINE_OVER_FOUR_SQRT_42 = simde_mm256_broadcastw_epi16(simde_mm_set1_epi16(11376)); // round(9/(4*sqrt(42))*2^15)
  simde__m256i THIRTEEN_OVER_FOUR_SQRT_42 = simde_mm256_broadcastw_epi16(simde_mm_set1_epi16(16433)); // round(13/(4*sqrt(42))*2^15)
  simde__m256i FIVE_OVER_FOUR_SQRT_42 = simde_mm256_broadcastw_epi16(simde_mm_set1_epi16(6320)); // round(5/(4*sqrt(42))*2^15)
  simde__m256i ONE_OVER_FOUR_SQRT_42 = simde_mm256_broadcastw_epi16(simde_mm_set1_epi16(1264)); // round(1/(4*sqrt(42))*2^15)
  simde__m256i SQRT_42_OVER_FOUR = simde_mm256_broadcastw_epi16(simde_mm_set1_epi16(13272)); // round(sqrt(42)/4*2^13), Q3.12

  simde__m256i ch_mag_des;
  simde__m256i ch_mag_int;
  simde__m256i y0r_one_over_sqrt_21;
  simde__m256i y0r_three_over_sqrt_21;
  simde__m256i y0r_five_over_sqrt_21;
  simde__m256i y0r_seven_over_sqrt_21;
  simde__m256i y0i_one_over_sqrt_21;
  simde__m256i y0i_three_over_sqrt_21;
  simde__m256i y0i_five_over_sqrt_21;
  simde__m256i y0i_seven_over_sqrt_21;
  simde__m256i ch_mag_int_with_sigma2;
  simde__m256i two_ch_mag_int_with_sigma2;
  simde__m256i three_ch_mag_int_with_sigma2;

  uint32_t len256 = (length + 7) >> 3;

  for (int i = 0; i < len256; i += 2) {
    // Get rho
    simde__m256i xmm0, xmm1, xmm2, xmm3, xmm4, xmm5, xmm6, xmm7, xmm8;
    oai_mm256_separate_real_imag_parts(&xmm2, &xmm3, rho01_256i[i], rho01_256i[i + 1]);

    simde__m256i rho_rpi = simde_mm256_adds_epi16(xmm2, xmm3); // rho = Re(rho) + Im(rho)
    simde__m256i rho_rmi = simde_mm256_subs_epi16(xmm2, xmm3); // rho* = Re(rho) - Im(rho)

    // Compute the different rhos
    simde__m256i rho_rs[32];
    rho_rs[27] = simde_mm256_mulhi_epi16(rho_rpi, ONE_OVER_SQRT_42);
    rho_rs[28] = simde_mm256_mulhi_epi16(rho_rmi, ONE_OVER_SQRT_42);
    rho_rs[18] = simde_mm256_mulhi_epi16(rho_rpi, THREE_OVER_SQRT_42);
    rho_rs[21] = simde_mm256_mulhi_epi16(rho_rmi, THREE_OVER_SQRT_42);
    rho_rs[9] = simde_mm256_mulhi_epi16(rho_rpi, FIVE_OVER_SQRT_42);
    rho_rs[14] = simde_mm256_mulhi_epi16(rho_rmi, FIVE_OVER_SQRT_42);
    rho_rs[0] = simde_mm256_mulhi_epi16(rho_rpi, SEVEN_OVER_SQRT_42);
    rho_rs[7] = simde_mm256_mulhi_epi16(rho_rmi, SEVEN_OVER_SQRT_42);

    rho_rs[9] = simde_mm256_slli_epi16(rho_rs[9], 1);
    rho_rs[14] = simde_mm256_slli_epi16(rho_rs[14], 1);
    rho_rs[0] = simde_mm256_slli_epi16(rho_rs[0], 2);
    rho_rs[7] = simde_mm256_slli_epi16(rho_rs[7], 2);

    xmm4 = simde_mm256_mulhi_epi16(xmm2, ONE_OVER_SQRT_42);
    xmm5 = simde_mm256_mulhi_epi16(xmm3, ONE_OVER_SQRT_42);
    xmm6 = simde_mm256_mulhi_epi16(xmm3, THREE_OVER_SQRT_42);
    xmm7 = simde_mm256_mulhi_epi16(xmm3, FIVE_OVER_SQRT_42);
    xmm8 = simde_mm256_mulhi_epi16(xmm3, SEVEN_OVER_SQRT_42);
    xmm7 = simde_mm256_slli_epi16(xmm7, 1);
    xmm8 = simde_mm256_slli_epi16(xmm8, 2);

    rho_rs[26] = simde_mm256_adds_epi16(xmm4, xmm6);
    rho_rs[29] = simde_mm256_subs_epi16(xmm4, xmm6);
    rho_rs[25] = simde_mm256_adds_epi16(xmm4, xmm7);
    rho_rs[30] = simde_mm256_subs_epi16(xmm4, xmm7);
    rho_rs[24] = simde_mm256_adds_epi16(xmm4, xmm8);
    rho_rs[31] = simde_mm256_subs_epi16(xmm4, xmm8);

    xmm4 = simde_mm256_mulhi_epi16(xmm2, THREE_OVER_SQRT_42);
    rho_rs[19] = simde_mm256_adds_epi16(xmm4, xmm5);
    rho_rs[20] = simde_mm256_subs_epi16(xmm4, xmm5);
    rho_rs[17] = simde_mm256_adds_epi16(xmm4, xmm7);
    rho_rs[22] = simde_mm256_subs_epi16(xmm4, xmm7);
    rho_rs[16] = simde_mm256_adds_epi16(xmm4, xmm8);
    rho_rs[23] = simde_mm256_subs_epi16(xmm4, xmm8);

    xmm4 = simde_mm256_mulhi_epi16(xmm2, FIVE_OVER_SQRT_42);
    xmm4 = simde_mm256_slli_epi16(xmm4, 1);
    rho_rs[11] = simde_mm256_adds_epi16(xmm4, xmm5);
    rho_rs[12] = simde_mm256_subs_epi16(xmm4, xmm5);
    rho_rs[10] = simde_mm256_adds_epi16(xmm4, xmm6);
    rho_rs[13] = simde_mm256_subs_epi16(xmm4, xmm6);
    rho_rs[8] = simde_mm256_adds_epi16(xmm4, xmm8);
    rho_rs[15] = simde_mm256_subs_epi16(xmm4, xmm8);

    xmm4 = simde_mm256_mulhi_epi16(xmm2, SEVEN_OVER_SQRT_42);
    xmm4 = simde_mm256_slli_epi16(xmm4, 2);
    rho_rs[3] = simde_mm256_adds_epi16(xmm4, xmm5);
    rho_rs[4] = simde_mm256_subs_epi16(xmm4, xmm5);
    rho_rs[2] = simde_mm256_adds_epi16(xmm4, xmm6);
    rho_rs[5] = simde_mm256_subs_epi16(xmm4, xmm6);
    rho_rs[1] = simde_mm256_adds_epi16(xmm4, xmm7);
    rho_rs[6] = simde_mm256_subs_epi16(xmm4, xmm7);

    // Rearrange interfering MF output
    simde__m256i y1r, y1i;
    oai_mm256_separate_real_imag_parts(&y1r, &y1i, stream1_256i_in[i], stream1_256i_in[i + 1]);

    // Psi_r calculation from rho_rpi or rho_rmi
    xmm0 = simde_mm256_broadcastw_epi16(simde_mm_set1_epi16(0)); // ZERO for abs_pi16
    xmm2 = simde_mm256_subs_epi16(rho_rs[0], y1r);

    simde__m256i psi_r_s[64];
    for (int j = 0; j < 32; j++) // psi_r_s[0~31], rho_rs[0~31]
      psi_r_s[j] = simde_mm256_abs_epi16(simde_mm256_subs_epi16(rho_rs[j], y1r));
    for (int j = 32; j < 64; j++) // psi_r_s[32~64], rho_rs[31~0]
      psi_r_s[j] = simde_mm256_abs_epi16(simde_mm256_adds_epi16(rho_rs[63 - j], y1r));

    // simde__m256i psi_i calculation from rho_rpi or rho_rmi
    simde__m256i psi_i_s[64];
    const uint8_t rho_rs_index[32] = {7, 15, 23, 31, 24, 16, 8,  0, 6, 14, 22, 30, 25, 17, 9,  1,
                                      5, 13, 21, 29, 26, 18, 10, 2, 4, 12, 20, 28, 27, 19, 11, 3};
    for (int k = 0; k < 32; k += 8) { // psi_i_s[0~31]
      for (int j = k; j < k + 4; j++)
        psi_i_s[j] = simde_mm256_abs_epi16(simde_mm256_subs_epi16(rho_rs[rho_rs_index[j]], y1i));
      for (int j = k + 4; j < k + 8; j++)
        psi_i_s[j] = simde_mm256_abs_epi16(simde_mm256_adds_epi16(rho_rs[rho_rs_index[j]], y1i));
    }
    for (int k = 32; k < 64; k += 8) { // psi_i_s[32~64]
      for (int j = k; j < k + 4; j++)
        psi_i_s[j] = simde_mm256_abs_epi16(simde_mm256_subs_epi16(rho_rs[rho_rs_index[63 - j]], y1i));
      for (int j = k + 4; j < k + 8; j++)
        psi_i_s[j] = simde_mm256_abs_epi16(simde_mm256_adds_epi16(rho_rs[rho_rs_index[63 - j]], y1i));
    }

    // Rearrange desired MF output
    simde__m256i y0r, y0i;
    oai_mm256_separate_real_imag_parts(&y0r, &y0i, stream0_256i_in[i], stream0_256i_in[i + 1]);

    // Rearrange desired channel magnitudes
    // [|h|^2(1),|h|^2(1),|h|^2(2),|h|^2(2),...,,|h|^2(7),|h|^2(7)]*(2/sqrt(10))
    // xmm2 is dummy variable that contains the same values as ch_mag_des
    oai_mm256_separate_real_imag_parts(&ch_mag_des, &xmm2, ch_mag_256i[i], ch_mag_256i[i + 1]);

    // Rearrange interfering channel magnitudes
    oai_mm256_separate_real_imag_parts(&ch_mag_int, &xmm2, ch_mag_256i_i[i], ch_mag_256i_i[i + 1]);

    y0r_one_over_sqrt_21 = simde_mm256_mulhi_epi16(y0r, ONE_OVER_SQRT_42);
    y0r_three_over_sqrt_21 = simde_mm256_mulhi_epi16(y0r, THREE_OVER_SQRT_42);
    y0r_five_over_sqrt_21 = simde_mm256_mulhi_epi16(y0r, FIVE_OVER_SQRT_42);
    y0r_five_over_sqrt_21 = simde_mm256_slli_epi16(y0r_five_over_sqrt_21, 1);
    y0r_seven_over_sqrt_21 = simde_mm256_mulhi_epi16(y0r, SEVEN_OVER_SQRT_42);
    y0r_seven_over_sqrt_21 = simde_mm256_slli_epi16(y0r_seven_over_sqrt_21, 2); // Q2.14

    y0i_one_over_sqrt_21 = simde_mm256_mulhi_epi16(y0i, ONE_OVER_SQRT_42);
    y0i_three_over_sqrt_21 = simde_mm256_mulhi_epi16(y0i, THREE_OVER_SQRT_42);
    y0i_five_over_sqrt_21 = simde_mm256_mulhi_epi16(y0i, FIVE_OVER_SQRT_42);
    y0i_five_over_sqrt_21 = simde_mm256_slli_epi16(y0i_five_over_sqrt_21, 1);
    y0i_seven_over_sqrt_21 = simde_mm256_mulhi_epi16(y0i, SEVEN_OVER_SQRT_42);
    y0i_seven_over_sqrt_21 = simde_mm256_slli_epi16(y0i_seven_over_sqrt_21, 2); // Q2.14

    simde__m256i y0_s[64];
    const simde__m256i y0r_over_s[8] = {y0r_seven_over_sqrt_21,
                                        y0r_five_over_sqrt_21,
                                        y0r_three_over_sqrt_21,
                                        y0r_one_over_sqrt_21};
    for (int j = 0; j < 32; j += 8) {
      y0_s[j + 0] = simde_mm256_adds_epi16(y0r_over_s[j >> 3], y0i_seven_over_sqrt_21);
      y0_s[j + 1] = simde_mm256_adds_epi16(y0r_over_s[j >> 3], y0i_five_over_sqrt_21);
      y0_s[j + 2] = simde_mm256_adds_epi16(y0r_over_s[j >> 3], y0i_three_over_sqrt_21);
      y0_s[j + 3] = simde_mm256_adds_epi16(y0r_over_s[j >> 3], y0i_one_over_sqrt_21);
      y0_s[j + 4] = simde_mm256_subs_epi16(y0r_over_s[j >> 3], y0i_one_over_sqrt_21);
      y0_s[j + 5] = simde_mm256_subs_epi16(y0r_over_s[j >> 3], y0i_three_over_sqrt_21);
      y0_s[j + 6] = simde_mm256_subs_epi16(y0r_over_s[j >> 3], y0i_five_over_sqrt_21);
      y0_s[j + 7] = simde_mm256_subs_epi16(y0r_over_s[j >> 3], y0i_seven_over_sqrt_21);
    }

    ch_mag_int_with_sigma2 = simde_mm256_srai_epi16(ch_mag_int, 1); // *2
    two_ch_mag_int_with_sigma2 = ch_mag_int; // *4
    three_ch_mag_int_with_sigma2 = simde_mm256_adds_epi16(ch_mag_int_with_sigma2, two_ch_mag_int_with_sigma2); // *6
    simde__m256i a_r_s[64];
    simde__m256i a_i_s[64];
    simde__m256i psi_a_s[64];
    simde__m256i a_sq_s[64];
    for (int j = 0; j < 64; j++) {
      // Detection of interference term
      a_r_s[j] = interference_abs_64qam_epi16_256(psi_r_s[j],
                                                  ch_mag_int_with_sigma2,
                                                  two_ch_mag_int_with_sigma2,
                                                  three_ch_mag_int_with_sigma2,
                                                  ONE_OVER_SQRT_2_42,
                                                  THREE_OVER_SQRT_2_42,
                                                  FIVE_OVER_SQRT_2_42,
                                                  SEVEN_OVER_SQRT_2_42);
      a_i_s[j] = interference_abs_64qam_epi16_256(psi_i_s[j],
                                                  ch_mag_int_with_sigma2,
                                                  two_ch_mag_int_with_sigma2,
                                                  three_ch_mag_int_with_sigma2,
                                                  ONE_OVER_SQRT_2_42,
                                                  THREE_OVER_SQRT_2_42,
                                                  FIVE_OVER_SQRT_2_42,
                                                  SEVEN_OVER_SQRT_2_42);

      // Calculation of a group of two terms in the bit metric involving product of psi and interference
      psi_a_s[j] = prodsum_psi_a_epi16_256(psi_r_s[j], a_r_s[j], psi_i_s[j], a_i_s[j]);

      // Multiply by sqrt(2)
      psi_a_s[j] = simde_mm256_slli_epi16(simde_mm256_mulhi_epi16(psi_a_s[j], ONE_OVER_SQRT_2), 2);

      // Calculation of a group of two terms in the bit metric involving squares of interference
      a_sq_s[j] = square_a_64qam_epi16_256(a_r_s[j], a_i_s[j], ch_mag_int, SQRT_42_OVER_FOUR);
    }

    // Computing different multiples of ||h0||^2
    simde__m256i ch_mag_with_sigma2[10];
    enum ch_mag_over_42with_sigma2_vals { mag2 = 0, mag10, mag26, mag18, mag34, mag58, mag50, mag74, mag98 };
    // x=1, y=1
    ch_mag_with_sigma2[mag2] = simde_mm256_slli_epi16(simde_mm256_mulhi_epi16(ch_mag_des, ONE_OVER_FOUR_SQRT_42), 1);
    // x=1, y=3
    ch_mag_with_sigma2[mag10] = simde_mm256_slli_epi16(simde_mm256_mulhi_epi16(ch_mag_des, FIVE_OVER_FOUR_SQRT_42), 1);
    // x=1, x=5
    ch_mag_with_sigma2[mag26] = simde_mm256_slli_epi16(simde_mm256_mulhi_epi16(ch_mag_des, THIRTEEN_OVER_FOUR_SQRT_42), 1);
    // x=1, y=7
    ch_mag_with_sigma2[mag50] = simde_mm256_slli_epi16(simde_mm256_mulhi_epi16(ch_mag_des, TWENTYFIVE_OVER_FOUR_SQRT_42), 1);
    // x=3, y=3
    ch_mag_with_sigma2[mag18] = simde_mm256_slli_epi16(simde_mm256_mulhi_epi16(ch_mag_des, NINE_OVER_FOUR_SQRT_42), 1);
    // x=3, y=5
    ch_mag_with_sigma2[mag34] = simde_mm256_slli_epi16(simde_mm256_mulhi_epi16(ch_mag_des, SEVENTEEN_OVER_FOUR_SQRT_42), 1);
    // x=3, y=7
    ch_mag_with_sigma2[mag58] = simde_mm256_slli_epi16(simde_mm256_mulhi_epi16(ch_mag_des, TWENTYNINE_OVER_FOUR_SQRT_42), 2);
    // x=5, y=5
    ch_mag_with_sigma2[mag50] = simde_mm256_slli_epi16(simde_mm256_mulhi_epi16(ch_mag_des, TWENTYFIVE_OVER_FOUR_SQRT_42), 1);
    // x=5, y=7
    ch_mag_with_sigma2[mag74] = simde_mm256_slli_epi16(simde_mm256_mulhi_epi16(ch_mag_des, THIRTYSEVEN_OVER_FOUR_SQRT_42), 2);
    // x=7, y=7
    ch_mag_with_sigma2[mag98] = simde_mm256_slli_epi16(simde_mm256_mulhi_epi16(ch_mag_des, FORTYNINE_OVER_FOUR_SQRT_42), 2);

    // Computing Metrics
    simde__m256i bit_met_s[64];
    const enum ch_mag_over_42with_sigma2_vals table[] = {
        mag98, mag74, mag58, mag50, mag50, mag58, mag74, mag98, mag74, mag50, mag34, mag26, mag26, mag34, mag50, mag74,
        mag58, mag34, mag18, mag10, mag10, mag18, mag34, mag58, mag50, mag26, mag10, mag2,  mag2,  mag10, mag26, mag50};

    for (int i = 0; i < 32; i++) {
      const simde__m256i x = simde_mm256_adds_epi16(simde_mm256_subs_epi16(psi_a_s[i], a_sq_s[i]), y0_s[i]);
      bit_met_s[i] = simde_mm256_subs_epi16(x, ch_mag_with_sigma2[table[i]]);
    }
    for (int i = 0; i < 32; i++) {
      const simde__m256i x = simde_mm256_subs_epi16(simde_mm256_subs_epi16(psi_a_s[32 + i], a_sq_s[32 + i]), y0_s[31 - i]);
      bit_met_s[32 + i] = simde_mm256_subs_epi16(x, ch_mag_with_sigma2[table[31 - i]]);
    }

    // Detection for bits
    simde__m256i logmax_den_re0;
    simde__m256i logmax_num_re0;
    // Detection for 1st bit
    // bit = 1
    xmm0 = max_epi16_256(bit_met_s[56],
                         bit_met_s[57],
                         bit_met_s[58],
                         bit_met_s[59],
                         bit_met_s[60],
                         bit_met_s[61],
                         bit_met_s[62],
                         bit_met_s[63]);
    xmm1 = max_epi16_256(bit_met_s[48],
                         bit_met_s[49],
                         bit_met_s[50],
                         bit_met_s[51],
                         bit_met_s[52],
                         bit_met_s[53],
                         bit_met_s[54],
                         bit_met_s[55]);
    xmm2 = max_epi16_256(bit_met_s[40],
                         bit_met_s[41],
                         bit_met_s[42],
                         bit_met_s[43],
                         bit_met_s[44],
                         bit_met_s[45],
                         bit_met_s[46],
                         bit_met_s[47]);
    xmm3 = max_epi16_256(bit_met_s[32],
                         bit_met_s[33],
                         bit_met_s[34],
                         bit_met_s[35],
                         bit_met_s[36],
                         bit_met_s[37],
                         bit_met_s[38],
                         bit_met_s[39]);
    logmax_den_re0 = simde_mm256_max_epi16(simde_mm256_max_epi16(xmm0, xmm1), simde_mm256_max_epi16(xmm2, xmm3));

    // bit = 0
    xmm0 = max_epi16_256(bit_met_s[0],
                         bit_met_s[1],
                         bit_met_s[2],
                         bit_met_s[3],
                         bit_met_s[4],
                         bit_met_s[5],
                         bit_met_s[6],
                         bit_met_s[7]);
    xmm1 = max_epi16_256(bit_met_s[8],
                         bit_met_s[9],
                         bit_met_s[10],
                         bit_met_s[11],
                         bit_met_s[12],
                         bit_met_s[13],
                         bit_met_s[14],
                         bit_met_s[15]);
    xmm2 = max_epi16_256(bit_met_s[16],
                         bit_met_s[17],
                         bit_met_s[18],
                         bit_met_s[19],
                         bit_met_s[20],
                         bit_met_s[21],
                         bit_met_s[22],
                         bit_met_s[23]);
    xmm3 = max_epi16_256(bit_met_s[24],
                         bit_met_s[25],
                         bit_met_s[26],
                         bit_met_s[27],
                         bit_met_s[28],
                         bit_met_s[29],
                         bit_met_s[30],
                         bit_met_s[31]);
    logmax_num_re0 = simde_mm256_max_epi16(simde_mm256_max_epi16(xmm0, xmm1), simde_mm256_max_epi16(xmm2, xmm3));

    y0r = simde_mm256_subs_epi16(logmax_num_re0, logmax_den_re0);

    // Detection for 2nd bit
    // bit = 1
    xmm0 = max_epi16_256(bit_met_s[4],
                         bit_met_s[12],
                         bit_met_s[20],
                         bit_met_s[28],
                         bit_met_s[36],
                         bit_met_s[44],
                         bit_met_s[52],
                         bit_met_s[60]);
    xmm1 = max_epi16_256(bit_met_s[5],
                         bit_met_s[13],
                         bit_met_s[21],
                         bit_met_s[29],
                         bit_met_s[37],
                         bit_met_s[45],
                         bit_met_s[53],
                         bit_met_s[61]);
    xmm2 = max_epi16_256(bit_met_s[6],
                         bit_met_s[14],
                         bit_met_s[22],
                         bit_met_s[30],
                         bit_met_s[38],
                         bit_met_s[46],
                         bit_met_s[54],
                         bit_met_s[62]);
    xmm3 = max_epi16_256(bit_met_s[7],
                         bit_met_s[15],
                         bit_met_s[23],
                         bit_met_s[31],
                         bit_met_s[39],
                         bit_met_s[47],
                         bit_met_s[55],
                         bit_met_s[63]);
    logmax_den_re0 = simde_mm256_max_epi16(simde_mm256_max_epi16(xmm0, xmm1), simde_mm256_max_epi16(xmm2, xmm3));

    // bit = 0
    xmm0 = max_epi16_256(bit_met_s[3],
                         bit_met_s[11],
                         bit_met_s[19],
                         bit_met_s[27],
                         bit_met_s[35],
                         bit_met_s[43],
                         bit_met_s[51],
                         bit_met_s[59]);
    xmm1 = max_epi16_256(bit_met_s[2],
                         bit_met_s[10],
                         bit_met_s[18],
                         bit_met_s[26],
                         bit_met_s[34],
                         bit_met_s[42],
                         bit_met_s[50],
                         bit_met_s[58]);
    xmm2 = max_epi16_256(bit_met_s[1],
                         bit_met_s[9],
                         bit_met_s[17],
                         bit_met_s[25],
                         bit_met_s[33],
                         bit_met_s[41],
                         bit_met_s[49],
                         bit_met_s[57]);
    xmm3 = max_epi16_256(bit_met_s[0],
                         bit_met_s[8],
                         bit_met_s[16],
                         bit_met_s[24],
                         bit_met_s[32],
                         bit_met_s[40],
                         bit_met_s[48],
                         bit_met_s[56]);
    logmax_num_re0 = simde_mm256_max_epi16(simde_mm256_max_epi16(xmm0, xmm1), simde_mm256_max_epi16(xmm2, xmm3));

    y1r = simde_mm256_subs_epi16(logmax_num_re0, logmax_den_re0);

    // Detection for 3rd bit
    xmm0 = max_epi16_256(bit_met_s[63],
                         bit_met_s[62],
                         bit_met_s[61],
                         bit_met_s[60],
                         bit_met_s[59],
                         bit_met_s[58],
                         bit_met_s[57],
                         bit_met_s[56]);
    xmm1 = max_epi16_256(bit_met_s[55],
                         bit_met_s[54],
                         bit_met_s[53],
                         bit_met_s[52],
                         bit_met_s[51],
                         bit_met_s[50],
                         bit_met_s[49],
                         bit_met_s[48]);
    xmm2 = max_epi16_256(bit_met_s[15],
                         bit_met_s[14],
                         bit_met_s[13],
                         bit_met_s[12],
                         bit_met_s[11],
                         bit_met_s[10],
                         bit_met_s[9],
                         bit_met_s[8]);
    xmm3 = max_epi16_256(bit_met_s[7],
                         bit_met_s[6],
                         bit_met_s[5],
                         bit_met_s[4],
                         bit_met_s[3],
                         bit_met_s[2],
                         bit_met_s[1],
                         bit_met_s[0]);
    logmax_den_re0 = simde_mm256_max_epi16(simde_mm256_max_epi16(xmm0, xmm1), simde_mm256_max_epi16(xmm2, xmm3));

    xmm0 = max_epi16_256(bit_met_s[47],
                         bit_met_s[46],
                         bit_met_s[45],
                         bit_met_s[44],
                         bit_met_s[43],
                         bit_met_s[42],
                         bit_met_s[41],
                         bit_met_s[40]);
    xmm1 = max_epi16_256(bit_met_s[39],
                         bit_met_s[38],
                         bit_met_s[37],
                         bit_met_s[36],
                         bit_met_s[35],
                         bit_met_s[34],
                         bit_met_s[33],
                         bit_met_s[32]);
    xmm2 = max_epi16_256(bit_met_s[31],
                         bit_met_s[30],
                         bit_met_s[29],
                         bit_met_s[28],
                         bit_met_s[27],
                         bit_met_s[26],
                         bit_met_s[25],
                         bit_met_s[24]);
    xmm3 = max_epi16_256(bit_met_s[23],
                         bit_met_s[22],
                         bit_met_s[21],
                         bit_met_s[20],
                         bit_met_s[19],
                         bit_met_s[18],
                         bit_met_s[17],
                         bit_met_s[16]);
    logmax_num_re0 = simde_mm256_max_epi16(simde_mm256_max_epi16(xmm0, xmm1), simde_mm256_max_epi16(xmm2, xmm3));

    simde__m256i y2r = simde_mm256_subs_epi16(logmax_num_re0, logmax_den_re0);

    // Detection for 4th bit
    xmm0 = max_epi16_256(bit_met_s[0],
                         bit_met_s[8],
                         bit_met_s[16],
                         bit_met_s[24],
                         bit_met_s[32],
                         bit_met_s[40],
                         bit_met_s[48],
                         bit_met_s[56]);
    xmm1 = max_epi16_256(bit_met_s[1],
                         bit_met_s[9],
                         bit_met_s[17],
                         bit_met_s[25],
                         bit_met_s[33],
                         bit_met_s[41],
                         bit_met_s[49],
                         bit_met_s[57]);
    xmm2 = max_epi16_256(bit_met_s[6],
                         bit_met_s[14],
                         bit_met_s[22],
                         bit_met_s[30],
                         bit_met_s[38],
                         bit_met_s[46],
                         bit_met_s[54],
                         bit_met_s[62]);
    xmm3 = max_epi16_256(bit_met_s[7],
                         bit_met_s[15],
                         bit_met_s[23],
                         bit_met_s[31],
                         bit_met_s[39],
                         bit_met_s[47],
                         bit_met_s[55],
                         bit_met_s[63]);
    logmax_den_re0 = simde_mm256_max_epi16(simde_mm256_max_epi16(xmm0, xmm1), simde_mm256_max_epi16(xmm2, xmm3));

    xmm0 = max_epi16_256(bit_met_s[4],
                         bit_met_s[12],
                         bit_met_s[20],
                         bit_met_s[28],
                         bit_met_s[36],
                         bit_met_s[44],
                         bit_met_s[52],
                         bit_met_s[60]);
    xmm1 = max_epi16_256(bit_met_s[5],
                         bit_met_s[13],
                         bit_met_s[21],
                         bit_met_s[29],
                         bit_met_s[37],
                         bit_met_s[45],
                         bit_met_s[53],
                         bit_met_s[61]);
    xmm2 = max_epi16_256(bit_met_s[3],
                         bit_met_s[11],
                         bit_met_s[19],
                         bit_met_s[27],
                         bit_met_s[35],
                         bit_met_s[43],
                         bit_met_s[51],
                         bit_met_s[59]);
    xmm3 = max_epi16_256(bit_met_s[2],
                         bit_met_s[10],
                         bit_met_s[18],
                         bit_met_s[26],
                         bit_met_s[34],
                         bit_met_s[42],
                         bit_met_s[50],
                         bit_met_s[58]);
    logmax_num_re0 = simde_mm256_max_epi16(simde_mm256_max_epi16(xmm0, xmm1), simde_mm256_max_epi16(xmm2, xmm3));

    y0i = simde_mm256_subs_epi16(logmax_num_re0, logmax_den_re0);

    // Detection for 5th bit
    xmm0 = max_epi16_256(bit_met_s[63],
                         bit_met_s[62],
                         bit_met_s[61],
                         bit_met_s[60],
                         bit_met_s[59],
                         bit_met_s[58],
                         bit_met_s[57],
                         bit_met_s[56]);
    xmm1 = max_epi16_256(bit_met_s[39],
                         bit_met_s[38],
                         bit_met_s[37],
                         bit_met_s[36],
                         bit_met_s[35],
                         bit_met_s[34],
                         bit_met_s[33],
                         bit_met_s[32]);
    xmm2 = max_epi16_256(bit_met_s[31],
                         bit_met_s[30],
                         bit_met_s[29],
                         bit_met_s[28],
                         bit_met_s[27],
                         bit_met_s[26],
                         bit_met_s[25],
                         bit_met_s[24]);
    xmm3 = max_epi16_256(bit_met_s[7],
                         bit_met_s[6],
                         bit_met_s[5],
                         bit_met_s[4],
                         bit_met_s[3],
                         bit_met_s[2],
                         bit_met_s[1],
                         bit_met_s[0]);
    logmax_den_re0 = simde_mm256_max_epi16(simde_mm256_max_epi16(xmm0, xmm1), simde_mm256_max_epi16(xmm2, xmm3));

    xmm0 = max_epi16_256(bit_met_s[55],
                         bit_met_s[54],
                         bit_met_s[53],
                         bit_met_s[52],
                         bit_met_s[51],
                         bit_met_s[50],
                         bit_met_s[49],
                         bit_met_s[48]);
    xmm1 = max_epi16_256(bit_met_s[47],
                         bit_met_s[46],
                         bit_met_s[45],
                         bit_met_s[44],
                         bit_met_s[43],
                         bit_met_s[42],
                         bit_met_s[41],
                         bit_met_s[40]);
    xmm2 = max_epi16_256(bit_met_s[23],
                         bit_met_s[22],
                         bit_met_s[21],
                         bit_met_s[20],
                         bit_met_s[19],
                         bit_met_s[18],
                         bit_met_s[17],
                         bit_met_s[16]);
    xmm3 = max_epi16_256(bit_met_s[15],
                         bit_met_s[14],
                         bit_met_s[13],
                         bit_met_s[12],
                         bit_met_s[11],
                         bit_met_s[10],
                         bit_met_s[9],
                         bit_met_s[8]);
    logmax_num_re0 = simde_mm256_max_epi16(simde_mm256_max_epi16(xmm0, xmm1), simde_mm256_max_epi16(xmm2, xmm3));

    y1i = simde_mm256_subs_epi16(logmax_num_re0, logmax_den_re0);

    // Detection for 6th bit
    xmm0 = max_epi16_256(bit_met_s[0],
                         bit_met_s[8],
                         bit_met_s[16],
                         bit_met_s[24],
                         bit_met_s[32],
                         bit_met_s[40],
                         bit_met_s[48],
                         bit_met_s[56]);
    xmm1 = max_epi16_256(bit_met_s[3],
                         bit_met_s[11],
                         bit_met_s[19],
                         bit_met_s[27],
                         bit_met_s[35],
                         bit_met_s[43],
                         bit_met_s[51],
                         bit_met_s[59]);
    xmm2 = max_epi16_256(bit_met_s[4],
                         bit_met_s[12],
                         bit_met_s[20],
                         bit_met_s[28],
                         bit_met_s[36],
                         bit_met_s[44],
                         bit_met_s[52],
                         bit_met_s[60]);
    xmm3 = max_epi16_256(bit_met_s[7],
                         bit_met_s[15],
                         bit_met_s[23],
                         bit_met_s[31],
                         bit_met_s[39],
                         bit_met_s[47],
                         bit_met_s[55],
                         bit_met_s[63]);
    logmax_den_re0 = simde_mm256_max_epi16(simde_mm256_max_epi16(xmm0, xmm1), simde_mm256_max_epi16(xmm2, xmm3));

    xmm0 = max_epi16_256(bit_met_s[6],
                         bit_met_s[14],
                         bit_met_s[22],
                         bit_met_s[30],
                         bit_met_s[38],
                         bit_met_s[46],
                         bit_met_s[54],
                         bit_met_s[62]);
    xmm1 = max_epi16_256(bit_met_s[5],
                         bit_met_s[13],
                         bit_met_s[21],
                         bit_met_s[29],
                         bit_met_s[37],
                         bit_met_s[45],
                         bit_met_s[53],
                         bit_met_s[61]);
    xmm2 = max_epi16_256(bit_met_s[2],
                         bit_met_s[10],
                         bit_met_s[18],
                         bit_met_s[26],
                         bit_met_s[34],
                         bit_met_s[42],
                         bit_met_s[50],
                         bit_met_s[58]);
    xmm3 = max_epi16_256(bit_met_s[1],
                         bit_met_s[9],
                         bit_met_s[17],
                         bit_met_s[25],
                         bit_met_s[33],
                         bit_met_s[41],
                         bit_met_s[49],
                         bit_met_s[57]);
    logmax_num_re0 = simde_mm256_max_epi16(simde_mm256_max_epi16(xmm0, xmm1), simde_mm256_max_epi16(xmm2, xmm3));

    simde__m256i y2i = simde_mm256_subs_epi16(logmax_num_re0, logmax_den_re0);

    // Map to output stream, difficult to do in SIMD since we have 6 16bit LLRs.
    // RE-exact: this iter covers REs [i*8, i*8+16); write only those < length so the tail never
    // spills past nb_re into the adjacent layer's buffer (tile-safety).
    for (int re = 0; re < 16 && (uint32_t)(i * 8 + re) < length; re++) {
      *stream0_out++ = ((short *)&y0r)[re];
      *stream0_out++ = ((short *)&y1r)[re];
      *stream0_out++ = ((short *)&y2r)[re];
      *stream0_out++ = ((short *)&y0i)[re];
      *stream0_out++ = ((short *)&y1i)[re];
      *stream0_out++ = ((short *)&y2i)[re];
    }
  }
#endif
}

/*
 * This function computes the LLRs of stream 0 (s_0) in presence of the interfering
 * stream 1 (s_1) assuming that both symbols are 256QAM.
 * Direct SIMD full ML 2-layer 256QAM (analogous to nr_qam64_llr_2layer for 64QAM).
 */
// 2-layer 256QAM direct SIMD full-ML LLR (analogue of nr_qam64_llr_2layer for 64QAM).
// Exact max-log search over all 256 constellation points, implemented by reusing the
// verified L-best machinery (fp32 metric) on the full 16x16 grid (pattern 3, O(256) per RE via
// the O(1) conditional slice). Replaces an earlier bespoke unrolled kernel that carried an
// imaginary-axis / magnitude-threshold bug (~46% sign disagreement
// vs the exact float reference nr_qam256_llr_2layer_lbest).
void nr_qam256_llr_2layer(c16_t *stream0_in,
                          c16_t *stream1_in,
                          c16_t *ch_mag,
                          c16_t *ch_mag_i,
                          int16_t *stream0_out,
                          c16_t *rho01,
                          uint32_t length)
{
  nr_qam256_llr_2layer_lbest_f32_simd16(stream0_in,
                                        stream1_in,
                                        ch_mag,
                                        ch_mag_i,
                                        stream0_out,
                                        rho01,
                                        length,
                                        3 /* full 16x16 ML */,
                                        0 /* seed unused by the full search */);
}

// Arithmetic right shift of n int16 LLRs in place (unaligned-safe, covers the remainder).
static void nr_llr_srai(int16_t *llr, uint32_t n, int shift)
{
  uint32_t i = 0;
  for (; i + 8 <= n; i += 8)
    simde_mm_storeu_si128((simde__m128i *)&llr[i], simde_mm_srai_epi16(simde_mm_loadu_si128((simde__m128i *)&llr[i]), shift));
  for (; i < n; i++)
    llr[i] >>= shift;
}

static void nr_ml_llr_shift(int16_t *llr_layer0, int16_t *llr_layer1, uint32_t nb_re, int shift)
{
  const uint32_t n = 2 * nb_re; // QPSK: 2 LLRs per RE
  uint32_t i = 0;
  for (; i + 8 <= n; i += 8) {
    simde__m128i *l0 = (simde__m128i *)&llr_layer0[i];
    simde__m128i *l1 = (simde__m128i *)&llr_layer1[i];
    simde_mm_storeu_si128(l0, simde_mm_srai_epi16(simde_mm_loadu_si128(l0), shift));
    simde_mm_storeu_si128(l1, simde_mm_srai_epi16(simde_mm_loadu_si128(l1), shift));
  }
  for (; i < n; i++) {
    llr_layer0[i] >>= shift;
    llr_layer1[i] >>= shift;
  }
}

// ============================================================================
// References for the L-best / reduced-search soft-output MIMO detectors below
// (2-layer kernels and the >2-layer hybrid). These are "partial marginalization"
// style detectors: fully (max-log) enumerate a SUBSET of layers and treat the
// remaining layers by a linear (ZF / Schur-complement) estimate.
//   [PM]    E. G. Larsson, J. Jalden, "Fixed-Complexity Soft MIMO Detection via
//           Partial Marginalization," IEEE Trans. Signal Process., 56(8):3397-3407,
//           Aug. 2008. doi:10.1109/TSP.2008.925260
//   [PM-HO] D. Persson, E. G. Larsson, "Partial Marginalization Soft MIMO Detection
//           with Higher-Order Constellations," IEEE Trans. Signal Process.,
//           59(1):453-458, Jan. 2011. doi:10.1109/TSP.2010.2068293
//   [SUMIS] M. Cirkovic, E. G. Larsson, "SUMIS: Near-Optimal Soft-In Soft-Out MIMO
//           Detection with Low and Fixed Complexity," IEEE Trans. Signal Process.,
//           2014.
//   [BCH]   D. W. Waters, J. R. Barry, "The Chase Family of Detection Algorithms for
//           MIMO Channels," IEEE Trans. Signal Process., 56(2):739-747, Feb. 2008.
//           doi:10.1109/TSP.2007.911315
//   [LSD]   B. M. Hochwald, S. ten Brink, "Achieving Near-Capacity on a Multiple-
//           Antenna Channel," IEEE Trans. Commun., 51(3):389-399, Mar. 2003.
//           doi:10.1109/TCOMM.2003.809789
//   [VB]    P. W. Wolniansky, G. J. Foschini, G. D. Golden, R. A. Valenzuela,
//           "V-BLAST: ...," Proc. URSI ISSSE, 1998.  (ordered SIC / layer ordering)
// NOTE: citations gathered automatically; DOIs/pages to be re-verified. Two elements
// here appear under-documented vs. the above: (i) selecting which layers to enumerate
// vs. linearize by per-RE target/interferer ORTHOGONALITY |rho_ij|^2/(rho_ii rho_jj)
// rather than SNR-ordering ([PM]/[SUMIS] order by SNR); (ii) coded (LDPC) BLER
// evaluation on 3GPP TDL/CDL channels (the literature is mostly uncoded BER, i.i.d.).
// ============================================================================

// ============================================================================
// L-best (reduced-search) reference kernel for 2-layer 64QAM max-log LLR.
//
// PHASE 1 reference: floating-point scalar, correctness over speed. See
// openair1/PHY/nr_phy_common/src/mimo_llr_continuous_approx.md §9 for the plan.
//
// Pipeline (per RE, one target layer):
//   1. inline unbiased MMSE seed  x_hat1 = ((P1+l) z1 - rho z2) / (P0 (P1+l) - |rho|^2)  (l = 0: ZF)
//   2. candidate set C1 = the L 64QAM points nearest x_hat1
//   3. for each candidate, the nuisance layer is the exact conditional slice
//      x2*(x1) = Q_S( (z2 - conj(rho)*x1) / P1 )   (O(1), == conditional ML)
//   4. exact max-log metric over C1, per-bit LLR = max_{bit=0} - max_{bit=1}
//   L == 64 evaluates the whole constellation => exact max-log == the reference
//   the SIMD nr_qam64_llr_2layer approximates (validation anchor).
//
// Input buffers mirror nr_qam64_llr_2layer (same scale, drop-in):
//   stream0_in = z1 = H0^H y (desired MRC)     stream1_in = z2 (nuisance MRC)
//   ch_mag     = ||h0||^2 * (4/sqrt(42))        ch_mag_i  = ||h1||^2 * (4/sqrt(42))
//   rho01      = rho = h0^H h1                   (so rho21 = conj(rho))
// Output per RE: { y0r,y1r,y2r, y0i,y1i,y2i } (3 I-bits then 3 Q-bits), same
// order/scale/sign (positive LLR = bit 0) as nr_qam64_llr_2layer.
//
// The metric is computed in Re{x1_n* z1} units (x1_n = normalized constellation
// point), which is exactly the scale of the existing kernel's bit metric, so the
// LLR output needs no rescale (NR_LBEST_LLR_SCALE == 1.0). Energy terms use the
// true 0.5*P*|x|^2 max-log coefficient.
// ============================================================================
#define NR_LBEST_SQRT42 6.48074069840786f // sqrt(42)
#define NR_LBEST_NA 0.15430334996209f // 1/sqrt(42), unit-energy 64QAM step
#define NR_LBEST_LLR_SCALE 1.0f // matches nr_qam64_llr_2layer metric scale
#define NR_LBEST_LLR_SAT 8192.0f // fallback magnitude when a bit-subset is empty

// nearest odd level in {-7,-5,-3,-1,1,3,5,7} to v (the 8-PAM slicer)
static inline int nr_lbest_slice_pam8(float v)
{
  static const int levels[8] = {-7, -5, -3, -1, 1, 3, 5, 7};
  int best = levels[0];
  float bestd = (v - levels[0]) * (v - levels[0]);
  for (int k = 1; k < 8; k++) {
    float d = (v - levels[k]) * (v - levels[k]);
    if (d < bestd) {
      bestd = d;
      best = levels[k];
    }
  }
  return best;
}

// 64QAM Gray bits for one axis level (per nr_gen_mod_table.c):
//   bit0 = sign (level<0),  bit1 = |level|>4,  bit2 = (|level|==1 || |level|==7)
static inline void nr_lbest_axis_bits(int level, int *b0, int *b1, int *b2)
{
  int a = level < 0 ? -level : level;
  *b0 = level < 0 ? 1 : 0;
  *b1 = a > 4 ? 1 : 0;
  *b2 = (a == 1 || a == 7) ? 1 : 0;
}

// Graded per-axis PAM-8 LLR for the target layer (64QAM analogue of nr_lbest_pam16_axis_llr):
// soft seed estimate e (level units), gain g = 0.5*Peff/42 where Peff = det/P1 = P0 - |rho|^2/P1 is
// the post-ZF (Schur complement) energy of the target layer -- the reliability of the ZF seed. Using
// the matched-filter P0 instead overstates it by P0*P1/det, which is large on ill-conditioned 2x2
// channels (2 RX) and makes the fallback as overconfident as the hard value it replaces. llr[b] = g*[(l1*-e)^2 - (l0*-e)^2] with
// lX* the level nearest e whose axis bit b is X. Replaces the hard +-LLR_SAT for bits a reduced
// candidate set does not span (b0/b1 for a 3x3 window): the hard value is overconfident and,
// with 2 RX antennas, the ~1% wrong-sign bits it produces break LDPC (best-fit scale 3-7 against the float reference).
static inline void nr_lbest_pam8_axis_llr(float e, float g, float *llr)
{
  static const int levels[8] = {-7, -5, -3, -1, 1, 3, 5, 7};
  float d0[3] = {1e30f, 1e30f, 1e30f}, d1[3] = {1e30f, 1e30f, 1e30f};
  for (int k = 0; k < 8; k++) {
    const float d = (levels[k] - e) * (levels[k] - e);
    int bb[3];
    nr_lbest_axis_bits(levels[k], &bb[0], &bb[1], &bb[2]);
    for (int b = 0; b < 3; b++) {
      if (bb[b] == 0) {
        if (d < d0[b])
          d0[b] = d;
      } else {
        if (d < d1[b])
          d1[b] = d;
      }
    }
  }
  for (int b = 0; b < 3; b++)
    llr[b] = g * (d1[b] - d0[b]);
}

// One target layer of 2-layer 64QAM L-best LLR (scalar float reference).
//   seed_lambda: 0.0f = ZF seed, = noise_var (Pp units) = unbiased MMSE seed
//   L:           candidate-set size (1..64); 64 == full search == max-log reference
static void nr_qam64_llr_2layer_lbest_layer(const c16_t *stream0_in,
                                            const c16_t *stream1_in,
                                            const c16_t *ch_mag,
                                            const c16_t *ch_mag_i,
                                            int16_t *stream0_out,
                                            const c16_t *rho01,
                                            uint32_t length,
                                            int L,
                                            float seed_lambda)
{
  if (L < 1)
    L = 1;
  if (L > 64)
    L = 64;
  static const int levels[8] = {-7, -5, -3, -1, 1, 3, 5, 7};

  for (uint32_t re = 0; re < length; re++) {
    const float z1r = stream0_in[re].r, z1i = stream0_in[re].i;
    const float z2r = stream1_in[re].r, z2i = stream1_in[re].i;
    const float rr = rho01[re].r, ri = rho01[re].i; // rho = h0^H h1
    // recover raw channel powers ||h||^2 from the QAM64_n1-scaled magnitudes
    const float P0 = (float)ch_mag[re].r * (NR_LBEST_SQRT42 / 4.0f);
    const float P1 = (float)ch_mag_i[re].r * (NR_LBEST_SQRT42 / 4.0f);

    // ---- 1. inline unbiased MMSE seed (l = 0: ZF): x_hat1 = ((P1+l) z1 - rho z2) / (P0 (P1+l) - |rho|^2) ----
    const float l = seed_lambda + 0.5f * NR_2LAYER_CSI_EPS * (P0 + P1);
    const float det = P0 * (P1 + l) - (rr * rr + ri * ri);
    const float invdet = det != 0.0f ? 1.0f / det : 0.0f;
    // rho * z2 (complex)
    const float rz2r = rr * z2r - ri * z2i;
    const float rz2i = rr * z2i + ri * z2r;
    const float xh1r = ((P1 + l) * z1r - rz2r) * invdet; // ~ I-level / sqrt(42)
    const float xh1i = ((P1 + l) * z1i - rz2i) * invdet;
    const float estI = xh1r * NR_LBEST_SQRT42; // soft I level estimate (~ +-1..7)
    const float estQ = xh1i * NR_LBEST_SQRT42;

    // graded fallback LLRs for bits a reduced candidate set may not span (the coarse/MSB bits)
    float axisI[3], axisQ[3];
    const float Peff = (P1 + l) > 0.0f ? det / (P1 + l) : 0.0f; // post-ZF/MMSE energy (Schur complement)
    const float glin = 0.5f * Peff / 42.0f * NR_LBEST_LLR_SCALE;
    nr_lbest_pam8_axis_llr(estI, glin, axisI);
    nr_lbest_pam8_axis_llr(estQ, glin, axisQ);

    // ---- 2. candidate set C1 = L nearest constellation points to x_hat1 ----
    // (reference: rank all 64 by Euclidean distance; production = per-axis slice)
    int candI[64], candQ[64];
    float cand_d[64];
    int nc = 0;
    for (int qi = 0; qi < 8; qi++) {
      for (int ii = 0; ii < 8; ii++) {
        float dI = estI - levels[ii];
        float dQ = estQ - levels[qi];
        candI[nc] = levels[ii];
        candQ[nc] = levels[qi];
        cand_d[nc] = dI * dI + dQ * dQ;
        nc++;
      }
    }
    // partial selection of the L smallest distances to the front
    for (int a = 0; a < L; a++) {
      int m = a;
      for (int b = a + 1; b < 64; b++)
        if (cand_d[b] < cand_d[m])
          m = b;
      if (m != a) {
        float td = cand_d[a];
        cand_d[a] = cand_d[m];
        cand_d[m] = td;
        int ti = candI[a];
        candI[a] = candI[m];
        candI[m] = ti;
        int tq = candQ[a];
        candQ[a] = candQ[m];
        candQ[m] = tq;
      }
    }

    // ---- 3+4. metric over candidates, per-bit max-log reduction ----
    float max0[6] = {-1e30f, -1e30f, -1e30f, -1e30f, -1e30f, -1e30f};
    float max1[6] = {-1e30f, -1e30f, -1e30f, -1e30f, -1e30f, -1e30f};

    for (int c = 0; c < L; c++) {
      const int I1 = candI[c], Q1 = candQ[c];
      const float x1r = I1 * NR_LBEST_NA, x1i = Q1 * NR_LBEST_NA; // normalized x1

      // desired correlation Re{x1_n* z1} and energy 0.5 P0 |x1_n|^2
      float metric = (x1r * z1r + x1i * z1i) - 0.5f * P0 * (x1r * x1r + x1i * x1i);

      // conditional ML nuisance: x2* = Q_S( (z2 - conj(rho) x1_n) / P1 )
      // conj(rho)*x1_n = (rr - j ri)(x1r + j x1i)
      const float cr = rr * x1r + ri * x1i; // Re{conj(rho) x1_n}
      const float ci = rr * x1i - ri * x1r; // Im{conj(rho) x1_n}
      const float invP1 = P1 != 0.0f ? 1.0f / P1 : 0.0f;
      const float x2optr = (z2r - cr) * invP1; // ~ I2-level / sqrt(42)
      const float x2opti = (z2i - ci) * invP1;
      const int I2 = nr_lbest_slice_pam8(x2optr * NR_LBEST_SQRT42);
      const int Q2 = nr_lbest_slice_pam8(x2opti * NR_LBEST_SQRT42);
      const float x2r = I2 * NR_LBEST_NA, x2i = Q2 * NR_LBEST_NA;

      // add nuisance correlation - energy - cross term
      metric += (x2r * z2r + x2i * z2i) - 0.5f * P1 * (x2r * x2r + x2i * x2i);
      // cross = Re{rho * conj(x1_n) * x2_n}
      const float cxr = x1r * x2r + x1i * x2i; // Re{conj(x1_n) x2_n}
      const float cxi = x1r * x2i - x1i * x2r; // Im{conj(x1_n) x2_n}
      metric -= (rr * cxr - ri * cxi);

      // bit labels of this candidate. OAI 64QAM LLR layout interleaves I/Q per
      // magnitude level: {I0,Q0,I1,Q1,I2,Q2} (matches production SIMD
      // nr_qam64_llr_2layer output order), NOT grouped {I0,I1,I2,Q0,Q1,Q2}.
      int bI0, bI1, bI2, bQ0, bQ1, bQ2;
      nr_lbest_axis_bits(I1, &bI0, &bI1, &bI2);
      nr_lbest_axis_bits(Q1, &bQ0, &bQ1, &bQ2);
      const int bit[6] = {bI0, bQ0, bI1, bQ1, bI2, bQ2};
      for (int p = 0; p < 6; p++) {
        if (bit[p] == 0) {
          if (metric > max0[p])
            max0[p] = metric;
        } else {
          if (metric > max1[p])
            max1[p] = metric;
        }
      }
    }

    // emit LLR = max_{bit=0} - max_{bit=1} (positive => bit 0). Bit order {I0,Q0,I1,Q1,I2,Q2}:
    // even p = I-axis, odd p = Q-axis, axis bit = p/2.
    for (int p = 0; p < 6; p++) {
      float llr;
      if (max0[p] > -1e29f && max1[p] > -1e29f)
        llr = (max0[p] - max1[p]) * NR_LBEST_LLR_SCALE; // spanned: ML LLR
      else
        llr = (p & 1) ? axisQ[p >> 1] : axisI[p >> 1]; // unspanned: graded linear (seed) LLR
      if (llr > 32767.0f)
        llr = 32767.0f;
      if (llr < -32768.0f)
        llr = -32768.0f;
      *stream0_out++ = (int16_t)llr;
    }
  }
}

// ============================================================================
// L-best 2-layer float reference kernels (nr_qam{64,256,16}_llr_2layer_lbest) —
// THE ALGORITHMIC CONTRACT for every per-arch SIMD port (AVX2 / AVX-512 / NEON /
// RISC-V RVV). These double-precision kernels define the exact LLRs; an arch
// kernel is "correct" iff it matches this reference AT HEAD, verified by the
// test_llr_2layer fidelity test (best-fit scale ~1.0, residual ~0, low sign
// disagreement). Port and optimize freely per arch — that check is
// the contract, so no arch kernel needs to mirror another's optimizations.
// NB (64QAM and 256QAM): the graded-MSB fallback is part of this contract — an unspanned
// bit uses the graded per-axis seed LLR (nr_lbest_pam{8,16}_axis_llr), NOT the hard
// +-LLR_SAT. A port still on the old hard fallback shows fitScale ~9 / residFrac
// ~0.5 and loses the ML gain (distorted MSBs; at 64QAM with 2 RX it falls to MMSE level).
// Re-diff against HEAD.
// ============================================================================
//
// Drop-in float reference for nr_qam64_llr_2layer (target layer 0): reduced
// "L-best" search seeded from the linear (ZF/MMSE) estimate. L==64 reproduces
// the full max-log search; L==8 matches it in BLER at a fraction of the cost
// (validated via nr_dlsim -E, 2-layer 64QAM). Scalar float reference pending a
// SIMD port before it can replace the production kernel.
void nr_qam64_llr_2layer_lbest(c16_t *stream0_in,
                               c16_t *stream1_in,
                               c16_t *ch_mag,
                               c16_t *ch_mag_i,
                               int16_t *stream0_out,
                               c16_t *rho01,
                               uint32_t length,
                               int L,
                               float seed_lambda)
{
  nr_qam64_llr_2layer_lbest_layer(stream0_in, stream1_in, ch_mag, ch_mag_i, stream0_out, rho01, length, L, seed_lambda);
}

// ============================================================================
// Float reference L-best kernel for 2-layer 256QAM (one target layer). Analysis
// vehicle: L==256 reproduces the full 256-point ML search (no SIMD full-search
// 256QAM kernel exists); smaller L is the reduced search. Same algorithm/scaling
// as the 64QAM reference, with PAM-16 levels, 1/sqrt(170) normalization, 8 bits.
// ============================================================================
#define NR_LBEST_SQRT170 13.03840481040530f // sqrt(170)
#define NR_LBEST_NA256 0.07669649888473f // 1/sqrt(170), unit-energy 256QAM step

// nearest 256QAM PAM-16 level to v (in level units), O(1) round-to-nearest-odd.
// = 2*floor(v/2)+1, clamped to [-15,15]. The +16 offset makes the argument
// non-negative so (int) truncation equals floor (no <math.h> dependency).
static inline int nr_lbest_slice_pam16(float v)
{
  int o = 2 * (int)((v + 16.0f) * 0.5f) - 15;
  if (o < -15)
    o = -15;
  else if (o > 15)
    o = 15;
  return o;
}

// 256QAM Gray bits for one axis level (per nr_gen_mod_table.c 256QAM map):
//   b0 = sign(level<0); m=|level|: b1=(m>8), b2=(|m-8|>4), b3=(||m-8|-4|>2)
static inline void nr_lbest_axis_bits256(int level, int *b0, int *b1, int *b2, int *b3)
{
  const int m = level < 0 ? -level : level;
  int m2 = m - 8;
  if (m2 < 0)
    m2 = -m2;
  int m3 = m2 - 4;
  if (m3 < 0)
    m3 = -m3;
  *b0 = level < 0 ? 1 : 0;
  *b1 = m > 8 ? 1 : 0;
  *b2 = m2 > 4 ? 1 : 0;
  *b3 = m3 > 2 ? 1 : 0;
}

// Graded per-axis PAM-16 LLR for the target layer, from the soft seed estimate e (level units)
// and gain g = 0.5*Peff/170, Peff = det/P1 the post-ZF energy (see nr_lbest_pam8_axis_llr). The target metric m(l) =
// -0.5*P0/170*(l-e)^2 + const is concave with vertex ~= e, so max over a bit-subset is at the level nearest e with that bit. Fills
// llr[b] = m(l0*)-m(l1*) = g*[(l1*-e)^2 - (l0*-e)^2] for axis bits b0..b3. This is the graded replacement for the hard +-LLR_SAT
// fallback used when a reduced candidate set does not span a bit (the coarse/MSB bits a local search window cannot reach) -> keeps
// reduced-search speed with correct MSB soft output. In the same metric units as the ML search, so spanned/unspanned bits are
// mutually consistent.
static inline void nr_lbest_pam16_axis_llr(float e, float g, float *llr)
{
  static const int levels[16] = {-15, -13, -11, -9, -7, -5, -3, -1, 1, 3, 5, 7, 9, 11, 13, 15};
  float d0[4], d1[4];
  for (int b = 0; b < 4; b++) {
    d0[b] = 1e30f;
    d1[b] = 1e30f;
  }
  for (int k = 0; k < 16; k++) {
    const float d = (levels[k] - e) * (levels[k] - e);
    int bb[4];
    nr_lbest_axis_bits256(levels[k], &bb[0], &bb[1], &bb[2], &bb[3]);
    for (int b = 0; b < 4; b++) {
      if (bb[b] == 0) {
        if (d < d0[b])
          d0[b] = d;
      } else {
        if (d < d1[b])
          d1[b] = d;
      }
    }
  }
  for (int b = 0; b < 4; b++)
    llr[b] = g * (d1[b] - d0[b]);
}

// candidate (constellation point + squared distance to the seed) for the L-nearest sort
// (members iL/qL, not I/Q: <complex.h> defines I as the imaginary unit)
struct nr_lbest_cand {
  float d;
  int16_t iL, qL;
};
static int nr_lbest_cand_cmp(const void *a, const void *b)
{
  const float da = ((const struct nr_lbest_cand *)a)->d, db = ((const struct nr_lbest_cand *)b)->d;
  return (da > db) - (da < db);
}

void nr_qam256_llr_2layer_lbest(c16_t *stream0_in,
                                c16_t *stream1_in,
                                c16_t *ch_mag,
                                c16_t *ch_mag_i,
                                int16_t *stream0_out,
                                c16_t *rho01,
                                uint32_t length,
                                int L,
                                float seed_lambda)
{
  if (L < 1)
    L = 1;
  if (L > 256)
    L = 256;
  static const int levels[16] = {-15, -13, -11, -9, -7, -5, -3, -1, 1, 3, 5, 7, 9, 11, 13, 15};

  for (uint32_t re = 0; re < length; re++) {
    const float z1r = stream0_in[re].r, z1i = stream0_in[re].i;
    const float z2r = stream1_in[re].r, z2i = stream1_in[re].i;
    const float rr = rho01[re].r, ri = rho01[re].i; // rho = h0^H h1
    // recover ||h||^2 from the QAM256_n1 (= 8/sqrt(170)) scaled magnitudes
    const float P0 = (float)ch_mag[re].r * (NR_LBEST_SQRT170 / 8.0f);
    const float P1 = (float)ch_mag_i[re].r * (NR_LBEST_SQRT170 / 8.0f);

    // ---- unbiased MMSE seed (l = 0: ZF): x_hat1 = ((P1+l) z1 - rho z2) / (P0 (P1+l) - |rho|^2) ----
    const float l = seed_lambda + 0.5f * NR_2LAYER_CSI_EPS * (P0 + P1);
    const float det = P0 * (P1 + l) - (rr * rr + ri * ri);
    const float invdet = det != 0.0f ? 1.0f / det : 0.0f;
    const float rz2r = rr * z2r - ri * z2i;
    const float rz2i = rr * z2i + ri * z2r;
    const float estI = ((P1 + l) * z1r - rz2r) * invdet * NR_LBEST_SQRT170; // ~ +-1..15
    const float estQ = ((P1 + l) * z1i - rz2i) * invdet * NR_LBEST_SQRT170;

    // graded fallback LLRs for bits a reduced candidate set may not span (the coarse/MSB bits)
    float axisI[4], axisQ[4];
    const float Peff = (P1 + l) > 0.0f ? det / (P1 + l) : 0.0f; // post-ZF/MMSE energy (Schur complement)
    const float glin = 0.5f * Peff / 170.0f * NR_LBEST_LLR_SCALE;
    nr_lbest_pam16_axis_llr(estI, glin, axisI);
    nr_lbest_pam16_axis_llr(estQ, glin, axisQ);

    // ---- candidate set C1 = L nearest of the 256 constellation points ----
    // O(256 log 256) sort by distance, take the first L (L==256 == full ML, no sort needed).
    struct nr_lbest_cand cand[256];
    int nc = 0;
    for (int qi = 0; qi < 16; qi++) {
      for (int ii = 0; ii < 16; ii++) {
        const float dI = estI - levels[ii];
        const float dQ = estQ - levels[qi];
        cand[nc].d = dI * dI + dQ * dQ;
        cand[nc].iL = (int16_t)levels[ii];
        cand[nc].qL = (int16_t)levels[qi];
        nc++;
      }
    }
    if (L < 256)
      qsort(cand, 256, sizeof(cand[0]), nr_lbest_cand_cmp);

    // ---- metric over candidates, per-bit max-log reduction (8 bits) ----
    float max0[8], max1[8];
    for (int p = 0; p < 8; p++) {
      max0[p] = -1e30f;
      max1[p] = -1e30f;
    }

    for (int c = 0; c < L; c++) {
      const int I1 = cand[c].iL, Q1 = cand[c].qL;
      const float x1r = I1 * NR_LBEST_NA256, x1i = Q1 * NR_LBEST_NA256;
      float metric = (x1r * z1r + x1i * z1i) - 0.5f * P0 * (x1r * x1r + x1i * x1i);

      // conditional ML nuisance x2* = Q_S((z2 - conj(rho) x1)/P1)
      const float cr = rr * x1r + ri * x1i;
      const float ci = rr * x1i - ri * x1r;
      const float invP1 = P1 != 0.0f ? 1.0f / P1 : 0.0f;
      const int I2 = nr_lbest_slice_pam16((z2r - cr) * invP1 * NR_LBEST_SQRT170);
      const int Q2 = nr_lbest_slice_pam16((z2i - ci) * invP1 * NR_LBEST_SQRT170);
      const float x2r = I2 * NR_LBEST_NA256, x2i = Q2 * NR_LBEST_NA256;

      metric += (x2r * z2r + x2i * z2i) - 0.5f * P1 * (x2r * x2r + x2i * x2i);
      const float cxr = x1r * x2r + x1i * x2i;
      const float cxi = x1r * x2i - x1i * x2r;
      metric -= (rr * cxr - ri * cxi);

      // interleaved bit order {I0,Q0,I1,Q1,I2,Q2,I3,Q3}
      int bI0, bI1, bI2, bI3, bQ0, bQ1, bQ2, bQ3;
      nr_lbest_axis_bits256(I1, &bI0, &bI1, &bI2, &bI3);
      nr_lbest_axis_bits256(Q1, &bQ0, &bQ1, &bQ2, &bQ3);
      const int bit[8] = {bI0, bQ0, bI1, bQ1, bI2, bQ2, bI3, bQ3};
      for (int p = 0; p < 8; p++) {
        if (bit[p] == 0) {
          if (metric > max0[p])
            max0[p] = metric;
        } else {
          if (metric > max1[p])
            max1[p] = metric;
        }
      }
    }

    for (int p = 0; p < 8; p++) {
      float llr;
      // bit order {I0,Q0,I1,Q1,I2,Q2,I3,Q3}: even p = I-axis, odd p = Q-axis, axis bit = p/2
      if (max0[p] > -1e29f && max1[p] > -1e29f)
        llr = (max0[p] - max1[p]) * NR_LBEST_LLR_SCALE; // spanned: ML LLR
      else
        llr = (p & 1) ? axisQ[p >> 1] : axisI[p >> 1]; // unspanned: graded linear (seed) LLR
      if (llr > 32767.0f)
        llr = 32767.0f;
      if (llr < -32768.0f)
        llr = -32768.0f;
      *stream0_out++ = (int16_t)llr;
    }
  }
}

// ============================================================================
// Float reference L-best kernel for 2-layer 16QAM (one target layer). Mainly a
// BUILDING BLOCK for the >2-layer hybrid (where 16QAM won't be done by exhaustive
// search): the deflated 2-layer sub-problem can be any modulation. L==16 == full
// ML. PAM-4 levels, 1/sqrt(10) norm, 4 bits {I0,Q0,I1,Q1}.
// ============================================================================
#define NR_LBEST_SQRT10 3.16227766016838f // sqrt(10)
#define NR_LBEST_NA16 0.31622776601684f // 1/sqrt(10), unit-energy 16QAM step

// nearest 16QAM PAM-4 level to v (level units), O(1) round-to-nearest-odd in [-3,3]
static inline int nr_lbest_slice_pam4(float v)
{
  int o = 2 * (int)((v + 4.0f) * 0.5f) - 3;
  if (o < -3)
    o = -3;
  else if (o > 3)
    o = 3;
  return o;
}

// 16QAM Gray bits for one axis level: b0 = sign(level<0), b1 = (|level|>2)
static inline void nr_lbest_axis_bits16(int level, int *b0, int *b1)
{
  *b0 = level < 0 ? 1 : 0;
  *b1 = (level < 0 ? -level : level) > 2 ? 1 : 0;
}

void nr_qam16_llr_2layer_lbest(c16_t *stream0_in,
                               c16_t *stream1_in,
                               c16_t *ch_mag,
                               c16_t *ch_mag_i,
                               int16_t *stream0_out,
                               c16_t *rho01,
                               uint32_t length,
                               int L,
                               float seed_lambda)
{
  if (L < 1)
    L = 1;
  if (L > 16)
    L = 16;
  static const int levels[4] = {-3, -1, 1, 3};

  for (uint32_t re = 0; re < length; re++) {
    const float z1r = stream0_in[re].r, z1i = stream0_in[re].i;
    const float z2r = stream1_in[re].r, z2i = stream1_in[re].i;
    const float rr = rho01[re].r, ri = rho01[re].i; // rho = h0^H h1
    // recover ||h||^2 from the QAM16_n1 (= 2/sqrt(10)) scaled magnitudes
    const float P0 = (float)ch_mag[re].r * (NR_LBEST_SQRT10 / 2.0f);
    const float P1 = (float)ch_mag_i[re].r * (NR_LBEST_SQRT10 / 2.0f);

    // ---- unbiased MMSE seed (l = 0: ZF): x_hat1 = ((P1+l) z1 - rho z2) / (P0 (P1+l) - |rho|^2) ----
    const float l = seed_lambda + 0.5f * NR_2LAYER_CSI_EPS * (P0 + P1);
    const float det = P0 * (P1 + l) - (rr * rr + ri * ri);
    const float invdet = det != 0.0f ? 1.0f / det : 0.0f;
    const float rz2r = rr * z2r - ri * z2i;
    const float rz2i = rr * z2i + ri * z2r;
    const float estI = ((P1 + l) * z1r - rz2r) * invdet * NR_LBEST_SQRT10; // ~ +-1,3
    const float estQ = ((P1 + l) * z1i - rz2i) * invdet * NR_LBEST_SQRT10;

    // ---- candidate set = L nearest of the 16 points (sort, take first L) ----
    struct nr_lbest_cand cand[16];
    int nc = 0;
    for (int qi = 0; qi < 4; qi++) {
      for (int ii = 0; ii < 4; ii++) {
        const float dI = estI - levels[ii];
        const float dQ = estQ - levels[qi];
        cand[nc].d = dI * dI + dQ * dQ;
        cand[nc].iL = (int16_t)levels[ii];
        cand[nc].qL = (int16_t)levels[qi];
        nc++;
      }
    }
    if (L < 16)
      qsort(cand, 16, sizeof(cand[0]), nr_lbest_cand_cmp);

    // ---- metric over candidates, per-bit max-log reduction (4 bits) ----
    float max0[4], max1[4];
    for (int p = 0; p < 4; p++) {
      max0[p] = -1e30f;
      max1[p] = -1e30f;
    }

    for (int c = 0; c < L; c++) {
      const int I1 = cand[c].iL, Q1 = cand[c].qL;
      const float x1r = I1 * NR_LBEST_NA16, x1i = Q1 * NR_LBEST_NA16;
      float metric = (x1r * z1r + x1i * z1i) - 0.5f * P0 * (x1r * x1r + x1i * x1i);

      const float cr = rr * x1r + ri * x1i;
      const float ci = rr * x1i - ri * x1r;
      const float invP1 = P1 != 0.0f ? 1.0f / P1 : 0.0f;
      const int I2 = nr_lbest_slice_pam4((z2r - cr) * invP1 * NR_LBEST_SQRT10);
      const int Q2 = nr_lbest_slice_pam4((z2i - ci) * invP1 * NR_LBEST_SQRT10);
      const float x2r = I2 * NR_LBEST_NA16, x2i = Q2 * NR_LBEST_NA16;

      metric += (x2r * z2r + x2i * z2i) - 0.5f * P1 * (x2r * x2r + x2i * x2i);
      const float cxr = x1r * x2r + x1i * x2i;
      const float cxi = x1r * x2i - x1i * x2r;
      metric -= (rr * cxr - ri * cxi);

      // interleaved bit order {I0,Q0,I1,Q1}
      int bI0, bI1, bQ0, bQ1;
      nr_lbest_axis_bits16(I1, &bI0, &bI1);
      nr_lbest_axis_bits16(Q1, &bQ0, &bQ1);
      const int bit[4] = {bI0, bQ0, bI1, bQ1};
      for (int p = 0; p < 4; p++) {
        if (bit[p] == 0) {
          if (metric > max0[p])
            max0[p] = metric;
        } else {
          if (metric > max1[p])
            max1[p] = metric;
        }
      }
    }

    for (int p = 0; p < 4; p++) {
      float llr;
      if (max0[p] <= -1e29f)
        llr = -NR_LBEST_LLR_SAT;
      else if (max1[p] <= -1e29f)
        llr = NR_LBEST_LLR_SAT;
      else
        llr = (max0[p] - max1[p]) * NR_LBEST_LLR_SCALE;
      if (llr > 32767.0f)
        llr = 32767.0f;
      if (llr < -32768.0f)
        llr = -32768.0f;
      *stream0_out++ = (int16_t)llr;
    }
  }
}

// ============================================================================
// Generic float L-best machinery (any square QAM) for the >2-layer hybrid.
// kbits = Qm/2 (2/3/4 -> 16/64/256QAM); per-axis PAM-2^kbits, levels odd in
// [-(2^kbits-1), 2^kbits-1]. sqrtN = sqrt(norm), norm = 2(4^kbits-1)/3;
// rf = sqrtN / 2^(kbits-1) recovers ||h||^2 from the n1-scaled ch_mag.
// ============================================================================
// Indexed by kbits = Qm/2, for QPSK/16/64/256QAM (kbits 1/2/3/4). Index 0 (BPSK) unused.
// sqrtN = sqrt(2*(M-1)/3), M = 4^kbits (per-axis level normalisation); RF = 2*sqrt(2*(M-1)/(3*M)).
static const double NR_LBEST_SQRTN[5] = {0, 1.41421356237310, 3.16227766016838, 6.48074069840786, 13.03840481040530};
static const double NR_LBEST_RF[5] = {0, 1.41421356237310, 1.58113883008419, 1.62018517460196, 1.62980060130066};

// nearest PAM-2^kbits level to v (level units), O(1) round-to-nearest-odd, clamped.
static inline int nr_lbest_slice_gen(double v, int kbits)
{
  const int nlev = 1 << kbits, maxlev = nlev - 1;
  int o = 2 * (int)((v + nlev) * 0.5) - maxlev;
  if (o < -maxlev)
    o = -maxlev;
  else if (o > maxlev)
    o = maxlev;
  return o;
}

// Gray bits for one axis level: b[0]=sign, then nested b[i]=( |..| > 2^(kbits-1-i) ).
static inline void nr_lbest_axis_bits_gen(int level, int kbits, int *b)
{
  int v = level < 0 ? -level : level, t = 1 << (kbits - 1);
  b[0] = level < 0 ? 1 : 0;
  for (int i = 1; i < kbits; i++) {
    b[i] = v > t ? 1 : 0;
    v = v - t < 0 ? t - v : v - t;
    t >>= 1;
  }
}

// Per-RE 2-layer conditional-slice LLR for the target layer (x1), in DOUBLE.
// Inputs are recovered powers P0=||h1||^2, P1=||h2||^2 (NOT n1-scaled ch_mag),
// MF outputs z1,z2, cross rho=(rr,ri)=h1^H h2. Writes Qm=2*kbits int16 LLRs.
static void nr_lbest_2layer_re(double z1r,
                               double z1i,
                               double z2r,
                               double z2i,
                               double P0,
                               double P1,
                               double rr,
                               double ri,
                               int kbits,
                               int L,
                               double lambda,
                               int16_t *out)
{
  const int nlev = 1 << kbits, M = nlev * nlev, nbits = 2 * kbits;
  const double sqrtN = NR_LBEST_SQRTN[kbits], NA = 1.0 / sqrtN;
  if (L < 1)
    L = 1;
  if (L > M)
    L = M;

  const double det = P0 * (P1 + lambda) - (rr * rr + ri * ri); // unbiased MMSE (lambda = 0: ZF)
  const double invdet = det != 0.0 ? 1.0 / det : 0.0;
  const double estI = ((P1 + lambda) * z1r - (rr * z2r - ri * z2i)) * invdet * sqrtN;
  const double estQ = ((P1 + lambda) * z1i - (rr * z2i + ri * z2r)) * invdet * sqrtN;

  struct {
    double d;
    int iL, qL;
  } cand[256];
  int nc = 0;
  for (int qi = 0; qi < nlev; qi++) {
    const int lq = 2 * qi - (nlev - 1);
    for (int ii = 0; ii < nlev; ii++) {
      const int li = 2 * ii - (nlev - 1);
      const double dI = estI - li, dQ = estQ - lq;
      cand[nc].d = dI * dI + dQ * dQ;
      cand[nc].iL = li;
      cand[nc].qL = lq;
      nc++;
    }
  }
  if (L < M) // selection of the L smallest (M<=256, reference code)
    for (int a = 0; a < L; a++) {
      int m = a;
      for (int b = a + 1; b < M; b++)
        if (cand[b].d < cand[m].d)
          m = b;
      if (m != a) {
        __typeof__(cand[0]) tmp = cand[a];
        cand[a] = cand[m];
        cand[m] = tmp;
      }
    }

  double max0[8], max1[8];
  for (int p = 0; p < nbits; p++) {
    max0[p] = -1e30;
    max1[p] = -1e30;
  }

  for (int c = 0; c < L; c++) {
    const int I1 = cand[c].iL, Q1 = cand[c].qL;
    const double x1r = I1 * NA, x1i = Q1 * NA;
    double metric = (x1r * z1r + x1i * z1i) - 0.5 * P0 * (x1r * x1r + x1i * x1i);

    const double cr = rr * x1r + ri * x1i, ci = rr * x1i - ri * x1r;
    const double invP1 = P1 != 0.0 ? 1.0 / P1 : 0.0;
    const int I2 = nr_lbest_slice_gen((z2r - cr) * invP1 * sqrtN, kbits);
    const int Q2 = nr_lbest_slice_gen((z2i - ci) * invP1 * sqrtN, kbits);
    const double x2r = I2 * NA, x2i = Q2 * NA;
    metric += (x2r * z2r + x2i * z2i) - 0.5 * P1 * (x2r * x2r + x2i * x2i);
    metric -= (rr * (x1r * x2r + x1i * x2i) - ri * (x1r * x2i - x1i * x2r));

    int bI[4], bQ[4];
    nr_lbest_axis_bits_gen(I1, kbits, bI);
    nr_lbest_axis_bits_gen(Q1, kbits, bQ);
    for (int j = 0; j < kbits; j++) {
      const int p0 = 2 * j, p1 = 2 * j + 1; // interleaved {I0,Q0,I1,Q1,...}
      if (bI[j] == 0) {
        if (metric > max0[p0])
          max0[p0] = metric;
      } else {
        if (metric > max1[p0])
          max1[p0] = metric;
      }
      if (bQ[j] == 0) {
        if (metric > max0[p1])
          max0[p1] = metric;
      } else {
        if (metric > max1[p1])
          max1[p1] = metric;
      }
    }
  }

  for (int p = 0; p < nbits; p++) {
    double llr = (max0[p] <= -1e29)   ? -NR_LBEST_LLR_SAT
                 : (max1[p] <= -1e29) ? NR_LBEST_LLR_SAT
                                      : (max0[p] - max1[p]) * NR_LBEST_LLR_SCALE;
    if (llr > 32767.0)
      llr = 32767.0;
    if (llr < -32768.0)
      llr = -32768.0;
    out[p] = (int16_t)llr;
  }
}

// 3-layer HYBRID L-best (target layer t, nuisance n1,n2): per RE, project the
// nuisance layer most orthogonal to the target (smaller |rho|^2/||h||^2), scalar-
// Schur-deflate it, then run the 2-layer conditional-slice LLR on the deflated
// (target, kept-nuisance) pair. Inputs: per-layer MF z, n1-scaled ch_mag, and the
// three cross-Gram arrays rho_ab = h_a^H h_b. Writes Qm LLRs/RE for layer t.
// Partial-marginalization detector [PM]/[PM-HO]/[BCH] (k=1 enumerated layer); the
// per-RE orthogonality-based choice of which layer to project is our addition (the
// cited works order the enumerated subset by SNR). See reference block above.
void nr_qam_llr_3layer_hybrid(c16_t *zt,
                              c16_t *zn1,
                              c16_t *zn2,
                              c16_t *cmt,
                              c16_t *cmn1,
                              c16_t *cmn2,
                              c16_t *rho_tn1,
                              c16_t *rho_tn2,
                              c16_t *rho_n1n2,
                              int16_t *out,
                              uint32_t length,
                              int Qm,
                              int L,
                              float lambda)
{
  const int kbits = Qm / 2;
  // Qm>=2 (QPSK/16/64/256QAM, kbits 1..4). Index 0 (BPSK) unused.
  AssertFatal(kbits >= 1 && kbits <= 4, "nr_qam_llr_3layer_hybrid: unsupported Qm=%d\n", Qm);
  const double rf = NR_LBEST_RF[kbits];
  for (uint32_t re = 0; re < length; re++) {
    const double Pt = cmt[re].r * rf, Pn1 = cmn1[re].r * rf, Pn2 = cmn2[re].r * rf;
    const double t1r = rho_tn1[re].r, t1i = rho_tn1[re].i; // h_t^H h_n1
    const double t2r = rho_tn2[re].r, t2i = rho_tn2[re].i; // h_t^H h_n2
    const double n12r = rho_n1n2[re].r, n12i = rho_n1n2[re].i; // h_n1^H h_n2

    // keep the more-aligned nuisance discrete, project the other (more orthogonal)
    const double p1 = (t1r * t1r + t1i * t1i) / Pn1;
    const double p2 = (t2r * t2r + t2i * t2i) / Pn2;
    double Pc, Pd, zcr, zci, zdr, zdi, tcr, tci, tdr, tdi, dcr, dci;
    if (p1 >= p2) { // keep n1 discrete, project n2
      Pc = Pn2;
      Pd = Pn1;
      zcr = zn2[re].r;
      zci = zn2[re].i;
      zdr = zn1[re].r;
      zdi = zn1[re].i;
      tcr = t2r;
      tci = t2i;
      tdr = t1r;
      tdi = t1i;
      dcr = n12r;
      dci = n12i; // rho_dc = h_n1^H h_n2
    } else { // keep n2 discrete, project n1
      Pc = Pn1;
      Pd = Pn2;
      zcr = zn1[re].r;
      zci = zn1[re].i;
      zdr = zn2[re].r;
      zdi = zn2[re].i;
      tcr = t1r;
      tci = t1i;
      tdr = t2r;
      tdi = t2i;
      dcr = n12r;
      dci = -n12i; // rho_dc = h_n2^H h_n1 = conj
    }
    const double invPc = Pc != 0.0 ? 1.0 / Pc : 0.0;
    const double Pt2 = Pt - (tcr * tcr + tci * tci) * invPc;
    const double Pd2 = Pd - (dcr * dcr + dci * dci) * invPc;
    const double rtdr = tdr - (tcr * dcr + tci * dci) * invPc; // rho_td - rho_tc conj(rho_dc)/Pc
    const double rtdi = tdi - (tci * dcr - tcr * dci) * invPc;
    const double ztr = zt[re].r - (tcr * zcr - tci * zci) * invPc; // z_t - rho_tc/Pc z_c
    const double zti = zt[re].i - (tcr * zci + tci * zcr) * invPc;
    const double zdr2 = zdr - (dcr * zcr - dci * zci) * invPc;
    const double zdi2 = zdi - (dcr * zci + dci * zcr) * invPc;

    nr_lbest_2layer_re(ztr, zti, zdr2, zdi2, Pt2, Pd2, rtdr, rtdi, kbits, L, lambda, &out[re * Qm]);
  }
}

// 3-layer FULL ML reference (target t): per RE, exact max-log over discrete (x_t,x_n1)
// with the conditional best x_n2 sliced. For BLER comparison against the hybrid.
void nr_qam_llr_3layer_ml(c16_t *zt,
                          c16_t *zn1,
                          c16_t *zn2,
                          c16_t *cmt,
                          c16_t *cmn1,
                          c16_t *cmn2,
                          c16_t *rho_tn1,
                          c16_t *rho_tn2,
                          c16_t *rho_n1n2,
                          int16_t *out,
                          uint32_t length,
                          int Qm)
{
  const int kbits = Qm / 2, nlev = 1 << kbits, nbits = 2 * kbits;
  AssertFatal(kbits >= 1 && kbits <= 4, "nr_qam_llr_3layer_ml: unsupported Qm=%d\n", Qm);
  const double sqrtN = NR_LBEST_SQRTN[kbits], NA = 1.0 / sqrtN, rf = NR_LBEST_RF[kbits];
  for (uint32_t re = 0; re < length; re++) {
    const double Pt = cmt[re].r * rf, Pn1 = cmn1[re].r * rf, Pn2 = cmn2[re].r * rf;
    const double ztr = zt[re].r, zti = zt[re].i, z1r = zn1[re].r, z1i = zn1[re].i, z2r = zn2[re].r, z2i = zn2[re].i;
    const double t1r = rho_tn1[re].r, t1i = rho_tn1[re].i, t2r = rho_tn2[re].r, t2i = rho_tn2[re].i, n12r = rho_n1n2[re].r,
                 n12i = rho_n1n2[re].i;
    const double invPn2 = Pn2 != 0.0 ? 1.0 / Pn2 : 0.0;
    double max0[8], max1[8];
    for (int p = 0; p < nbits; p++) {
      max0[p] = -1e30;
      max1[p] = -1e30;
    }

    for (int qit = 0; qit < nlev; qit++)
      for (int iit = 0; iit < nlev; iit++) {
        const int It = 2 * iit - (nlev - 1), Qt = 2 * qit - (nlev - 1);
        const double xtr = It * NA, xti = Qt * NA;
        for (int q1 = 0; q1 < nlev; q1++)
          for (int i1 = 0; i1 < nlev; i1++) {
            const int I1 = 2 * i1 - (nlev - 1), Q1 = 2 * q1 - (nlev - 1);
            const double x1r = I1 * NA, x1i = Q1 * NA;
            const double ar = z2r - (t2r * xtr + t2i * xti) - (n12r * x1r + n12i * x1i);
            const double ai = z2i - (t2r * xti - t2i * xtr) - (n12r * x1i - n12i * x1r);
            const int I2 = nr_lbest_slice_gen(ar * invPn2 * sqrtN, kbits), Q2 = nr_lbest_slice_gen(ai * invPn2 * sqrtN, kbits);
            const double x2r = I2 * NA, x2i = Q2 * NA;
            double m = (xtr * ztr + xti * zti) - 0.5 * Pt * (xtr * xtr + xti * xti) + (x1r * z1r + x1i * z1i)
                       - 0.5 * Pn1 * (x1r * x1r + x1i * x1i) + (x2r * z2r + x2i * z2i) - 0.5 * Pn2 * (x2r * x2r + x2i * x2i)
                       - (t1r * (xtr * x1r + xti * x1i) - t1i * (xtr * x1i - xti * x1r))
                       - (t2r * (xtr * x2r + xti * x2i) - t2i * (xtr * x2i - xti * x2r))
                       - (n12r * (x1r * x2r + x1i * x2i) - n12i * (x1r * x2i - x1i * x2r));
            int bI[4], bQ[4];
            nr_lbest_axis_bits_gen(It, kbits, bI);
            nr_lbest_axis_bits_gen(Qt, kbits, bQ);
            for (int j = 0; j < kbits; j++) {
              const int p0 = 2 * j, p1 = 2 * j + 1;
              if (bI[j] == 0) {
                if (m > max0[p0])
                  max0[p0] = m;
              } else {
                if (m > max1[p0])
                  max1[p0] = m;
              }
              if (bQ[j] == 0) {
                if (m > max0[p1])
                  max0[p1] = m;
              } else {
                if (m > max1[p1])
                  max1[p1] = m;
              }
            }
          }
      }
    for (int p = 0; p < nbits; p++) {
      double llr = (max0[p] <= -1e29)   ? -NR_LBEST_LLR_SAT
                   : (max1[p] <= -1e29) ? NR_LBEST_LLR_SAT
                                        : (max0[p] - max1[p]) * NR_LBEST_LLR_SCALE;
      if (llr > 32767.0)
        llr = 32767.0;
      if (llr < -32768.0)
        llr = -32768.0;
      out[re * nbits + p] = (int16_t)llr;
    }
  }
}

// ============================================================================
// Fixed-point (Q15-input) prototype of the L-best 2-layer 64QAM kernel.
//
// Integer twin of nr_qam64_llr_2layer_lbest_layer: same algorithm, but every
// step uses the int16 demod buffers directly (no float). Two ideas keep it in
// the existing mulhi/adds Q15 idiom and make it SIMD-portable:
//
//  (1) Scale the whole ML metric by 8*sqrt(42). The desired/nuisance
//      correlation and energy terms then become EXACT integers (no irrational),
//      and a single 1/sqrt(42) survives only on the cross term:
//        Mq = 8*(Xr1.z1r+Xi1.z1i) - chmag0*|X1|^2          (desired)
//           + 8*(Xr2.z2r+Xi2.z2i) - chmag1*|X2|^2          (nuisance)
//           - 8*Re{rho.conj(X1).X2} / sqrt(42)             (cross)
//      where X1,X2 are the *integer* level pairs (odd in [-7,7]) and chmag is
//      the raw ch_mag input (= ||h||^2 * 4/sqrt(42)).
//
//  (2) No per-RE reciprocals. The ZF seed level and the conditional nuisance
//      slice are both decided by comparing a numerator against det- / ||h||^2-
//      scaled thresholds, never by dividing.
//
// Reference/oracle: identical LLRs (within fixed-point rounding) to
// nr_qam64_llr_2layer_lbest at the same L; L==64 == full search.
// ============================================================================

// nearest 64QAM PAM-8 level magnitude for |a|, thresholds at 2/4/6 * step.
static inline int nr_lbest_q_pam8_abs(int64_t a, int64_t step)
{
  if (a < 2 * step)
    return 1;
  if (a < 4 * step)
    return 3;
  if (a < 6 * step)
    return 5;
  return 7;
}

static void nr_qam64_llr_2layer_lbest_q15_layer(const c16_t *stream0_in,
                                                const c16_t *stream1_in,
                                                const c16_t *ch_mag,
                                                const c16_t *ch_mag_i,
                                                int16_t *stream0_out,
                                                const c16_t *rho01,
                                                uint32_t length,
                                                int L,
                                                float lambda)
{
  if (L < 1)
    L = 1;
  if (L > 64)
    L = 64;
  static const int levels[8] = {-7, -5, -3, -1, 1, 3, 5, 7};

  for (uint32_t re = 0; re < length; re++) {
    const int32_t z1r = stream0_in[re].r, z1i = stream0_in[re].i;
    const int32_t z2r = stream1_in[re].r, z2i = stream1_in[re].i;
    const int32_t rr = rho01[re].r, ri = rho01[re].i; // rho = h0^H h1
    const int32_t cm0 = ch_mag[re].r; // ||h0||^2 * 4/sqrt(42)
    const int32_t cm1 = ch_mag_i[re].r; // ||h1||^2 * 4/sqrt(42)

    // recovered channel powers ||h||^2 (for the seed determinant / thresholds)
    const int64_t Pp0 = ((int64_t)cm0 * NR_LBEST_Q_SQRT42_OVER4_Q14) >> 14;
    const int64_t Pp1 = ((int64_t)cm1 * NR_LBEST_Q_SQRT42_OVER4_Q14) >> 14;
    // unbiased MMSE seed: ZF with Pp1 -> Pp1 + lambda_eff, lambda_eff = lambda + eps (Pp0 + Pp1) / 2
    const int64_t Pp1s = Pp1 + (int64_t)lrintf(lambda + 0.5f * NR_2LAYER_CSI_EPS * (float)(Pp0 + Pp1));

    // ---- 1. division-free MMSE seed: x_hat1 = ((Pp1 + lambda) z1 - rho z2) / det --------
    const int64_t det = Pp0 * Pp1s - ((int64_t)rr * rr + (int64_t)ri * ri); // >= 0
    const int64_t numr = Pp1s * z1r - ((int64_t)rr * z2r - (int64_t)ri * z2i);
    const int64_t numi = Pp1s * z1i - ((int64_t)rr * z2i + (int64_t)ri * z2r);
    // soft level estimate in Q6 (level units * 64); clamp to the 64QAM range.
    int32_t estI_q6 = 0, estQ_q6 = 0;
    if (det > 0) {
      estI_q6 = (int32_t)((numr * NR_LBEST_Q_SQRT42_Q12) / (det * 64));
      estQ_q6 = (int32_t)((numi * NR_LBEST_Q_SQRT42_Q12) / (det * 64));
      if (estI_q6 < -512)
        estI_q6 = -512;
      else if (estI_q6 > 512)
        estI_q6 = 512;
      if (estQ_q6 < -512)
        estQ_q6 = -512;
      else if (estQ_q6 > 512)
        estQ_q6 = 512;
    }
    // graded fallback for unspanned bits, in output (float-ref) units: g = 0.5*Peff/42, Peff = det/(Pp1 + lambda)
    float axisI[3], axisQ[3];
    const float g = Pp1s > 0 ? 0.5f * (float)det / (float)Pp1s / 42.0f : 0.0f;
    nr_lbest_pam8_axis_llr(estI_q6 / 64.0f, g, axisI);
    nr_lbest_pam8_axis_llr(estQ_q6 / 64.0f, g, axisQ);

    // ---- 2. candidate set C1 = L nearest constellation points to x_hat1 ------
    int candI[64], candQ[64];
    int64_t cand_d[64];
    int nc = 0;
    for (int qi = 0; qi < 8; qi++) {
      for (int ii = 0; ii < 8; ii++) {
        const int64_t dI = estI_q6 - (levels[ii] << 6);
        const int64_t dQ = estQ_q6 - (levels[qi] << 6);
        candI[nc] = levels[ii];
        candQ[nc] = levels[qi];
        cand_d[nc] = dI * dI + dQ * dQ;
        nc++;
      }
    }
    for (int a = 0; a < L; a++) { // partial selection of the L smallest
      int m = a;
      for (int b = a + 1; b < 64; b++)
        if (cand_d[b] < cand_d[m])
          m = b;
      if (m != a) {
        int64_t td = cand_d[a];
        cand_d[a] = cand_d[m];
        cand_d[m] = td;
        int ti = candI[a];
        candI[a] = candI[m];
        candI[m] = ti;
        int tq = candQ[a];
        candQ[a] = candQ[m];
        candQ[m] = tq;
      }
    }

    // ---- 3+4. metric over candidates (scaled by 8*sqrt(42)), max-log per bit -
    int64_t max0[6], max1[6];
    for (int p = 0; p < 6; p++) {
      max0[p] = INT64_MIN;
      max1[p] = INT64_MIN;
    }

    for (int c = 0; c < L; c++) {
      const int I1 = candI[c], Q1 = candQ[c];

      // conditional ML nuisance x2*: slice (z2*sqrt42 - conj(rho).X1) vs Pp1*thr
      const int64_t A2I = (((int64_t)z2r * NR_LBEST_Q_SQRT42_Q12) >> 12) - ((int64_t)rr * I1 + (int64_t)ri * Q1);
      const int64_t A2Q = (((int64_t)z2i * NR_LBEST_Q_SQRT42_Q12) >> 12) - ((int64_t)rr * Q1 - (int64_t)ri * I1);
      const int I2 = (A2I < 0 ? -1 : 1) * nr_lbest_q_pam8_abs(A2I < 0 ? -A2I : A2I, Pp1);
      const int Q2 = (A2Q < 0 ? -1 : 1) * nr_lbest_q_pam8_abs(A2Q < 0 ? -A2Q : A2Q, Pp1);

      // metric (units of 8*sqrt(42) * float-ref metric)
      int64_t metric = 8 * ((int64_t)I1 * z1r + (int64_t)Q1 * z1i) - cm0 * ((int64_t)I1 * I1 + (int64_t)Q1 * Q1);
      metric += 8 * ((int64_t)I2 * z2r + (int64_t)Q2 * z2i) - cm1 * ((int64_t)I2 * I2 + (int64_t)Q2 * Q2);
      // cross = 8 * Re{rho.conj(X1).X2} / sqrt(42)
      const int64_t rec = (int64_t)rr * ((int64_t)I1 * I2 + (int64_t)Q1 * Q2) + (int64_t)ri * ((int64_t)Q1 * I2 - (int64_t)I1 * Q2);
      metric -= (8 * rec * NR_LBEST_Q_INVSQRT42_Q15) >> 15;

      // bit labels, interleaved {I0,Q0,I1,Q1,I2,Q2} (matches nr_qam64_llr_2layer)
      int bI0, bI1, bI2, bQ0, bQ1, bQ2;
      nr_lbest_axis_bits(I1, &bI0, &bI1, &bI2);
      nr_lbest_axis_bits(Q1, &bQ0, &bQ1, &bQ2);
      const int bit[6] = {bI0, bQ0, bI1, bQ1, bI2, bQ2};
      for (int p = 0; p < 6; p++) {
        if (bit[p] == 0) {
          if (metric > max0[p])
            max0[p] = metric;
        } else {
          if (metric > max1[p])
            max1[p] = metric;
        }
      }
    }

    for (int p = 0; p < 6; p++) {
      int32_t llr;
      if (max0[p] == INT64_MIN || max1[p] == INT64_MIN) { // unspanned: graded seed LLR
        const float g = (p & 1) ? axisQ[p >> 1] : axisI[p >> 1];
        llr = (int32_t)(g + (g >= 0.0f ? 0.5f : -0.5f));
      } else
        llr = (int32_t)(((max0[p] - max1[p]) * NR_LBEST_Q_LLR_NUM) >> NR_LBEST_Q_LLR_SHIFT);
      if (llr > 32767)
        llr = 32767;
      if (llr < -32768)
        llr = -32768;
      *stream0_out++ = (int16_t)llr;
    }
  }
}

// Public entry for the fixed-point L-best 64QAM kernel (target layer 0, MMSE seed).
void nr_qam64_llr_2layer_lbest_q15(c16_t *stream0_in,
                                   c16_t *stream1_in,
                                   c16_t *ch_mag,
                                   c16_t *ch_mag_i,
                                   int16_t *stream0_out,
                                   c16_t *rho01,
                                   uint32_t length,
                                   int L,
                                   float lambda)
{
  nr_qam64_llr_2layer_lbest_q15_layer(stream0_in, stream1_in, ch_mag, ch_mag_i, stream0_out, rho01, length, L, lambda);
}

// ============================================================================
// Fixed-point (Q15-input) L-best 2-layer 256QAM kernel.
//
// Integer twin of nr_qam256_llr_2layer_lbest: same algorithm and interface,
// but operates entirely on the int16 demod buffers (no float). Mirrors the
// 64QAM Q15 design (nr_qam64_llr_2layer_lbest_q15) with PAM-16 levels and
// 1/sqrt(170) normalization.
//
// Metric scale: multiply the float metric by 16*sqrt(170) to make the
// desired/nuisance correlation and energy terms exact integers:
//   Mq = 16*(I1*z1r+Q1*z1i) - cm0*(I1^2+Q1^2)  (desired, cm0=||h0||^2*8/sqrt(170))
//      + 16*(I2*z2r+Q2*z2i) - cm1*(I2^2+Q2^2)  (nuisance)
//      - 16*Re{rho.conj(X1).X2}/sqrt(170)       (cross; one irrational factor)
// where I1,Q1,I2,Q2 are integer odd levels in [-15,15].
//
// Division-free ZF seed and division-free conditional PAM-16 slice mirror the
// 64QAM Q15 design. L==256 skips the partial sort (full search, no order needed).
// ============================================================================

// PAM-16 level magnitude for |a|, thresholds at {2,4,...,14}*step (== ||h1||^2).
static inline int nr_lbest_q_pam16_abs(int64_t a, int64_t step)
{
  if (a < 2 * step)
    return 1;
  if (a < 4 * step)
    return 3;
  if (a < 6 * step)
    return 5;
  if (a < 8 * step)
    return 7;
  if (a < 10 * step)
    return 9;
  if (a < 12 * step)
    return 11;
  if (a < 14 * step)
    return 13;
  return 15;
}

static void nr_qam256_llr_2layer_lbest_q15_layer(const c16_t *stream0_in,
                                                 const c16_t *stream1_in,
                                                 const c16_t *ch_mag,
                                                 const c16_t *ch_mag_i,
                                                 int16_t *stream0_out,
                                                 const c16_t *rho01,
                                                 uint32_t length,
                                                 int L,
                                                 float lambda)
{
  if (L < 1)
    L = 1;
  if (L > 256)
    L = 256;
  static const int levels[16] = {-15, -13, -11, -9, -7, -5, -3, -1, 1, 3, 5, 7, 9, 11, 13, 15};

  for (uint32_t re = 0; re < length; re++) {
    const int32_t z1r = stream0_in[re].r, z1i = stream0_in[re].i;
    const int32_t z2r = stream1_in[re].r, z2i = stream1_in[re].i;
    const int32_t rr = rho01[re].r, ri = rho01[re].i; // rho = h0^H h1
    const int32_t cm0 = ch_mag[re].r; // ||h0||^2 * 8/sqrt(170)
    const int32_t cm1 = ch_mag_i[re].r; // ||h1||^2 * 8/sqrt(170)

    // recover channel powers ||h||^2 via cm * sqrt(170)/8
    const int64_t Pp0 = ((int64_t)cm0 * NR_LBEST_Q_SQRT170_OVER8_Q14) >> 14;
    const int64_t Pp1 = ((int64_t)cm1 * NR_LBEST_Q_SQRT170_OVER8_Q14) >> 14;
    // unbiased MMSE seed: ZF with Pp1 -> Pp1 + lambda_eff, lambda_eff = lambda + eps (Pp0 + Pp1) / 2
    const int64_t Pp1s = Pp1 + (int64_t)lrintf(lambda + 0.5f * NR_2LAYER_CSI_EPS * (float)(Pp0 + Pp1));

    // ---- 1. division-free MMSE seed: x_hat1 = ((Pp1 + lambda) z1 - rho z2) / det ----
    const int64_t det = Pp0 * Pp1s - ((int64_t)rr * rr + (int64_t)ri * ri);
    const int64_t numr = Pp1s * z1r - ((int64_t)rr * z2r - (int64_t)ri * z2i);
    const int64_t numi = Pp1s * z1i - ((int64_t)rr * z2i + (int64_t)ri * z2r);
    // soft level estimate in Q6 (level units * 64); clamp to ±1024 (head-room above ±15*64=±960)
    int32_t estI_q6 = 0, estQ_q6 = 0;
    if (det > 0) {
      estI_q6 = (int32_t)((numr * NR_LBEST_Q_SQRT170_Q12) / (det * 64));
      estQ_q6 = (int32_t)((numi * NR_LBEST_Q_SQRT170_Q12) / (det * 64));
      if (estI_q6 < -1024)
        estI_q6 = -1024;
      else if (estI_q6 > 1024)
        estI_q6 = 1024;
      if (estQ_q6 < -1024)
        estQ_q6 = -1024;
      else if (estQ_q6 > 1024)
        estQ_q6 = 1024;
    }
    // graded fallback for unspanned bits, in output (float-ref) units: g = 0.5*Peff/170, Peff = det/(Pp1 + lambda)
    float axisI[4], axisQ[4];
    const float g = Pp1s > 0 ? 0.5f * (float)det / (float)Pp1s / 170.0f : 0.0f;
    nr_lbest_pam16_axis_llr(estI_q6 / 64.0f, g, axisI);
    nr_lbest_pam16_axis_llr(estQ_q6 / 64.0f, g, axisQ);

    // ---- 2. candidate set: L nearest of 256 points ----
    int candI[256], candQ[256];
    int64_t cand_d[256];
    int nc = 0;
    for (int qi = 0; qi < 16; qi++) {
      for (int ii = 0; ii < 16; ii++) {
        const int64_t dI = estI_q6 - (levels[ii] << 6);
        const int64_t dQ = estQ_q6 - (levels[qi] << 6);
        candI[nc] = levels[ii];
        candQ[nc] = levels[qi];
        cand_d[nc] = dI * dI + dQ * dQ;
        nc++;
      }
    }
    // partial selection sort: bring the L nearest to the front (skipped for full search)
    if (L < 256) {
      for (int a = 0; a < L; a++) {
        int m = a;
        for (int b = a + 1; b < 256; b++)
          if (cand_d[b] < cand_d[m])
            m = b;
        if (m != a) {
          int64_t td = cand_d[a];
          cand_d[a] = cand_d[m];
          cand_d[m] = td;
          int ti = candI[a];
          candI[a] = candI[m];
          candI[m] = ti;
          int tq = candQ[a];
          candQ[a] = candQ[m];
          candQ[m] = tq;
        }
      }
    }

    // ---- 3+4. metric over candidates (scaled by 16*sqrt(170)), max-log per bit ----
    int64_t max0[8], max1[8];
    for (int p = 0; p < 8; p++) {
      max0[p] = INT64_MIN;
      max1[p] = INT64_MIN;
    }

    for (int c = 0; c < L; c++) {
      const int I1 = candI[c], Q1 = candQ[c];

      // conditional ML nuisance slice: A2 = z2*sqrt(170) - conj(rho)*X1, compare vs Pp1*{2..14}
      const int64_t A2I = (((int64_t)z2r * NR_LBEST_Q_SQRT170_Q12) >> 12) - ((int64_t)rr * I1 + (int64_t)ri * Q1);
      const int64_t A2Q = (((int64_t)z2i * NR_LBEST_Q_SQRT170_Q12) >> 12) - ((int64_t)rr * Q1 - (int64_t)ri * I1);
      const int I2 = (A2I < 0 ? -1 : 1) * nr_lbest_q_pam16_abs(A2I < 0 ? -A2I : A2I, Pp1);
      const int Q2 = (A2Q < 0 ? -1 : 1) * nr_lbest_q_pam16_abs(A2Q < 0 ? -A2Q : A2Q, Pp1);

      // metric (units of 16*sqrt(170) * float-ref metric)
      int64_t metric = 16 * ((int64_t)I1 * z1r + (int64_t)Q1 * z1i) - cm0 * ((int64_t)I1 * I1 + (int64_t)Q1 * Q1);
      metric += 16 * ((int64_t)I2 * z2r + (int64_t)Q2 * z2i) - cm1 * ((int64_t)I2 * I2 + (int64_t)Q2 * Q2);
      // cross = 16 * Re{rho . conj(X1) . X2} / sqrt(170)
      const int64_t rec = (int64_t)rr * ((int64_t)I1 * I2 + (int64_t)Q1 * Q2) + (int64_t)ri * ((int64_t)Q1 * I2 - (int64_t)I1 * Q2);
      metric -= (16 * rec * NR_LBEST_Q_INVSQRT170_Q15) >> 15;

      // bit labels, interleaved {I0,Q0,I1,Q1,I2,Q2,I3,Q3} (matches nr_qam256_llr_2layer_lbest)
      int bI0, bI1, bI2, bI3, bQ0, bQ1, bQ2, bQ3;
      nr_lbest_axis_bits256(I1, &bI0, &bI1, &bI2, &bI3);
      nr_lbest_axis_bits256(Q1, &bQ0, &bQ1, &bQ2, &bQ3);
      const int bit[8] = {bI0, bQ0, bI1, bQ1, bI2, bQ2, bI3, bQ3};
      for (int p = 0; p < 8; p++) {
        if (bit[p] == 0) {
          if (metric > max0[p])
            max0[p] = metric;
        } else {
          if (metric > max1[p])
            max1[p] = metric;
        }
      }
    }

    // emit LLR = max_{bit=0} - max_{bit=1}; empty subset => graded seed LLR
    for (int p = 0; p < 8; p++) {
      int32_t llr;
      if (max0[p] == INT64_MIN || max1[p] == INT64_MIN) {
        const float g = (p & 1) ? axisQ[p >> 1] : axisI[p >> 1];
        llr = (int32_t)(g + (g >= 0.0f ? 0.5f : -0.5f));
      } else
        llr = (int32_t)(((max0[p] - max1[p]) * NR_LBEST_Q_LLR256_NUM) >> NR_LBEST_Q_LLR256_SHIFT);
      if (llr > 32767)
        llr = 32767;
      if (llr < -32768)
        llr = -32768;
      *stream0_out++ = (int16_t)llr;
    }
  }
}

// Public entry for the fixed-point L-best 256QAM kernel (target layer 0, MMSE seed).
// pattern: 0 = 5x5 (25 cand, ±{0,2,4} per axis — full-BLER default)
//          1 = 3x3 ( 9 cand, ±{0,2}   per axis — analogous to 64QAM default)
//          2 = 5-plus (5 cand, center + ±2 each axis)
//          other = 256 (full search)
void nr_qam256_llr_2layer_lbest_q15(c16_t *stream0_in,
                                    c16_t *stream1_in,
                                    c16_t *ch_mag,
                                    c16_t *ch_mag_i,
                                    int16_t *stream0_out,
                                    c16_t *rho01,
                                    uint32_t length,
                                    int pattern,
                                    float lambda)
{
  static const int pat_L[3] = {25, 9, 5};
  const int L = (pattern >= 0 && pattern <= 2) ? pat_L[pattern] : 256;
  nr_qam256_llr_2layer_lbest_q15_layer(stream0_in, stream1_in, ch_mag, ch_mag_i, stream0_out, rho01, length, L, lambda);
}

// ---- 2-layer 64/256QAM L-best SIMD kernels ----
// nr_lbest_simd.c, compiled once per vector width (NRLB_W = 128, 256 and, with AVX-512, 512)
// into separate objects; the public entries below pick the arch-native width.

// Public entries: the arch-native width. aarch64 runs w128 (SIMDe -> NEON, avoiding the 256 -> 2x128
// emulation); x86 runs w256. w512 (AVX-512 builds) is bit-exact and a win only on true-512-datapath
// server CPUs (it is a wash on double-pumped parts), so it is built and tested but not selected.
void nr_qam64_llr_2layer_lbest_q15_simd16(c16_t *stream0_in,
                                          c16_t *stream1_in,
                                          c16_t *ch_mag,
                                          c16_t *ch_mag_i,
                                          int16_t *stream0_out,
                                          c16_t *rho01,
                                          uint32_t length,
                                          int pattern,
                                          float lambda)
{
#if defined(SIMDE_ARM_NEON_A64V8_NATIVE) || defined(__aarch64__)
  nr_qam64_llr_2layer_lbest_q15_simd_w128(stream0_in, stream1_in, ch_mag, ch_mag_i, stream0_out, rho01, length, pattern, lambda);
#else
  nr_qam64_llr_2layer_lbest_q15_simd_w256(stream0_in, stream1_in, ch_mag, ch_mag_i, stream0_out, rho01, length, pattern, lambda);
#endif
}

void nr_qam256_llr_2layer_lbest_q15_simd16(c16_t *stream0_in,
                                           c16_t *stream1_in,
                                           c16_t *ch_mag,
                                           c16_t *ch_mag_i,
                                           int16_t *stream0_out,
                                           c16_t *rho01,
                                           uint32_t length,
                                           int pattern,
                                           float lambda)
{
#if defined(SIMDE_ARM_NEON_A64V8_NATIVE) || defined(__aarch64__)
  nr_qam256_llr_2layer_lbest_q15_simd_w128(stream0_in, stream1_in, ch_mag, ch_mag_i, stream0_out, rho01, length, pattern, lambda);
#else
  nr_qam256_llr_2layer_lbest_q15_simd_w256(stream0_in, stream1_in, ch_mag, ch_mag_i, stream0_out, rho01, length, pattern, lambda);
#endif
}

#if defined(NR_LBEST_F16)
// CPUs with FP16 vector arithmetic (ARMv8.2 FP16, AVX512-FP16): the FP16 seed-centred L-best / full ML replaces the
// fp32 and int16 kernels, at the fp32 quality for less than the int16 cost (OAI_LBEST_F16=0 keeps them, e.g. for
// comparisons)
static bool nr_lbest_f16(void)
{
  static int on = -1;
  if (on < 0) {
    const char *e = getenv("OAI_LBEST_F16");
#if defined(__aarch64__)
    const bool cpu = getauxval(AT_HWCAP) & HWCAP_ASIMDHP;
#elif defined(__riscv)
    // Zvfh and VLEN >= 256 (the zvl256b build of nr_lbest_f16.c); kernels without hwprobe (or without Zvfh
    // reporting) keep the int16 / fp32 receivers
    struct riscv_hwprobe p = {.key = RISCV_HWPROBE_KEY_IMA_EXT_0};
    const bool cpu = __riscv_hwprobe(&p, 1, 0, NULL, 0) == 0 && p.key >= 0 && (p.value & RISCV_HWPROBE_EXT_ZVFH)
                     && __riscv_vsetvlmax_e8m1() >= 32;
#else
    const bool cpu = __builtin_cpu_supports("avx512fp16");
#endif
    on = cpu && !(e && atoi(e) == 0);
  }
  return on;
}
#endif

bool nr_lbest_f16_enabled(void)
{
#if defined(NR_LBEST_F16)
  return nr_lbest_f16();
#else
  return false;
#endif
}

void nr_qam64_llr_2layer_lbest_f32_simd16(c16_t *stream0_in,
                                          c16_t *stream1_in,
                                          c16_t *ch_mag,
                                          c16_t *ch_mag_i,
                                          int16_t *stream0_out,
                                          c16_t *rho01,
                                          uint32_t length,
                                          int pattern,
                                          float lambda)
{
#if defined(SIMDE_ARM_NEON_A64V8_NATIVE) || defined(__aarch64__)
  nr_qam64_llr_2layer_lbest_f32_simd_w128(stream0_in, stream1_in, ch_mag, ch_mag_i, stream0_out, rho01, length, pattern, lambda);
#else
  nr_qam64_llr_2layer_lbest_f32_simd_w256(stream0_in, stream1_in, ch_mag, ch_mag_i, stream0_out, rho01, length, pattern, lambda);
#endif
}

void nr_qam256_llr_2layer_lbest_f32_simd16(c16_t *stream0_in,
                                           c16_t *stream1_in,
                                           c16_t *ch_mag,
                                           c16_t *ch_mag_i,
                                           int16_t *stream0_out,
                                           c16_t *rho01,
                                           uint32_t length,
                                           int pattern,
                                           float lambda)
{
#if defined(SIMDE_ARM_NEON_A64V8_NATIVE) || defined(__aarch64__)
  nr_qam256_llr_2layer_lbest_f32_simd_w128(stream0_in, stream1_in, ch_mag, ch_mag_i, stream0_out, rho01, length, pattern, lambda);
#else
  nr_qam256_llr_2layer_lbest_f32_simd_w256(stream0_in, stream1_in, ch_mag, ch_mag_i, stream0_out, rho01, length, pattern, lambda);
#endif
}

void nr_compute_ML_llr(c16_t *rxdataF_comp0,
                       c16_t *rxdataF_comp1,
                       c16_t *ch_mag0,
                       c16_t *ch_mag1,
                       int16_t *llr_layers0,
                       int16_t *llr_layers1,
                       c16_t *rho0,
                       c16_t *rho1,
                       uint32_t nb_re,
                       uint8_t mod_order,
                       int lbest,
                       float lambda)
{
  switch (mod_order) {
    case 2:
      nr_qpsk_llr_2layer(rxdataF_comp0, rxdataF_comp1, llr_layers0, rho0, nb_re);
      nr_qpsk_llr_2layer(rxdataF_comp1, rxdataF_comp0, llr_layers1, rho1, nb_re);
      nr_ml_llr_shift((int16_t *)llr_layers0, (int16_t *)llr_layers1, nb_re, 4);
      break;
    case 4:
      nr_qam16_llr_2layer(rxdataF_comp0, rxdataF_comp1, ch_mag0, ch_mag1, llr_layers0, rho0, nb_re);
      nr_qam16_llr_2layer(rxdataF_comp1, rxdataF_comp0, ch_mag1, ch_mag0, llr_layers1, rho1, nb_re);
      break;
    case 6:
      // 2-layer 64QAM. lbest (gNB pusch_mimo_receiver = "lbest", or "auto" with 2 Rx) runs the reduced search with the
      // 3x3 window around the MMSE seed, widened to the full grid on low-SINR REs (NR_LBEST_WIDE_SINR64), which
      // tracks full ML on 3GPP TDL at a fraction of the cost (see nr_mimo_lbest_detector.md sec. 6a); ml the full
      // 8x8 grid. Both use the fp32 metric: the int16 kernels'
      // 1/8-scale metric flips small-|LLR| bits with 2 Rx at high SNR (UL MCS 27, 15 LDPC iterations: full ML 92%
      // -> 96% and 3x3 86% -> 88% throughput at 30 dB), at the same cost for the 3x3 search and ~2x for full ML.
#if defined(NR_LBEST_F16)
      if (nr_lbest_f16()) {
        nr_qam64_llr_2layer_lbest_f16(rxdataF_comp0, rxdataF_comp1, ch_mag0, ch_mag1, llr_layers0, rho0, nb_re, lbest ? 1 : 3, lambda);
        nr_qam64_llr_2layer_lbest_f16(rxdataF_comp1, rxdataF_comp0, ch_mag1, ch_mag0, llr_layers1, rho1, nb_re, lbest ? 1 : 3, lambda);
      } else
#endif
      {
        nr_qam64_llr_2layer_lbest_f32_simd16(rxdataF_comp0, rxdataF_comp1, ch_mag0, ch_mag1, llr_layers0, rho0, nb_re, lbest ? 1 : 3, lambda);
        nr_qam64_llr_2layer_lbest_f32_simd16(rxdataF_comp1, rxdataF_comp0, ch_mag1, ch_mag0, llr_layers1, rho1, nb_re, lbest ? 1 : 3, lambda);
      }
      // 64QAM: the input runs one bit hot (nr_ml_llr_maxh_off(6, .) = -2 / -3, tuned with the former int16
      // search); cool the LLRs back by one bit for the LDPC int8 input (the hot output clips and loses
      // ~0.5 dB at low SNR, MCS 20).
      nr_llr_srai((int16_t *)llr_layers0, nb_re * 6, 1);
      nr_llr_srai((int16_t *)llr_layers1, nb_re * 6, 1);
      break;
    case 8:
      // 2-layer 256QAM. lbest = reduced search with the 3x3/9-candidate window, which matches the full
      // 256-candidate max-log ML in coded BLER (TDL-A, gNB + UE) at ~28x fewer candidates; ml = the full
      // 16x16 grid. The int16 kernel carries the metric at 1/4 scale (4 LLR units per step plus mulhi
      // truncations), which flips the sign of small-|LLR| bits: 0.2-0.6 dB at 70% throughput for MCS 20-26
      // and ~1.4 dB at MCS 27 (4 RX), ~1 dB at 2 RX. The fp32-metric kernel tracks the float reference. It
      // costs ~16% more for the 3x3 search (lbest == 2: pusch_mimo_hires / --pdsch-mimo-hires) and is ~30%
      // cheaper for the full grid (per-axis max-log), which therefore always uses it. CPUs with FP16 vector
      // arithmetic run the FP16 kernel for all three, at the fp32 quality and below the int16 cost.
#if defined(NR_LBEST_F16)
      if (nr_lbest_f16()) {
        const int pat = lbest ? 1 : 3;
        nr_qam256_llr_2layer_lbest_f16(rxdataF_comp0, rxdataF_comp1, ch_mag0, ch_mag1, llr_layers0, rho0, nb_re, pat, lambda);
        nr_qam256_llr_2layer_lbest_f16(rxdataF_comp1, rxdataF_comp0, ch_mag1, ch_mag0, llr_layers1, rho1, nb_re, pat, lambda);
      } else
#endif
      if (lbest == 1) {
        nr_qam256_llr_2layer_lbest_q15_simd16(rxdataF_comp0, rxdataF_comp1, ch_mag0, ch_mag1, llr_layers0, rho0, nb_re, 1, lambda);
        nr_qam256_llr_2layer_lbest_q15_simd16(rxdataF_comp1, rxdataF_comp0, ch_mag1, ch_mag0, llr_layers1, rho1, nb_re, 1, lambda);
      } else {
        const int pat = lbest ? 1 : 3;
        nr_qam256_llr_2layer_lbest_f32_simd16(rxdataF_comp0, rxdataF_comp1, ch_mag0, ch_mag1, llr_layers0, rho0, nb_re, pat, lambda);
        nr_qam256_llr_2layer_lbest_f32_simd16(rxdataF_comp1, rxdataF_comp0, ch_mag1, ch_mag0, llr_layers1, rho1, nb_re, pat, lambda);
      }
      break;
    default:
      AssertFatal(1 == 0, "nr_compute_ML_llr: invalid mod_order, Qm = %d\n", mod_order);
  }
}
// 2-layer linear MMSE, scalar float reference of nr_llr_2layer_mmse_simd (and its tail below one SIMD block):
// unbiased MMSE estimate + piecewise-linear per-axis Gray-PAM LLRs, 4 g v_b, g = 0.5 * Peff / K.
void nr_llr_2layer_mmse_ref(const c16_t *z0,
                            const c16_t *z1,
                            const c16_t *g00,
                            const c16_t *g11,
                            const c16_t *rho01,
                            int16_t *out,
                            uint32_t length,
                            int mod_order,
                            float lambda)
{
  const int nb = mod_order / 2;
  static const float sqK[5] = {0, 1.4142135623730951f, 3.1622776601683795f, 6.48074069840786f, 13.038404810405298f};
  static const float K[5] = {0, 2.0f, 10.0f, 42.0f, 170.0f};
  for (uint32_t re = 0; re < length; re++) {
    const float P0 = g00[re].r, P1s = (float)g11[re].r + lambda + 0.5f * NR_2LAYER_CSI_EPS * (P0 + g11[re].r);
    const float rr = rho01[re].r, ri = rho01[re].i;
    float det = P0 * P1s - (rr * rr + ri * ri);
    det = det > 1.0f ? det : 1.0f;
    const float numr = P1s * z0[re].r - (rr * z1[re].r - ri * z1[re].i);
    const float numi = P1s * z0[re].i - (rr * z1[re].i + ri * z1[re].r);
    const float est[2] = {numr / det * sqK[nb], numi / det * sqK[nb]};
    const float g4 = 2.0f / K[nb] * (det / (P1s > 1.0f ? P1s : 1.0f));
    for (int ax = 0; ax < 2; ax++) {
      float v = est[ax];
      for (int b = 0; b < nb; b++) {
        if (b > 0)
          v = (float)(1 << (nb - b)) - fabsf(v);
        float l = g4 * v;
        l = l > 32767.0f ? 32767.0f : (l < -32768.0f ? -32768.0f : l);
        out[re * mod_order + 2 * b + ax] = (int16_t)lrintf(l);
      }
    }
  }
}

static void nr_llr_2layer_mmse(const c16_t *z0,
                               const c16_t *z1,
                               const c16_t *g00,
                               const c16_t *g11,
                               const c16_t *rho01,
                               int16_t *out,
                               uint32_t length,
                               int mod_order,
                               float lambda)
{
#if defined(SIMDE_ARM_NEON_A64V8_NATIVE) || defined(__aarch64__)
  nr_llr_2layer_mmse_simd_w128(z0, z1, g00, g11, rho01, out, length, mod_order, lambda);
#else
  nr_llr_2layer_mmse_simd_w256(z0, z1, g00, g11, rho01, out, length, mod_order, lambda);
#endif
}

// 2-layer L-best at L = 1 (linear MMSE): the L-best seed (unbiased MMSE estimate) alone, piecewise-linear per-axis
// LLRs at the max-log scale, for all modulation orders. A layer's LLRs depend on its own constellation only (the other
// layer is MMSE-suppressed): MU-MIMO UEs with different modulation orders.
void nr_compute_lbest1_llr(c16_t *comp0,
                           c16_t *comp1,
                           c16_t *rho00,
                           c16_t *rho01,
                           c16_t *rho10,
                           c16_t *rho11,
                           int16_t *llr_layer0,
                           int16_t *llr_layer1,
                           uint32_t nb_re,
                           uint8_t mod_order0,
                           uint8_t mod_order1,
                           float lambda)
{
#if defined(NR_LBEST_F16)
  if (mod_order0 >= 6 && nr_lbest_f16()) // as the other L-best detectors on these CPUs
    nr_llr_2layer_lbest1_f16(comp0, comp1, rho00, rho11, llr_layer0, rho01, nb_re, mod_order0, lambda);
  else
#endif
    nr_llr_2layer_mmse(comp0, comp1, rho00, rho11, rho01, llr_layer0, nb_re, mod_order0, lambda);
#if defined(NR_LBEST_F16)
  if (mod_order1 >= 6 && nr_lbest_f16())
    nr_llr_2layer_lbest1_f16(comp1, comp0, rho11, rho00, llr_layer1, rho10, nb_re, mod_order1, lambda);
  else
#endif
    nr_llr_2layer_mmse(comp1, comp0, rho11, rho00, rho10, llr_layer1, nb_re, mod_order1, lambda);
  // the output scaling of nr_compute_ML_llr (its QPSK and 64QAM kernels), so that both receivers share the
  // nr_ml_llr_maxh_off table
  const int shift0 = mod_order0 == 2 ? 4 : (mod_order0 == 6 ? 1 : 0), shift1 = mod_order1 == 2 ? 4 : (mod_order1 == 6 ? 1 : 0);
  if (shift0)
    nr_llr_srai(llr_layer0, nb_re * mod_order0, shift0);
  if (shift1)
    nr_llr_srai(llr_layer1, nb_re * mod_order1, shift1);
}

//----------------------------------------------------------------------------------------------
// Simple LLR functions (QPSK / 16QAM / 64QAM / 256QAM) - modulation-order-specific demapping
//----------------------------------------------------------------------------------------------

static inline c16_t saturating_sub(c16_t a, c16_t b)
{
  c32_t tmp = {a.r - abs(b.r), a.i - abs(b.i)};
  tmp = (c32_t){min(tmp.r, INT16_MAX), min(tmp.i, INT16_MAX)};
  c16_t tmp2 = (c16_t){max(tmp.r, -INT16_MAX), max(tmp.i, -INT16_MAX)};
  return tmp2;
}

#if defined(__riscv) && defined(__riscv_vector)
#include <riscv_vector.h>

/* RVV single-layer LLR demappers. Each soft bit stream is ch_mag - |prev|
 * (saturating), with the per-RE soft bits stored contiguously -> segment
 * store (vsseg4/6/8e16). Bit-exact with the SIMDe vector path (which the other
 * arches use below), including protected_abs (INT16_MIN -> INT16_MAX). This is
 * VLEN-agnostic and, unlike SIMDe's extract-per-lane emulation, runs ~15x
 * faster than the shipped path on RISC-V. Validated byte-for-byte in
 * openair1/PHY/rvv_harness/rvv_llr_test.c on VLEN=256 and VLEN=1024. */
#define RVV_LLR_LD2(p, vl) __riscv_vlseg2e16_v_i16m1x2((const int16_t *)(p), (vl))
#define RVV_LLR_RE(t) __riscv_vget_v_i16m1x2_i16m1((t), 0)
#define RVV_LLR_IM(t) __riscv_vget_v_i16m1x2_i16m1((t), 1)

static inline vint16m1_t rvv_protected_abs(vint16m1_t x, size_t vl)
{
  /* abs(x) with INT16_MIN clamped to INT16_MAX (matches protected_abs) */
  vint16m1_t t = __riscv_vsadd_vx_i16m1(__riscv_vssub_vx_i16m1(x, 1, vl), 1, vl);
  return __riscv_vmax_vv_i16m1(t, __riscv_vneg_v_i16m1(t, vl), vl);
}

static void nr_16qam_llr_rvv(const c16_t *rxF, const c16_t *ma, int16_t *llr, uint32_t n)
{
  for (uint32_t k = 0; k < n;) {
    size_t vl = __riscv_vsetvl_e16m1(n - k);
    vint16m1x2_t rx = RVV_LLR_LD2(&rxF[k], vl), a = RVV_LLR_LD2(&ma[k], vl);
    vint16m1_t R = RVV_LLR_RE(rx), Iv = RVV_LLR_IM(rx);
    vint16m1_t x1r = __riscv_vssub_vv_i16m1(RVV_LLR_RE(a), rvv_protected_abs(R, vl), vl);
    vint16m1_t x1i = __riscv_vssub_vv_i16m1(RVV_LLR_IM(a), rvv_protected_abs(Iv, vl), vl);
    __riscv_vsseg4e16_v_i16m1x4(llr + 4 * k, __riscv_vcreate_v_i16m1x4(R, Iv, x1r, x1i), vl);
    k += vl;
  }
}

static void nr_64qam_llr_rvv(const c16_t *rxF, const c16_t *ma, const c16_t *mb, int16_t *llr, uint32_t n)
{
  for (uint32_t k = 0; k < n;) {
    size_t vl = __riscv_vsetvl_e16m1(n - k);
    vint16m1x2_t rx = RVV_LLR_LD2(&rxF[k], vl), a = RVV_LLR_LD2(&ma[k], vl), b = RVV_LLR_LD2(&mb[k], vl);
    vint16m1_t R = RVV_LLR_RE(rx), Iv = RVV_LLR_IM(rx);
    vint16m1_t x1r = __riscv_vssub_vv_i16m1(RVV_LLR_RE(a), rvv_protected_abs(R, vl), vl);
    vint16m1_t x1i = __riscv_vssub_vv_i16m1(RVV_LLR_IM(a), rvv_protected_abs(Iv, vl), vl);
    vint16m1_t x2r = __riscv_vssub_vv_i16m1(RVV_LLR_RE(b), rvv_protected_abs(x1r, vl), vl);
    vint16m1_t x2i = __riscv_vssub_vv_i16m1(RVV_LLR_IM(b), rvv_protected_abs(x1i, vl), vl);
    __riscv_vsseg6e16_v_i16m1x6(llr + 6 * k, __riscv_vcreate_v_i16m1x6(R, Iv, x1r, x1i, x2r, x2i), vl);
    k += vl;
  }
}

static void nr_256qam_llr_rvv(const c16_t *rxF, const c16_t *ma, const c16_t *mb, const c16_t *mc, int16_t *llr, uint32_t n)
{
  for (uint32_t k = 0; k < n;) {
    size_t vl = __riscv_vsetvl_e16m1(n - k);
    vint16m1x2_t rx = RVV_LLR_LD2(&rxF[k], vl), a = RVV_LLR_LD2(&ma[k], vl), b = RVV_LLR_LD2(&mb[k], vl), c = RVV_LLR_LD2(&mc[k], vl);
    vint16m1_t R = RVV_LLR_RE(rx), Iv = RVV_LLR_IM(rx);
    vint16m1_t x1r = __riscv_vssub_vv_i16m1(RVV_LLR_RE(a), rvv_protected_abs(R, vl), vl);
    vint16m1_t x1i = __riscv_vssub_vv_i16m1(RVV_LLR_IM(a), rvv_protected_abs(Iv, vl), vl);
    vint16m1_t x2r = __riscv_vssub_vv_i16m1(RVV_LLR_RE(b), rvv_protected_abs(x1r, vl), vl);
    vint16m1_t x2i = __riscv_vssub_vv_i16m1(RVV_LLR_IM(b), rvv_protected_abs(x1i, vl), vl);
    vint16m1_t x3r = __riscv_vssub_vv_i16m1(RVV_LLR_RE(c), rvv_protected_abs(x2r, vl), vl);
    vint16m1_t x3i = __riscv_vssub_vv_i16m1(RVV_LLR_IM(c), rvv_protected_abs(x2i, vl), vl);
    __riscv_vsseg8e16_v_i16m1x8(llr + 8 * k, __riscv_vcreate_v_i16m1x8(R, Iv, x1r, x1i, x2r, x2i, x3r, x3i), vl);
    k += vl;
  }
}
#endif /* __riscv && __riscv_vector */

void nr_qpsk_llr(const c16_t *rxdataF_comp, int16_t *llr, uint32_t nb_re)
{
  const c16_t *rxF = rxdataF_comp;
  c16_t *llr32 = (c16_t *)llr;
  for (int i = 0; i < nb_re; i++) {
    llr32[i].r = rxF[i].r >> 4;
    llr32[i].i = rxF[i].i >> 4;
  }
}

void nr_16qam_llr(const c16_t *rxdataF_comp, const c16_t *ch_mag_in, int16_t *llr, uint32_t nb_re)
{
#if defined(__riscv) && defined(__riscv_vector)
  nr_16qam_llr_rvv(rxdataF_comp, ch_mag_in, llr, nb_re);
  return;
#endif
  simde__m256i *rxF_256 = (simde__m256i *)rxdataF_comp;
  simde__m256i *ch_mag256 = (simde__m256i *)ch_mag_in;
  // llr is an int16_t buffer and may be only 2-byte aligned
  typedef int64_t __attribute__((aligned(1))) int64_unaligned_t;
  int64_unaligned_t *llr_64 = (int64_unaligned_t *)llr;

#ifndef USE_128BIT
  for (int i = 0; i < (nb_re >> 3); i++) {
    // registers of even index in xmm0-> |y_R|, registers of odd index in xmm0-> |y_I|
    simde__m256i xmm0 = protected_abs256(*rxF_256);
    // registers of even index in xmm0-> |y_R|-|h|^2, registers of odd index in xmm0-> |y_I|-|h|^2
    xmm0 = simde_mm256_subs_epi16(*ch_mag256, xmm0);

    simde__m256i xmm1 = simde_mm256_unpacklo_epi32(*rxF_256, xmm0);
    simde__m256i xmm2 = simde_mm256_unpackhi_epi32(*rxF_256, xmm0);

    // xmm1 |1st 2ed 3rd 4th  9th 10th 13rd 14th|
    // xmm2 |5th 6th 7th 8th 11st 12ed 15th 16th|

    *llr_64++ = simde_mm256_extract_epi64(xmm1, 0);
    *llr_64++ = simde_mm256_extract_epi64(xmm1, 1);
    *llr_64++ = simde_mm256_extract_epi64(xmm2, 0);
    *llr_64++ = simde_mm256_extract_epi64(xmm2, 1);
    *llr_64++ = simde_mm256_extract_epi64(xmm1, 2);
    *llr_64++ = simde_mm256_extract_epi64(xmm1, 3);
    *llr_64++ = simde_mm256_extract_epi64(xmm2, 2);
    *llr_64++ = simde_mm256_extract_epi64(xmm2, 3);
    rxF_256++;
    ch_mag256++;
  }

  nb_re &= 0x7;
#endif

  simde__m128i *rxF_128 = (simde__m128i *)rxF_256;
  simde__m128i *ch_mag_128 = (simde__m128i *)ch_mag256;
  simde__m128i *llr_128 = (simde__m128i *)llr_64;

  // Each iteration does 4 RE (gives 16 16bit-llrs)
  for (int i = 0; i < (nb_re >> 2); i++) {
    // registers of even index in xmm0-> |y_R|, registers of odd index in xmm0-> |y_I|
    simde__m128i xmm0 = protected_abs128(*rxF_128);
    // registers of even index in xmm0-> |y_R|-|h|^2, registers of odd index in xmm0-> |y_I|-|h|^2
    xmm0 = simde_mm_subs_epi16(*ch_mag_128, xmm0);

    simde_mm_storeu_si128(llr_128++, simde_mm_unpacklo_epi32(*rxF_128, xmm0)); // RE: 0,1,4,5
    simde_mm_storeu_si128(llr_128++, simde_mm_unpackhi_epi32(*rxF_128, xmm0)); // RE: 2,3,6,7
    rxF_128++;
    ch_mag_128++;
  }

  nb_re &= 0x3;
  c16_t *rxDataF = (c16_t *)rxF_128;
  c16_t *ch_mag = (c16_t *)ch_mag_128;
  c16_t *llr_tail = (c16_t *)llr_128;
  for (uint32_t i = 0U; i < nb_re; i++) {
    c16_t tmp = *rxDataF++;
    *llr_tail++ = tmp;
    *llr_tail++ = saturating_sub(*ch_mag++, tmp);
  }
}

void nr_64qam_llr(const c16_t *rxdataF_comp, const c16_t *ch_mag, const c16_t *ch_mag2, int16_t *llr, uint32_t nb_re)
{
#if defined(__riscv) && defined(__riscv_vector)
  nr_64qam_llr_rvv(rxdataF_comp, ch_mag, ch_mag2, llr, nb_re);
  return;
#endif
  simde__m256i *rxF = (simde__m256i *)rxdataF_comp;

  simde__m256i *ch_maga = (simde__m256i *)ch_mag;
  simde__m256i *ch_magb = (simde__m256i *)ch_mag2;

  // llr is an int16_t buffer and may be only 2-byte aligned
  typedef int32_t __attribute__((aligned(1))) int32_unaligned_t;
  int32_unaligned_t *llr_32 = (int32_unaligned_t *)llr;
#ifndef USE_128BIT
  for (int i = 0; i < (nb_re >> 3); i++) {
    simde__m256i xmm0 = simde_mm256_loadu_si256(rxF);
    // registers of even index in xmm0-> |y_R|, registers of odd index in xmm0-> |y_I|
    simde__m256i xmm1 = protected_abs256(xmm0);
    // registers of even index in xmm0-> |y_R|-|h|^2, registers of odd index in xmm0-> |y_I|-|h|^2
    xmm1 = simde_mm256_subs_epi16(*ch_maga, xmm1);
    simde__m256i xmm2 = protected_abs256(xmm1);
    xmm2 = simde_mm256_subs_epi16(*ch_magb, xmm2);
    // xmm0 |1st 4th 7th 10th 13th 16th 19th 22ed|
    // xmm1 |2ed 5th 8th 11th 14th 17th 20th 23rd|
    // xmm2 |3rd 6th 9th 12th 15th 18th 21st 24th|

    *llr_32++ = simde_mm256_extract_epi32(xmm0, 0);
    *llr_32++ = simde_mm256_extract_epi32(xmm1, 0);
    *llr_32++ = simde_mm256_extract_epi32(xmm2, 0);

    *llr_32++ = simde_mm256_extract_epi32(xmm0, 1);
    *llr_32++ = simde_mm256_extract_epi32(xmm1, 1);
    *llr_32++ = simde_mm256_extract_epi32(xmm2, 1);

    *llr_32++ = simde_mm256_extract_epi32(xmm0, 2);
    *llr_32++ = simde_mm256_extract_epi32(xmm1, 2);
    *llr_32++ = simde_mm256_extract_epi32(xmm2, 2);

    *llr_32++ = simde_mm256_extract_epi32(xmm0, 3);
    *llr_32++ = simde_mm256_extract_epi32(xmm1, 3);
    *llr_32++ = simde_mm256_extract_epi32(xmm2, 3);

    *llr_32++ = simde_mm256_extract_epi32(xmm0, 4);
    *llr_32++ = simde_mm256_extract_epi32(xmm1, 4);
    *llr_32++ = simde_mm256_extract_epi32(xmm2, 4);

    *llr_32++ = simde_mm256_extract_epi32(xmm0, 5);
    *llr_32++ = simde_mm256_extract_epi32(xmm1, 5);
    *llr_32++ = simde_mm256_extract_epi32(xmm2, 5);

    *llr_32++ = simde_mm256_extract_epi32(xmm0, 6);
    *llr_32++ = simde_mm256_extract_epi32(xmm1, 6);
    *llr_32++ = simde_mm256_extract_epi32(xmm2, 6);

    *llr_32++ = simde_mm256_extract_epi32(xmm0, 7);
    *llr_32++ = simde_mm256_extract_epi32(xmm1, 7);
    *llr_32++ = simde_mm256_extract_epi32(xmm2, 7);
    rxF++;
    ch_maga++;
    ch_magb++;
  }

  nb_re &= 0x7;
#endif

  simde__m128i *rxF_128 = (simde__m128i *)rxF;
  simde__m128i *ch_mag_128 = (simde__m128i *)ch_maga;
  simde__m128i *ch_magb_128 = (simde__m128i *)ch_magb;
  // Each iteration does 4 RE (gives 24 16bit-llrs)
  for (int i = 0; i < (nb_re >> 2); i++) {
    simde__m128i xmm0, xmm1, xmm2;
    xmm0 = *rxF_128;
    xmm1 = protected_abs128(xmm0);
    xmm1 = simde_mm_subs_epi16(*ch_mag_128, xmm1);
    xmm2 = protected_abs128(xmm1);
    xmm2 = simde_mm_subs_epi16(*ch_magb_128, xmm2);

    *llr_32++ = simde_mm_extract_epi32(xmm0, 0);
    *llr_32++ = simde_mm_extract_epi32(xmm1, 0);
    *llr_32++ = simde_mm_extract_epi32(xmm2, 0);
    *llr_32++ = simde_mm_extract_epi32(xmm0, 1);
    *llr_32++ = simde_mm_extract_epi32(xmm1, 1);
    *llr_32++ = simde_mm_extract_epi32(xmm2, 1);
    *llr_32++ = simde_mm_extract_epi32(xmm0, 2);
    *llr_32++ = simde_mm_extract_epi32(xmm1, 2);
    *llr_32++ = simde_mm_extract_epi32(xmm2, 2);
    *llr_32++ = simde_mm_extract_epi32(xmm0, 3);
    *llr_32++ = simde_mm_extract_epi32(xmm1, 3);
    *llr_32++ = simde_mm_extract_epi32(xmm2, 3);
    rxF_128++;
    ch_mag_128++;
    ch_magb_128++;
  }

  nb_re &= 0x3;

  c16_t *rxDataF = (c16_t *)rxF_128;
  c16_t *ch_mag_tail = (c16_t *)ch_mag_128;
  c16_t *ch_magb_tail = (c16_t *)ch_magb_128;
  c16_t *llr_tail = (c16_t *)llr_32;
  for (int i = 0; i < nb_re; i++) {
    *llr_tail++ = *rxDataF;
    c16_t tmp = saturating_sub(*ch_mag_tail++, *rxDataF++);
    *llr_tail++ = tmp;
    *llr_tail++ = saturating_sub(*ch_magb_tail++, tmp);
  }
}

void nr_256qam_llr(const c16_t *rxdataF_comp,
                   const c16_t *ch_mag,
                   const c16_t *ch_mag2,
                   const c16_t *ch_mag3,
                   int16_t *llr,
                   uint32_t nb_re)
{
#if defined(__riscv) && defined(__riscv_vector)
  nr_256qam_llr_rvv(rxdataF_comp, ch_mag, ch_mag2, ch_mag3, llr, nb_re);
  return;
#endif
  simde__m256i *rxF_256 = (simde__m256i *)rxdataF_comp;
  simde__m256i *llr256 = (simde__m256i *)llr;

  simde__m256i *ch_maga = (simde__m256i *)ch_mag;
  simde__m256i *ch_magb = (simde__m256i *)ch_mag2;
  simde__m256i *ch_magc = (simde__m256i *)ch_mag3;
#ifndef USE_128BIT
  for (int i = 0; i < (nb_re >> 3); i++) {
    // registers of even index in xmm0-> |y_R|, registers of odd index in xmm0-> |y_I|
    simde__m256i xmm0 = protected_abs256(*rxF_256);
    // registers of even index in xmm0-> |y_R|-|h|^2, registers of odd index in xmm0-> |y_I|-|h|^2
    xmm0 = simde_mm256_subs_epi16(*ch_maga, xmm0);
    //  xmmtmpD2 contains 16 LLRs
    simde__m256i xmm1 = protected_abs256(xmm0);
    xmm1 = simde_mm256_subs_epi16(*ch_magb, xmm1); // contains 16 LLRs
    simde__m256i xmm2 = protected_abs256(xmm1);
    xmm2 = simde_mm256_subs_epi16(*ch_magc, xmm2); // contains 16 LLRs
    // rxF[i] A0 A1 A2 A3 A4 A5 A6 A7 bits 7,6
    // xmm0   B0 B1 B2 B3 B4 B5 B6 B7 bits 5,4
    // xmm1   C0 C1 C2 C3 C4 C5 C6 C7 bits 3,2
    // xmm2   D0 D1 D2 D3 D4 D5 D6 D7 bits 1,0
    simde__m256i xmm3 = simde_mm256_unpacklo_epi32(*rxF_256, xmm0); // A0 B0 A1 B1 A4 B4 A5 B5
    simde__m256i xmm4 = simde_mm256_unpackhi_epi32(*rxF_256, xmm0); // A2 B2 A3 B3 A6 B6 A7 B7
    simde__m256i xmm5 = simde_mm256_unpacklo_epi32(xmm1, xmm2); // C0 D0 C1 D1 C4 D4 C5 D5
    simde__m256i xmm6 = simde_mm256_unpackhi_epi32(xmm1, xmm2); // C2 D2 C3 D3 C6 D6 C7 D7

    xmm0 = simde_mm256_unpacklo_epi64(xmm3, xmm5); // A0 B0 C0 D0 A4 B4 C4 D4
    xmm1 = simde_mm256_unpackhi_epi64(xmm3, xmm5); // A1 B1 C1 D1 A5 B5 C5 D5
    xmm2 = simde_mm256_unpacklo_epi64(xmm4, xmm6); // A2 B2 C2 D2 A6 B6 C6 D6
    xmm3 = simde_mm256_unpackhi_epi64(xmm4, xmm6); // A3 B3 C3 D3 A7 B7 C7 D7
    simde_mm256_storeu_si256(llr256++, simde_mm256_permute2x128_si256(xmm0, xmm1, 0x20)); // A0 B0 C0 D0 A1 B1 C1 D1
    simde_mm256_storeu_si256(llr256++, simde_mm256_permute2x128_si256(xmm2, xmm3, 0x20)); // A2 B2 C2 D2 A3 B3 C3 D3
    simde_mm256_storeu_si256(llr256++, simde_mm256_permute2x128_si256(xmm0, xmm1, 0x31)); // A4 B4 C4 D4 A5 B5 C5 D5
    simde_mm256_storeu_si256(llr256++, simde_mm256_permute2x128_si256(xmm2, xmm3, 0x31)); // A6 B6 C6 D6 A7 B7 C7 D7
    ch_magc++;
    ch_magb++;
    ch_maga++;
    rxF_256++;
  }

  nb_re &= 0x7;
#endif

  simde__m128i *rxF_128 = (simde__m128i *)rxF_256;
  simde__m128i *llr_128 = (simde__m128i *)llr256;

  simde__m128i *ch_maga_128 = (simde__m128i *)ch_maga;
  simde__m128i *ch_magb_128 = (simde__m128i *)ch_magb;
  simde__m128i *ch_magc_128 = (simde__m128i *)ch_magc;
  for (int i = 0; i < (nb_re >> 2); i++) {
    simde__m128i xmm0, xmm1, xmm2, xmm3, xmm4, xmm5, xmm6;
    // registers of even index in xmm0-> |y_R|, registers of odd index in xmm0-> |y_I|
    xmm0 = protected_abs128(*rxF_128);
    // registers of even index in xmm0-> |y_R|-|h|^2, registers of odd index in xmm0-> |y_I|-|h|^2
    xmm0 = simde_mm_subs_epi16(*ch_maga_128, xmm0);
    xmm1 = protected_abs128(xmm0);
    xmm1 = simde_mm_subs_epi16(*ch_magb_128, xmm1); // contains 8 LLRs
    xmm2 = protected_abs128(xmm1);
    xmm2 = simde_mm_subs_epi16(*ch_magc_128, xmm2); // contains 8 LLRs
    // rxF[i] A0 A1 A2 A3
    // xmm0   B0 B1 B2 B3
    // xmm1   C0 C1 C2 C3
    // xmm2   D0 D1 D2 D3
    xmm3 = simde_mm_unpacklo_epi32(*rxF_128, xmm0); // A0 B0 A1 B1
    xmm4 = simde_mm_unpackhi_epi32(*rxF_128, xmm0); // A2 B2 A3 B3
    xmm5 = simde_mm_unpacklo_epi32(xmm1, xmm2); // C0 D0 C1 D1
    xmm6 = simde_mm_unpackhi_epi32(xmm1, xmm2); // C2 D2 C3 D3

    simde_mm_storeu_si128(llr_128++, simde_mm_unpacklo_epi64(xmm3, xmm5)); // A0 B0 C0 D0
    simde_mm_storeu_si128(llr_128++, simde_mm_unpackhi_epi64(xmm3, xmm5)); // A1 B1 C1 D1
    simde_mm_storeu_si128(llr_128++, simde_mm_unpacklo_epi64(xmm4, xmm6)); // A2 B2 C2 D2
    simde_mm_storeu_si128(llr_128++, simde_mm_unpackhi_epi64(xmm4, xmm6)); // A3 B3 C3 D3

    rxF_128++;
    ch_maga_128++;
    ch_magb_128++;
    ch_magc_128++;
  }

  nb_re &= 0x3;
  c16_t *rxDataF = (c16_t *)rxF_128;
  c16_t *ch_mag_tail = (c16_t *)ch_maga_128;
  c16_t *ch_magb_tail = (c16_t *)ch_magb_128;
  c16_t *ch_magc_tail = (c16_t *)ch_magc_128;
  c16_t *llr_tail = (c16_t *)llr_128;
  for (int i = 0; i < nb_re; i++) {
    c16_t tmp = *rxDataF++;
    *llr_tail++ = tmp;
    c16_t tmp1 = saturating_sub(*ch_mag_tail++, tmp);
    *llr_tail++ = tmp1;
    c16_t tmp2 = saturating_sub(*ch_magb_tail++, tmp1);
    *llr_tail++ = tmp2;
    *llr_tail++ = saturating_sub(*ch_magc_tail++, tmp2);
  }
}
