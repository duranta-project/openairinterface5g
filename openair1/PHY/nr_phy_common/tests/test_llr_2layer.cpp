/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 *
 * Unit tests for the 2-layer L-best MIMO soft-output (LLR) kernels.
 *
 * (A) Width equivalence -- the width-parameterized fixed-point SIMD kernels must
 *     be BIT-IDENTICAL across widths: w128 (SSE->NEON) == w256 (AVX2) == w512
 *     (AVX-512, when compiled in). This is the primary regression guard for the
 *     width parameterization and the AVX-512 port: one source, all widths equal.
 *
 * (B) Fidelity vs the float reference model (nr_qam{64,256}_llr_2layer_lbest):
 *     the fixed-point kernel must track the float L-best within a bounded best-fit
 *     residual and sign agreement -- the same methodology as OAI_LBEST_DBG. This
 *     catches structural/scale/sign regressions against the analytical model.
 */
#include "gtest/gtest.h"
#include <stdint.h>
#include <array>
#include <complex>
#include <vector>
#include <cstring>
#include <cstdlib>

extern "C" {
#include "openair1/PHY/TOOLS/tools_defs.h"
#include "openair1/PHY/nr_phy_common/inc/nr_compute_llr.h" // nr_lbest_wide_re

// Float reference L-best (float internally, int16 out). L = candidate count
// (L>=full reproduces the exact max-log ML search); seed_lambda unused here.
void nr_qam64_llr_2layer_lbest(c16_t *, c16_t *, c16_t *, c16_t *, int16_t *, c16_t *, uint32_t, int, float);
void nr_qam256_llr_2layer_lbest(c16_t *, c16_t *, c16_t *, c16_t *, int16_t *, c16_t *, uint32_t, int, float);

// 16QAM exact ML, fixed point
void nr_qam16_llr_2layer_simd_w128(const c16_t *, const c16_t *, const c16_t *, const c16_t *, int16_t *, const c16_t *, uint32_t);
void nr_qam16_llr_2layer_simd_w256(const c16_t *, const c16_t *, const c16_t *, const c16_t *, int16_t *, const c16_t *, uint32_t);
// Width-specific fixed-point SIMD kernels (last arg = candidate pattern).
void nr_qam64_llr_2layer_lbest_q15_simd_w128(c16_t *, c16_t *, c16_t *, c16_t *, int16_t *, c16_t *, uint32_t, int, float);
void nr_qam64_llr_2layer_lbest_q15_simd_w256(c16_t *, c16_t *, c16_t *, c16_t *, int16_t *, c16_t *, uint32_t, int, float);
void nr_qam256_llr_2layer_lbest_q15_simd_w128(c16_t *, c16_t *, c16_t *, c16_t *, int16_t *, c16_t *, uint32_t, int, float);
void nr_qam256_llr_2layer_lbest_q15_simd_w256(c16_t *, c16_t *, c16_t *, c16_t *, int16_t *, c16_t *, uint32_t, int, float);
void nr_qam256_llr_2layer_lbest_f32_simd_w128(c16_t *, c16_t *, c16_t *, c16_t *, int16_t *, c16_t *, uint32_t, int, float);
void nr_qam64_llr_2layer_lbest_f32_simd_w128(c16_t *, c16_t *, c16_t *, c16_t *, int16_t *, c16_t *, uint32_t, int, float);
void nr_qam256_llr_2layer_lbest_f32_simd_w256(c16_t *, c16_t *, c16_t *, c16_t *, int16_t *, c16_t *, uint32_t, int, float);
void nr_qam64_llr_2layer_lbest_f32_simd_w256(c16_t *, c16_t *, c16_t *, c16_t *, int16_t *, c16_t *, uint32_t, int, float);
void nr_llr_2layer_mmse_simd_w128(const c16_t *, const c16_t *, const c16_t *, const c16_t *, const c16_t *, int16_t *, uint32_t, int, float);
void nr_llr_2layer_mmse_simd_w256(const c16_t *, const c16_t *, const c16_t *, const c16_t *, const c16_t *, int16_t *, uint32_t, int, float);
void nr_llr_2layer_mmse_ref(const c16_t *, const c16_t *, const c16_t *, const c16_t *, const c16_t *, int16_t *, uint32_t, int, float);
void nr_mrc_1layer(uint32_t, int, const c16_t *, const c16_t *, c16_t, int, int, c16_t *, c16_t *, c16_t *, c16_t *);
void nr_inner_rx(uint32_t,
                 uint32_t,
                 int,
                 int,
                 const uint8_t *,
                 c16_t *,
                 c16_t *,
                 c16_t,
                 int,
                 int,
                 float,
                 int16_t **,
                 const int16_t *,
                 int16_t *);
#if defined(NR_LBEST_F16)
#include "openair1/PHY/nr_phy_common/src/nr_lbest_f16.h"
#endif
#if defined(__AVX512BW__) && defined(__AVX512VL__) && defined(__AVX512F__)
void nr_qam64_llr_2layer_lbest_q15_simd_w512(c16_t *, c16_t *, c16_t *, c16_t *, int16_t *, c16_t *, uint32_t, int, float);
void nr_qam256_llr_2layer_lbest_q15_simd_w512(c16_t *, c16_t *, c16_t *, c16_t *, int16_t *, c16_t *, uint32_t, int, float);
void nr_qam256_llr_2layer_lbest_f32_simd_w512(c16_t *, c16_t *, c16_t *, c16_t *, int16_t *, c16_t *, uint32_t, int, float);
void nr_qam64_llr_2layer_lbest_f32_simd_w512(c16_t *, c16_t *, c16_t *, c16_t *, int16_t *, c16_t *, uint32_t, int, float);
void nr_llr_2layer_mmse_simd_w512(const c16_t *, const c16_t *, const c16_t *, const c16_t *, const c16_t *, int16_t *, uint32_t, int, float);
void nr_qam16_llr_2layer_simd_w512(const c16_t *, const c16_t *, const c16_t *, const c16_t *, int16_t *, const c16_t *, uint32_t);
#define NRLB_TEST_HAVE_W512 1
#endif
}

#include "common/utils/LOG/log.h"
#include "openair1/PHY/TOOLS/phy_test_tools.hpp"
#include "nr_front_end_ref.h"
#include <random>
#include <cmath>

namespace {

// A plausible 2-layer scenario: matched-filter outputs z0/z1, positive channel
// magnitudes (Pp0/Pp1) and a cross-correlation rho, all in the Q15-ish range the
// kernels operate on. Buffers are padded so the SIMD block loop never over-reads.
struct Inputs2L {
  AlignedVector512<c16_t> s0, s1, mag, magi, rho;
};

Inputs2L gen_inputs(uint32_t nb_re, unsigned seed)
{
  std::mt19937 rng(seed);
  std::uniform_int_distribution<int> sig(-16000, 16000), pos(3000, 16000), rh(-9000, 9000);
  const uint32_t N = nb_re + 64; // pad against the widest (w512, 32-RE) block load
  Inputs2L in;
  in.s0.resize(N);
  in.s1.resize(N);
  in.mag.resize(N);
  in.magi.resize(N);
  in.rho.resize(N);
  for (uint32_t i = 0; i < N; i++) {
    in.s0[i] = {(int16_t)sig(rng), (int16_t)sig(rng)};
    in.s1[i] = {(int16_t)sig(rng), (int16_t)sig(rng)};
    const int16_t p0 = (int16_t)pos(rng), p1 = (int16_t)pos(rng);
    in.mag[i] = {p0, p0}; // ch_mag: real part is the used magnitude (Pp0), replicated
    in.magi[i] = {p1, p1}; // ch_mag_i: interferer magnitude (Pp1)
    in.rho[i] = {(int16_t)rh(rng), (int16_t)rh(rng)};
  }
  return in;
}

// A well-conditioned scenario: each layer carries a clean constellation point
// (z ~= step*level, the matched-filter output at high SNR), low cross-correlation,
// and light noise. Decisions are unambiguous, so the fixed-point kernel and the
// float model agree closely -- the regime where a fidelity bound is meaningful
// (unlike uniform-random streams, which sit on decision boundaries by construction).
// step derives from the seed's level<->z mapping: est = z*sqrt(K)/Pp, Pp = mag*c,
// so z = level*Pp/sqrt(K); with mag=8192 that is ~2048/level for 64QAM (K=42) and
// ~1000/level for 256QAM (K=170).
Inputs2L gen_clean_inputs(uint32_t nb_re, unsigned seed, int maxlvl, int step)
{
  std::mt19937 rng(seed);
  std::uniform_int_distribution<int> lvlIdx(0, maxlvl / 2); // 0..(N/2-1) -> odd levels 1,3,..,maxlvl
  std::uniform_int_distribution<int> noise(-180, 180), sgn(0, 1);
  const int16_t P = 8192;
  auto level = [&]() { return (2 * lvlIdx(rng) + 1) * (sgn(rng) ? 1 : -1); };
  const uint32_t N = nb_re + 64;
  Inputs2L in;
  in.s0.resize(N);
  in.s1.resize(N);
  in.mag.resize(N);
  in.magi.resize(N);
  in.rho.resize(N);
  for (uint32_t i = 0; i < N; i++) {
    in.s0[i] = {(int16_t)(step * level() + noise(rng)), (int16_t)(step * level() + noise(rng))};
    in.s1[i] = {(int16_t)(step * level() + noise(rng)), (int16_t)(step * level() + noise(rng))};
    in.mag[i] = {P, P};
    in.magi[i] = {P, P};
    in.rho[i] = {(int16_t)noise(rng), (int16_t)noise(rng)}; // low correlation
  }
  return in;
}

struct Fit {
  double signDisagree_pct, fitScale, residFrac;
};

// Scale-invariant agreement of a fixed-point kernel output vs the float reference,
// identical to the OAI_LBEST_DBG statistic: best-fit scale a = <p,r>/<r,r>, then
// residual fraction ||p - a r||^2 / ||p||^2, plus the fraction of sign flips.
Fit fit_stats(const int16_t *dut, const int16_t *ref, size_t n)
{
  long sdis = 0;
  double sPR = 0, sRR = 0, sPP = 0;
  for (size_t k = 0; k < n; k++) {
    const double p = dut[k], r = ref[k];
    if ((long)dut[k] * (long)ref[k] < 0)
      sdis++;
    sPR += p * r;
    sRR += r * r;
    sPP += p * p;
  }
  const double a = sRR > 0 ? sPR / sRR : 0;
  const double resid = sPP - 2 * a * sPR + a * a * sRR;
  return {100.0 * (double)sdis / (double)n, a, sPP > 0 ? resid / sPP : 0};
}

// ---- (A) width equivalence ------------------------------------------------

void width_equiv_64qam(uint32_t nb_re, int pattern)
{
  auto in = gen_inputs(nb_re, 0x64ull + nb_re * 131 + pattern);
  const size_t nll = (size_t)nb_re * 6;
  AlignedVector512<int16_t> o128(nll + 64, 0), o256(nll + 64, 0);
  nr_qam64_llr_2layer_lbest_q15_simd_w128(in.s0.data(),
                                          in.s1.data(),
                                          in.mag.data(),
                                          in.magi.data(),
                                          o128.data(),
                                          in.rho.data(),
                                          nb_re,
                                          pattern, 0);
  nr_qam64_llr_2layer_lbest_q15_simd_w256(in.s0.data(),
                                          in.s1.data(),
                                          in.mag.data(),
                                          in.magi.data(),
                                          o256.data(),
                                          in.rho.data(),
                                          nb_re,
                                          pattern, 0);
  EXPECT_EQ(0, memcmp(o128.data(), o256.data(), nll * sizeof(int16_t)))
      << "w128 != w256 (64QAM, nb_re=" << nb_re << ", pat=" << pattern << ")";
#ifdef NRLB_TEST_HAVE_W512
  AlignedVector512<int16_t> o512(nll + 64, 0);
  nr_qam64_llr_2layer_lbest_q15_simd_w512(in.s0.data(),
                                          in.s1.data(),
                                          in.mag.data(),
                                          in.magi.data(),
                                          o512.data(),
                                          in.rho.data(),
                                          nb_re,
                                          pattern, 0);
  EXPECT_EQ(0, memcmp(o128.data(), o512.data(), nll * sizeof(int16_t)))
      << "w128 != w512 (64QAM, nb_re=" << nb_re << ", pat=" << pattern << ")";
#endif
}

void width_equiv_256qam(uint32_t nb_re, int pattern)
{
  auto in = gen_inputs(nb_re, 0x256ull + nb_re * 131 + pattern);
  const size_t nll = (size_t)nb_re * 8;
  AlignedVector512<int16_t> o128(nll + 64, 0), o256(nll + 64, 0);
  nr_qam256_llr_2layer_lbest_q15_simd_w128(in.s0.data(),
                                           in.s1.data(),
                                           in.mag.data(),
                                           in.magi.data(),
                                           o128.data(),
                                           in.rho.data(),
                                           nb_re,
                                           pattern, 0);
  nr_qam256_llr_2layer_lbest_q15_simd_w256(in.s0.data(),
                                           in.s1.data(),
                                           in.mag.data(),
                                           in.magi.data(),
                                           o256.data(),
                                           in.rho.data(),
                                           nb_re,
                                           pattern, 0);
  EXPECT_EQ(0, memcmp(o128.data(), o256.data(), nll * sizeof(int16_t)))
      << "w128 != w256 (256QAM, nb_re=" << nb_re << ", pat=" << pattern << ")";
#ifdef NRLB_TEST_HAVE_W512
  AlignedVector512<int16_t> o512(nll + 64, 0);
  nr_qam256_llr_2layer_lbest_q15_simd_w512(in.s0.data(),
                                           in.s1.data(),
                                           in.mag.data(),
                                           in.magi.data(),
                                           o512.data(),
                                           in.rho.data(),
                                           nb_re,
                                           pattern, 0);
  EXPECT_EQ(0, memcmp(o128.data(), o512.data(), nll * sizeof(int16_t)))
      << "w128 != w512 (256QAM, nb_re=" << nb_re << ", pat=" << pattern << ")";
#endif
}

typedef void (*kern2l_t)(c16_t *, c16_t *, c16_t *, c16_t *, int16_t *, c16_t *, uint32_t, int, float);

// Width equivalence for one kernel family (w128 / w256 / w512 instantiations), any lambda.
void width_equiv(kern2l_t k128, kern2l_t k256, kern2l_t k512, int qm, uint32_t nb_re, int pattern, float lambda, const char *what)
{
  auto in = gen_inputs(nb_re, 0x5EEDu + nb_re * 7 + pattern * 3 + lambda);
  const size_t nll = (size_t)nb_re * qm;
  AlignedVector512<int16_t> o128(nll + 64, 0), o256(nll + 64, 0);
  k128(in.s0.data(), in.s1.data(), in.mag.data(), in.magi.data(), o128.data(), in.rho.data(), nb_re, pattern, lambda);
  k256(in.s0.data(), in.s1.data(), in.mag.data(), in.magi.data(), o256.data(), in.rho.data(), nb_re, pattern, lambda);
  EXPECT_EQ(0, memcmp(o128.data(), o256.data(), nll * sizeof(int16_t)))
      << what << ": w128 != w256 (nb_re=" << nb_re << ", pat=" << pattern << ", lambda=" << lambda << ")";
  if (k512) {
    AlignedVector512<int16_t> o512(nll + 64, 0);
    k512(in.s0.data(), in.s1.data(), in.mag.data(), in.magi.data(), o512.data(), in.rho.data(), nb_re, pattern, lambda);
    EXPECT_EQ(0, memcmp(o128.data(), o512.data(), nll * sizeof(int16_t)))
        << what << ": w128 != w512 (nb_re=" << nb_re << ", pat=" << pattern << ", lambda=" << lambda << ")";
  }
}

#ifdef NRLB_TEST_HAVE_W512
#define NRLB_K512(f) f##_w512
#else
#define NRLB_K512(f) nullptr
#endif

// RE counts that are multiples of 32 -> every width runs pure-SIMD (no scalar
// remainder), so the outputs must be bit-identical.
const std::vector<uint32_t> kMul32 = {32, 64, 96, 320, 3200};

} // namespace

TEST(test_llr_2layer, width_equiv_64qam_pattern0)
{
  for (auto n : kMul32)
    width_equiv_64qam(n, 0);
}
TEST(test_llr_2layer, width_equiv_256qam_pattern1)
{
  for (auto n : kMul32)
    width_equiv_256qam(n, 1);
}
// non-default patterns must be width-exact too
TEST(test_llr_2layer, width_equiv_64qam_other_patterns)
{
  for (int p = 1; p <= 2; p++)
    for (auto n : kMul32)
      width_equiv_64qam(n, p);
}
TEST(test_llr_2layer, width_equiv_256qam_other_patterns)
{
  for (int p : {0, 2, 3})
    for (auto n : kMul32)
      width_equiv_256qam(n, p);
}

// RE counts that are NOT block multiples (>= 32 so every width stays on the SIMD path): the
// last block is overlapped, so the widths must still be bit-identical. 1272/3276 = 106/273 PRB.
const std::vector<uint32_t> kRagged = {33, 100, 1272, 3276};

TEST(test_llr_2layer, width_equiv_ragged_lengths)
{
  for (auto n : kRagged) {
    for (int p = 0; p <= 2; p++)
      width_equiv_64qam(n, p);
    for (int p : {0, 1, 2, 3})
      width_equiv_256qam(n, p);
  }
}

// The overlapped last block must give exactly the LLRs of an aligned run over a longer buffer.
TEST(test_llr_2layer, overlapped_tail_matches_aligned)
{
  const uint32_t n = 3276, na = 3280; // na: multiple of 16
  auto in = gen_inputs(na, 0x7A11);
  AlignedVector512<int16_t> a((size_t)na * 8 + 64, 0), b((size_t)na * 8 + 64, 0);
  nr_qam64_llr_2layer_lbest_q15_simd_w256(in.s0.data(),
                                          in.s1.data(),
                                          in.mag.data(),
                                          in.magi.data(),
                                          a.data(),
                                          in.rho.data(),
                                          na,
                                          0, 0);
  nr_qam64_llr_2layer_lbest_q15_simd_w256(in.s0.data(), in.s1.data(), in.mag.data(), in.magi.data(), b.data(), in.rho.data(), n, 0, 0);
  EXPECT_EQ(0, memcmp(a.data(), b.data(), (size_t)n * 6 * sizeof(int16_t))) << "64QAM overlapped tail";
  nr_qam256_llr_2layer_lbest_q15_simd_w256(in.s0.data(),
                                           in.s1.data(),
                                           in.mag.data(),
                                           in.magi.data(),
                                           a.data(),
                                           in.rho.data(),
                                           na,
                                           1, 0);
  nr_qam256_llr_2layer_lbest_q15_simd_w256(in.s0.data(),
                                           in.s1.data(),
                                           in.mag.data(),
                                           in.magi.data(),
                                           b.data(),
                                           in.rho.data(),
                                           n,
                                           1, 0);
  EXPECT_EQ(0, memcmp(a.data(), b.data(), (size_t)n * 8 * sizeof(int16_t))) << "256QAM overlapped tail";
}

// Non-zero seed regularization (MMSE seed) and the fp32-metric 64/256QAM kernels must be width-exact too.
TEST(test_llr_2layer, width_equiv_mmse_seed_and_f32)
{
  for (auto n : {32u, 96u, 1272u, 3276u})
    for (float lambda : {0, 37, 900}) {
      width_equiv(nr_qam64_llr_2layer_lbest_q15_simd_w128,
                  nr_qam64_llr_2layer_lbest_q15_simd_w256,
                  NRLB_K512(nr_qam64_llr_2layer_lbest_q15_simd),
                  6, n, 0, lambda, "64QAM int16");
      width_equiv(nr_qam256_llr_2layer_lbest_q15_simd_w128,
                  nr_qam256_llr_2layer_lbest_q15_simd_w256,
                  NRLB_K512(nr_qam256_llr_2layer_lbest_q15_simd),
                  8, n, 1, lambda, "256QAM int16");
      for (int p : {1, 3})
        width_equiv(nr_qam64_llr_2layer_lbest_f32_simd_w128,
                    nr_qam64_llr_2layer_lbest_f32_simd_w256,
                    NRLB_K512(nr_qam64_llr_2layer_lbest_f32_simd),
                    6, n, p, lambda, "64QAM fp32");
      for (int p : {1, 3})
        width_equiv(nr_qam256_llr_2layer_lbest_f32_simd_w128,
                    nr_qam256_llr_2layer_lbest_f32_simd_w256,
                    NRLB_K512(nr_qam256_llr_2layer_lbest_f32_simd),
                    8, n, p, lambda, "256QAM fp32");
    }
}

// ---- (B) fidelity vs the float reference model ----------------------------

TEST(test_llr_2layer, fidelity_vs_float_64qam)
{
  const uint32_t nb_re = 3200;
  auto in = gen_clean_inputs(nb_re, 0xF64, 7, 2048);
  AlignedVector512<int16_t> dut((size_t)nb_re * 6 + 64, 0), ref((size_t)nb_re * 6 + 64, 0);
  nr_qam64_llr_2layer_lbest_q15_simd_w256(in.s0.data(),
                                          in.s1.data(),
                                          in.mag.data(),
                                          in.magi.data(),
                                          dut.data(),
                                          in.rho.data(),
                                          nb_re,
                                          0, 0);
  nr_qam64_llr_2layer_lbest(in.s0.data(), in.s1.data(), in.mag.data(), in.magi.data(), ref.data(), in.rho.data(), nb_re, 64, 0.0f);
  Fit f = fit_stats(dut.data(), ref.data(), (size_t)nb_re * 6);
  fprintf(stderr,
          "[  FIT  ] 64QAM  signDisagree=%.3f%% fitScale=%.3f residFrac=%.3f\n",
          f.signDisagree_pct,
          f.fitScale,
          f.residFrac);
  EXPECT_LT(f.signDisagree_pct, 1.0) << "too many LLR sign flips vs float model";
  EXPECT_GT(f.fitScale, 0.2) << "kernel output not positively correlated with the model";
  EXPECT_LT(f.residFrac, 0.40) << "post-scale residual too large vs float model";
}

TEST(test_llr_2layer, fidelity_vs_float_256qam)
{
  const uint32_t nb_re = 3200;
  auto in = gen_clean_inputs(nb_re, 0xF256, 15, 1000);
  AlignedVector512<int16_t> dut((size_t)nb_re * 8 + 64, 0), ref((size_t)nb_re * 8 + 64, 0);
  nr_qam256_llr_2layer_lbest_q15_simd_w256(in.s0.data(),
                                           in.s1.data(),
                                           in.mag.data(),
                                           in.magi.data(),
                                           dut.data(),
                                           in.rho.data(),
                                           nb_re,
                                           1, 0);
  nr_qam256_llr_2layer_lbest(in.s0.data(),
                             in.s1.data(),
                             in.mag.data(),
                             in.magi.data(),
                             ref.data(),
                             in.rho.data(),
                             nb_re,
                             256,
                             0.0f);
  Fit f = fit_stats(dut.data(), ref.data(), (size_t)nb_re * 8);
  fprintf(stderr,
          "[  FIT  ] 256QAM signDisagree=%.3f%% fitScale=%.3f residFrac=%.3f\n",
          f.signDisagree_pct,
          f.fitScale,
          f.residFrac);
  EXPECT_LT(f.signDisagree_pct, 1.0) << "too many LLR sign flips vs float model";
  EXPECT_GT(f.fitScale, 0.2) << "kernel output not positively correlated with the model";
  EXPECT_LT(f.residFrac, 0.40) << "post-scale residual too large vs float model";
}

// The fp32-metric 64QAM kernel follows the float reference term by term (full grid vs L = 64).
TEST(test_llr_2layer, fidelity_vs_float_64qam_f32)
{
  const uint32_t nb_re = 3200;
  for (float lambda : {0.0f, 200.0f}) {
    auto in = gen_inputs(nb_re, 0x64F3u + (unsigned)lambda);
    AlignedVector512<int16_t> dut((size_t)nb_re * 6 + 64, 0), ref((size_t)nb_re * 6 + 64, 0);
    nr_qam64_llr_2layer_lbest_f32_simd_w256(in.s0.data(), in.s1.data(), in.mag.data(), in.magi.data(), dut.data(), in.rho.data(), nb_re, 3, lambda);
    nr_qam64_llr_2layer_lbest(in.s0.data(), in.s1.data(), in.mag.data(), in.magi.data(), ref.data(), in.rho.data(), nb_re, 64, lambda);
    long maxd = 0;
    for (size_t k = 0; k < (size_t)nb_re * 6; k++)
      maxd = std::max(maxd, labs((long)dut[k] - ref[k]));
    Fit f = fit_stats(dut.data(), ref.data(), (size_t)nb_re * 6);
    fprintf(stderr, "[  FIT  ] 64QAM fp32 full, lambda=%.0f: signDisagree=%.4f%% max|diff|=%ld\n", lambda, f.signDisagree_pct, maxd);
    EXPECT_LT(f.signDisagree_pct, 0.01) << "fp32 64QAM kernel diverges from the float reference";
    EXPECT_LE(maxd, 1) << "fp32 64QAM kernel diverges from the float reference by more than rounding";
  }
}

// The fp32-metric 256QAM kernel follows the float reference term by term: on unconstrained inputs (bits
// on decision boundaries included) the full search must agree with the full float search to rounding.
TEST(test_llr_2layer, fidelity_vs_float_256qam_f32)
{
  const uint32_t nb_re = 3200;
  for (float lambda : {0, 200}) {
    auto in = gen_inputs(nb_re, 0xF32u + lambda);
    AlignedVector512<int16_t> dut((size_t)nb_re * 8 + 64, 0), ref((size_t)nb_re * 8 + 64, 0);
    nr_qam256_llr_2layer_lbest_f32_simd_w256(in.s0.data(), in.s1.data(), in.mag.data(), in.magi.data(), dut.data(), in.rho.data(), nb_re, 3, lambda);
    nr_qam256_llr_2layer_lbest(in.s0.data(), in.s1.data(), in.mag.data(), in.magi.data(), ref.data(), in.rho.data(), nb_re, 256, (float)lambda);
    long maxd = 0;
    for (size_t k = 0; k < (size_t)nb_re * 8; k++)
      maxd = std::max(maxd, labs((long)dut[k] - ref[k]));
    Fit f = fit_stats(dut.data(), ref.data(), (size_t)nb_re * 8);
    fprintf(stderr, "[  FIT  ] 256QAM fp32 full, lambda=%.0f: signDisagree=%.4f%% max|diff|=%ld\n", lambda, f.signDisagree_pct, maxd);
    EXPECT_LT(f.signDisagree_pct, 0.01) << "fp32 kernel diverges from the float reference";
    EXPECT_LE(maxd, 1) << "fp32 kernel diverges from the float reference by more than rounding";
  }
}

// A physically consistent 2x2 Gram (|rho|^2 <= 0.64 P0 P1) for the 2-layer MMSE: mag / magi carry the diagonal
// (real part), z0 / z1 the matched-filter outputs of random constellation-scale symbols.
Inputs2L gen_gram_inputs(uint32_t nb_re, unsigned seed)
{
  std::mt19937 rng(seed);
  std::uniform_real_distribution<double> pw(2000, 16000), u(-1, 1), z(-6000, 6000);
  const uint32_t N = nb_re + 64;
  Inputs2L in;
  in.s0.resize(N);
  in.s1.resize(N);
  in.mag.resize(N);
  in.magi.resize(N);
  in.rho.resize(N);
  for (uint32_t i = 0; i < N; i++) {
    const double p0 = pw(rng), p1 = pw(rng), r = 0.8 * sqrt(p0 * p1);
    in.mag[i] = {(int16_t)p0, 0};
    in.magi[i] = {(int16_t)p1, 0};
    in.rho[i] = {(int16_t)(r * u(rng) * 0.7), (int16_t)(r * u(rng) * 0.7)};
    in.s0[i] = {(int16_t)z(rng), (int16_t)z(rng)};
    in.s1[i] = {(int16_t)z(rng), (int16_t)z(rng)};
  }
  return in;
}

// 2-layer L = 1 (linear MMSE): all int16 widths bit-identical (any input), and within rounding of the scalar float
// reference on physical Gram matrices, for every modulation, block-multiple and ragged lengths, with and without the
// noise term; the FP16 kernel (64/256QAM) within the FP16 rounding.
TEST(test_llr_2layer, mmse_widths_and_reference)
{
  for (int qm : {2, 4, 6, 8})
    for (uint32_t n : {33u, 96u, 1272u, 3276u})
      for (float lambda : {0, 300}) {
        auto in = gen_gram_inputs(n, 0xA11u + qm * 7 + n + lambda);
        const size_t nll = (size_t)n * qm;
        AlignedVector512<int16_t> o128(nll + 64, 0), o256(nll + 64, 0), ref(nll + 64, 0);
        nr_llr_2layer_mmse_simd_w128(in.s0.data(), in.s1.data(), in.mag.data(), in.magi.data(), in.rho.data(), o128.data(), n, qm, lambda);
        nr_llr_2layer_mmse_simd_w256(in.s0.data(), in.s1.data(), in.mag.data(), in.magi.data(), in.rho.data(), o256.data(), n, qm, lambda);
        nr_llr_2layer_mmse_ref(in.s0.data(), in.s1.data(), in.mag.data(), in.magi.data(), in.rho.data(), ref.data(), n, qm, lambda);
        EXPECT_EQ(0, memcmp(o128.data(), o256.data(), nll * sizeof(int16_t))) << "MMSE w128 != w256, Qm=" << qm << " n=" << n;
#ifdef NRLB_TEST_HAVE_W512
        AlignedVector512<int16_t> o512(nll + 64, 0);
        nr_llr_2layer_mmse_simd_w512(in.s0.data(), in.s1.data(), in.mag.data(), in.magi.data(), in.rho.data(), o512.data(), n, qm, lambda);
        EXPECT_EQ(0, memcmp(o128.data(), o512.data(), nll * sizeof(int16_t))) << "MMSE w128 != w512, Qm=" << qm << " n=" << n;
#endif
        long maxd = 0;
        for (size_t k = 0; k < nll; k++)
          maxd = std::max(maxd, labs((long)o256[k] - ref[k]));
        EXPECT_LE(maxd, 1) << "MMSE SIMD vs reference, Qm=" << qm << " n=" << n << " lambda=" << lambda;
        EXPECT_EQ(0, o256[nll]) << "MMSE store past the end, Qm=" << qm << " n=" << n;
#if defined(NR_LBEST_F16)
        if (qm >= 6 && nr_lbest_f16_enabled()) { // FP16 L = 1 (nr_compute_lbest1_llr on these CPUs): within FP16 rounding
          AlignedVector512<int16_t> o16(nll + 64, 0);
          nr_llr_2layer_lbest1_f16(in.s0.data(), in.s1.data(), in.mag.data(), in.magi.data(), o16.data(), in.rho.data(), n, qm, lambda);
          const Fit f = fit_stats(o16.data(), ref.data(), nll);
          EXPECT_LT(f.signDisagree_pct, 0.1) << "FP16 L = 1, Qm=" << qm << " n=" << n << " lambda=" << lambda;
          EXPECT_NEAR(f.fitScale, 1.0, 0.005) << "FP16 L = 1, Qm=" << qm << " n=" << n << " lambda=" << lambda;
          EXPECT_LT(f.residFrac, 0.002) << "FP16 L = 1, Qm=" << qm << " n=" << n << " lambda=" << lambda;
          EXPECT_EQ(0, o16[nll]) << "FP16 L = 1 store past the end, Qm=" << qm << " n=" << n;
        }
#endif
      }
}

// 2-layer L-best adaptive window (fp32 kernels, pattern 1): an RE below NR_LBEST_WIDE_SINR* (nr_lbest_wide_re) gets
// exactly the full-grid LLRs (pattern 3), every other RE exactly the 3x3-window LLRs, per RE whatever its neighbours.
TEST(test_llr_2layer, lbest_adaptive_window)
{
  typedef void (*kern_t)(c16_t *, c16_t *, c16_t *, c16_t *, int16_t *, c16_t *, uint32_t, int, float);
  const struct {
    int nb;
    kern_t k[3];
  } cfg[] = {{3, {nr_qam64_llr_2layer_lbest_f32_simd_w128, nr_qam64_llr_2layer_lbest_f32_simd_w256, NRLB_K512(nr_qam64_llr_2layer_lbest_f32_simd)}},
             {4, {nr_qam256_llr_2layer_lbest_f32_simd_w128, nr_qam256_llr_2layer_lbest_f32_simd_w256, NRLB_K512(nr_qam256_llr_2layer_lbest_f32_simd)}}};
  const uint32_t n = 1272;
  for (const auto &c : cfg)
    for (float lambda : {0.0f, 300.0f}) {
      const int qm = 2 * c.nb;
      const float psc = c.nb == 3 ? 6.48074069840786f / 4 : 13.038404810405298f / 8; // cm -> ||h||^2
      // ~30% of the REs nearly singular (|rho|^2 ~ 0.99 P0 P1), the others well conditioned (|rho|^2 ~ 0.1 P0 P1)
      std::mt19937 rng(0xADA9u + c.nb + (unsigned)lambda);
      std::uniform_real_distribution<double> pw(2000, 16000), ph(0, 2 * M_PI), u(0, 1), z(-12000, 12000);
      Inputs2L in;
      for (auto *v : {&in.s0, &in.s1, &in.mag, &in.magi, &in.rho})
        v->resize(n + 64);
      for (uint32_t i = 0; i < n + 64; i++) {
        const double p0 = pw(rng), p1 = pw(rng), a = (u(rng) < 0.3 ? 0.995 : 0.3) * sqrt(p0 * p1) * psc, t = ph(rng);
        in.mag[i] = {(int16_t)p0, (int16_t)p0};
        in.magi[i] = {(int16_t)p1, (int16_t)p1};
        in.rho[i] = {(int16_t)(a * cos(t)), (int16_t)(a * sin(t))};
        in.s0[i] = {(int16_t)z(rng), (int16_t)z(rng)};
        in.s1[i] = {(int16_t)z(rng), (int16_t)z(rng)};
      }
      auto wide = [&](const Inputs2L &x, uint32_t i) {
        return nr_lbest_wide_re(x.mag[i].r * psc, x.magi[i].r * psc, x.rho[i].r, x.rho[i].i, lambda, c.nb);
      };
      // the same REs with every wide one replaced by a well-conditioned RE: the pure 3x3-window result
      uint32_t good = 0;
      while (wide(in, good))
        good++;
      Inputs2L nw = in;
      uint32_t nwide = 0;
      for (uint32_t i = 0; i < n; i++)
        if (wide(in, i)) {
          nwide++;
          nw.s0[i] = in.s0[good];
          nw.s1[i] = in.s1[good];
          nw.mag[i] = in.mag[good];
          nw.magi[i] = in.magi[good];
          nw.rho[i] = in.rho[good];
        }
      ASSERT_GT(nwide, n / 10) << "test inputs: too few wide REs";
      ASSERT_LT(nwide, n / 2) << "test inputs: too many wide REs";
      for (int w = 0; w < 3; w++) {
        if (!c.k[w])
          continue;
        AlignedVector512<int16_t> ad((size_t)n * qm + 64, 0), fu((size_t)n * qm + 64, 0), win((size_t)n * qm + 64, 0);
        c.k[w](in.s0.data(), in.s1.data(), in.mag.data(), in.magi.data(), ad.data(), in.rho.data(), n, 1, lambda);
        c.k[w](in.s0.data(), in.s1.data(), in.mag.data(), in.magi.data(), fu.data(), in.rho.data(), n, 3, lambda);
        c.k[w](nw.s0.data(), nw.s1.data(), nw.mag.data(), nw.magi.data(), win.data(), nw.rho.data(), n, 1, lambda);
        uint32_t bad = 0;
        for (uint32_t i = 0; i < n; i++)
          bad += memcmp(&ad[i * qm], wide(in, i) ? &fu[i * qm] : &win[i * qm], qm * sizeof(int16_t)) != 0;
        EXPECT_EQ(0u, bad) << "adaptive window, Qm=" << qm << " width " << (128 << w) << " lambda=" << lambda;
      }
    }
}

// End to end from the transmitted QPSK symbols on noiseless flat 2x2 i.i.d. Rayleigh channels: production channel
// compensation (MRC + Gram) at the gNB's 2-layer input level (nr_2layer_log2_maxh of the strongest antenna / layer
// energy), then the MMSE and ML receivers; every LLR sign must match its transmitted bit (positive LLR: positive axis).
// Near-singular draws are skipped: there the MMSE is legitimately wrong. A layer far weaker than the one that sets the
// input level is quantized to a few LSBs, so LLRs within +-2 of zero count as erasures, not errors.
// 2-layer QPSK against the exhaustive max-log search, on 2 x 2 Rayleigh channels where the interferer decides many bits
TEST(test_llr_2layer, qpsk_exact_max_log)
{
  const uint32_t n = 20000;
  std::mt19937 rng(0x9B5Cu);
  std::normal_distribution<double> g(0, M_SQRT1_2);
  AlignedVector512<c16_t> z0(n + 64), z1(n + 64), rho(n + 64);
  AlignedVector512<int16_t> llr(2 * (n + 64));
  auto q = [](std::complex<double> x) { return (c16_t){(int16_t)lrint(1000 * x.real()), (int16_t)lrint(1000 * x.imag())}; };
  auto qpsk = [](int b) { return std::complex<double>(b & 1 ? -M_SQRT1_2 : M_SQRT1_2, b & 2 ? -M_SQRT1_2 : M_SQRT1_2); };
  for (uint32_t i = 0; i < n; i++) {
    std::complex<double> a = 0, b = 0, c = 0;
    const std::complex<double> x0 = qpsk(rng()), x1 = qpsk(rng());
    for (int r = 0; r < 2; r++) {
      const std::complex<double> h0(g(rng), g(rng)), h1(g(rng), g(rng)), w(0.2 * g(rng), 0.2 * g(rng));
      const std::complex<double> y = h0 * x0 + h1 * x1 + w;
      a += conj(h0) * y;
      b += conj(h1) * y;
      c += conj(h0) * h1;
    }
    z0[i] = q(a);
    z1[i] = q(b);
    rho[i] = q(c);
  }
  nr_qpsk_llr_2layer(z0.data(), z1.data(), llr.data(), rho.data(), n);
  for (uint32_t i = 0; i < n; i++) {
    double m[2][2] = {{-1e9, -1e9}, {-1e9, -1e9}}; // [I / Q bit][value]
    const std::complex<double> y0(z0[i].r, z0[i].i), y1(z1[i].r, z1[i].i), c(rho[i].r, rho[i].i);
    for (int s0 = 0; s0 < 4; s0++)
      for (int s1 = 0; s1 < 4; s1++) {
        const std::complex<double> x0 = qpsk(s0), x1 = qpsk(s1);
        const double metric = (conj(x0) * y0 + conj(x1) * y1 - conj(x0) * c * x1).real();
        for (int k = 0; k < 2; k++)
          m[k][s0 >> k & 1] = std::max(m[k][s0 >> k & 1], metric);
      }
    for (int k = 0; k < 2; k++) // the kernel's metric scale is 1/sqrt(2)
      ASSERT_NEAR(llr[2 * i + k], M_SQRT1_2 * (m[k][0] - m[k][1]), 8) << "RE " << i << " bit " << k;
  }
}

TEST(test_llr_2layer, flat_2x2_qpsk_signs)
{
  const uint32_t n = 256;
  const int nb_rx = 2;
  std::mt19937 rng(0xF1A7u);
  std::normal_distribution<double> g(0, 1500);
  std::uniform_int_distribution<int> bit(0, 1);
  AlignedVector512<c16_t> rxF(nb_rx * n), chF(2 * nb_rx * n), mag(2 * n), magb(2 * n), magc(2 * n), comp(2 * n), rho(4 * n);
  AlignedVector512<int16_t> llr0(n * 2 + 64), llr1(n * 2 + 64);
  std::vector<c16_t> x[2] = {std::vector<c16_t>(n), std::vector<c16_t>(n)};
  uint32_t err_mmse = 0, err_ml = 0, zero_mmse = 0, zero_ml = 0, ntrials = 0;
  for (int trial = 0; trial < 200; trial++) {
    double h[2][2][2]; // [rx][layer][re/im]
    for (auto &r : h)
      for (auto &l : r)
        for (auto &c : l)
          c = g(rng);
    double p[2] = {0, 0}, cr = 0, ci = 0;
    int avgs = 0;
    for (int a = 0; a < nb_rx; a++) {
      for (int l = 0; l < 2; l++) {
        const double e = h[a][l][0] * h[a][l][0] + h[a][l][1] * h[a][l][1];
        p[l] += e;
        avgs = std::max(avgs, (int)e);
      }
      cr += h[a][0][0] * h[a][1][0] + h[a][0][1] * h[a][1][1];
      ci += h[a][0][0] * h[a][1][1] - h[a][0][1] * h[a][1][0];
    }
    if ((cr * cr + ci * ci) / (p[0] * p[1]) > 0.9)
      continue;
    ntrials++;
    const int shift = nr_2layer_log2_maxh(avgs, 2, true) + nr_ml_llr_maxh_off(2, 0);
    for (uint32_t i = 0; i < n; i++)
      for (int l = 0; l < 2; l++)
        x[l][i] = {(int16_t)(bit(rng) ? -1 : 1), (int16_t)(bit(rng) ? -1 : 1)};
    for (int a = 0; a < nb_rx; a++)
      for (uint32_t i = 0; i < n; i++) {
        double yr = 0, yi = 0;
        for (int l = 0; l < 2; l++) {
          chF[(l * nb_rx + a) * n + i] = {(int16_t)lrint(h[a][l][0]), (int16_t)lrint(h[a][l][1])};
          yr += M_SQRT1_2 * (h[a][l][0] * x[l][i].r - h[a][l][1] * x[l][i].i);
          yi += M_SQRT1_2 * (h[a][l][0] * x[l][i].i + h[a][l][1] * x[l][i].r);
        }
        rxF[a * n + i] = {(int16_t)lrint(yr), (int16_t)lrint(yi)};
      }
    c16_t *rxComp[2] = {comp.data(), comp.data() + n};
    nr_front_end_ref(n,
                     nb_rx,
                     2,
                     rxF.data(),
                     chF.data(),
                     {32767, 0},
                     2,
                     shift,
                     comp.data(),
                     mag.data(),
                     magb.data(),
                     magc.data(),
                     rho.data());
    c16_t *r00 = rho.data(), *r01 = rho.data() + n, *r10 = rho.data() + 2 * n, *r11 = rho.data() + 3 * n;
    const float lambda = nr_2layer_seed_lambda(100, shift);
    // |LLR| <= 2: erasure (quantization level), not an error
    auto count = [&](uint32_t &err, uint32_t &zero) {
      for (uint32_t i = 0; i < n; i++)
        for (int l = 0; l < 2; l++) {
          const int16_t *o = (l ? llr1.data() : llr0.data()) + 2 * i;
          const int16_t tx[2] = {x[l][i].r, x[l][i].i};
          for (int k = 0; k < 2; k++) {
            zero += abs(o[k]) <= 2;
            err += abs(o[k]) > 2 && (o[k] > 0) != (tx[k] > 0);
          }
        }
    };
    nr_compute_lbest1_llr(rxComp[0], rxComp[1], r00, r01, r10, r11, llr0.data(), llr1.data(), n, 2, 2, lambda);
    count(err_mmse, zero_mmse);
    nr_compute_ML_llr(rxComp[0], rxComp[1], mag.data(), mag.data() + n, llr0.data(), llr1.data(), r01, r10, n, 2, 0, lambda);
    count(err_ml, zero_ml);
  }
  ASSERT_GT(ntrials, 150u);
  fprintf(stderr, "[  FLAT ] %u channels: erasures ML %u MMSE %u of %u LLRs\n", ntrials, zero_ml, zero_mmse, ntrials * n * 4);
  EXPECT_EQ(0u, err_ml) << "ML";
  EXPECT_EQ(0u, err_mmse) << "MMSE";
}

// 2-layer detector over a whole symbol, on the front end of nr_front_end_ref
void detect_2layer(c16_t *comp,
                   c16_t *maga,
                   c16_t *rho,
                   uint32_t bl,
                   uint32_t n,
                   int qm0,
                   int qm1,
                   int lbest,
                   float lambda,
                   int16_t *llr[2])
{
  if (lbest == NR_LBEST_L1)
    nr_compute_lbest1_llr(comp, comp + bl, rho, rho + bl, rho + 2 * bl, rho + 3 * bl, llr[0], llr[1], n, qm0, qm1, lambda);
  else
    nr_compute_ML_llr(comp, comp + bl, maga, maga + bl, llr[0], llr[1], rho + bl, rho + 2 * bl, n, qm0, lbest, lambda);
}

// The int16 receivers nr_inner_rx of 1 and 2 layers are bit-exact with the scalar front end followed by the detector on the
// whole symbol: tiles, last tile, codeword output, layers of different modulation orders, input levels that saturate.
// nr_mrc_1layer gives the same front end.
TEST(test_llr_2layer, inner_rx_bit_exact)
{
  std::mt19937 rng(0x1717);
  std::normal_distribution<double> g(0, 1);
  const float lambda = 5.0f;
  for (double amp : {500.0, 12000.0})
    for (uint32_t n : {5u, 12u, 24u, 101u, 1272u, 1275u})
      for (int nb_rx : {1, 2, 4})
        for (c16_t cpe : {c16_t{32767, 0}, c16_t{31000, -10600}}) {
          const uint32_t bl = (n + 15) & ~15u;
          const int shift = 8;
          auto rnd = [&]() { return (int16_t)std::lrint(std::max(-32768.0, std::min(32767.0, g(rng) * amp))); };
          AlignedVector512<c16_t> rx(nb_rx * bl), ch(2 * nb_rx * bl);
          for (auto &x : rx)
            x = {rnd(), rnd()};
          for (auto &x : ch)
            x = {rnd(), rnd()};
          AlignedVector512<c16_t> comp(2 * bl + 64), ma(2 * bl + 64), mb(2 * bl + 64), mc(2 * bl + 64), rho(4 * bl + 64);
          AlignedVector512<c16_t> z(bl), a(bl), b(bl), c(bl);
          AlignedVector512<int16_t> r0((bl + 32) * 8), r1((bl + 32) * 8), o0((bl + 32) * 8), o1((bl + 32) * 8), cw((bl + 32) * 16);
          int16_t *ref[2] = {r0.data(), r1.data()}, *out[2] = {o0.data(), o1.data()};
          std::vector<int16_t> scr(n * 16);
          for (auto &x : scr)
            x = rng() & 1 ? 1 : -1;
          for (int qm : {2, 4, 6, 8}) {
            const auto what = [&](int nl, int qm1, int lbest) {
              return testing::Message() << nl << " layers Qm " << qm << "," << qm1 << " lbest " << lbest << " n " << n << " rx "
                                        << nb_rx << " amp " << amp << " cpe " << cpe.i;
            };
            nr_front_end_ref(bl,
                             nb_rx,
                             2,
                             rx.data(),
                             ch.data(),
                             cpe,
                             qm,
                             shift,
                             comp.data(),
                             ma.data(),
                             mb.data(),
                             mc.data(),
                             rho.data());
            nr_mrc_1layer(bl, nb_rx, rx.data(), ch.data(), cpe, qm, shift, z.data(), a.data(), b.data(), c.data());
            const size_t row = bl * sizeof(c16_t);
            EXPECT_EQ(0, memcmp(z.data(), comp.data(), row)) << what(1, 0, 0);
            EXPECT_TRUE(qm < 4 || !memcmp(a.data(), ma.data(), row)) << what(1, 0, 0);
            EXPECT_TRUE(qm < 6 || !memcmp(b.data(), mb.data(), row)) << what(1, 0, 0);
            EXPECT_TRUE(qm < 8 || !memcmp(c.data(), mc.data(), row)) << what(1, 0, 0);

            nr_compute_llr(comp.data(), ma.data(), mb.data(), mc.data(), ref[0], n, 0, qm);
            const uint8_t same[2] = {(uint8_t)qm, (uint8_t)qm};
            nr_inner_rx(n, bl, nb_rx, 1, same, rx.data(), ch.data(), cpe, shift, 0, 0, out, nullptr, nullptr);
            EXPECT_EQ(0, memcmp(ref[0], out[0], n * qm * sizeof(int16_t))) << what(1, 0, 0);
            nr_inner_rx(n, bl, nb_rx, 1, same, rx.data(), ch.data(), cpe, shift, 0, 0, out, scr.data(), cw.data());
            size_t bad = 0;
            for (uint32_t i = 0; i < n * qm; i++)
              bad += cw[i] != (int16_t)(ref[0][i] * scr[i]);
            EXPECT_EQ(0u, bad) << what(1, 0, 0) << " codeword";

            for (int lbest : {NR_LBEST_ML, NR_LBEST_WINDOW, NR_LBEST_WINDOW_HIRES, NR_LBEST_L1})
              for (int qm1 : {2, 4, 6, 8}) {
                if (qm1 != qm && lbest != NR_LBEST_L1)
                  continue;
                if (qm1 == qm && qm >= 6 && nr_lbest_f16_enabled()) // FP16 front end, see fused_f16_units
                  continue;
                detect_2layer(comp.data(), ma.data(), rho.data(), bl, n, qm, qm1, lbest, lambda, ref);
                const uint8_t qms[2] = {(uint8_t)qm, (uint8_t)qm1};
                nr_inner_rx(n, bl, nb_rx, 2, qms, rx.data(), ch.data(), cpe, shift, lbest, lambda, out, nullptr, nullptr);
                EXPECT_EQ(0, memcmp(ref[0], out[0], n * qm * sizeof(int16_t))) << what(2, qm1, lbest) << " layer 0";
                EXPECT_EQ(0, memcmp(ref[1], out[1], n * qm1 * sizeof(int16_t))) << what(2, qm1, lbest) << " layer 1";
                if (qm1 != qm)
                  continue;
                nr_inner_rx(n, bl, nb_rx, 2, qms, rx.data(), ch.data(), cpe, shift, lbest, lambda, out, scr.data(), cw.data());
                bad = 0;
                for (uint32_t i = 0; i < n; i++)
                  for (int l = 0; l < 2; l++)
                    for (int k = 0; k < qm; k++) {
                      const uint32_t o = (2 * i + l) * qm + k;
                      bad += cw[o] != (int16_t)(ref[l][i * qm + k] * scr[o]);
                    }
                EXPECT_EQ(0u, bad) << what(2, qm1, lbest) << " codeword";
              }
          }
        }
}

#if defined(NR_LBEST_F16)

// FP16 seed-centred L-best / full ML against the fp32 kernel (same candidate sets): rounding-level agreement
TEST(test_llr_2layer, f16_close_to_f32)
{
  if (!nr_lbest_f16_enabled())
    GTEST_SKIP() << "no FP16 vector arithmetic";
  const uint32_t n = 3276 + 5; // + a last block overlapping the previous one
  typedef void (*k_t)(c16_t *, c16_t *, c16_t *, c16_t *, int16_t *, c16_t *, uint32_t, int, float);
  struct {
    int qm;
    k_t f32, f16;
  } ks[] = {{6, nr_qam64_llr_2layer_lbest_f32_simd_w128, nr_qam64_llr_2layer_lbest_f16},
            {8, nr_qam256_llr_2layer_lbest_f32_simd_w128, nr_qam256_llr_2layer_lbest_f16}};
  for (auto &k : ks)
    for (int clean : {0, 1})
      for (int pattern : {1, 3})
        for (float lambda : {0.0f, 40.0f}) {
          // random streams on a consistent Gram (|rho|^2 < P0 P1): gen_inputs' independent rho has det < 0 on many REs, where
          // the seed only reflects how each kernel floors det
          Inputs2L in = clean ? gen_clean_inputs(n, 0xF16u + k.qm, k.qm == 6 ? 7 : 15, k.qm == 6 ? 2048 : 1000) : gen_gram_inputs(n, 0xF16u + k.qm);
          AlignedVector512<int16_t> a((size_t)n * k.qm + 64), b((size_t)n * k.qm + 64);
          k.f32(in.s0.data(), in.s1.data(), in.mag.data(), in.magi.data(), a.data(), in.rho.data(), n, pattern, lambda);
          k.f16(in.s0.data(), in.s1.data(), in.mag.data(), in.magi.data(), b.data(), in.rho.data(), n, pattern, lambda);
          const Fit f = fit_stats(b.data(), a.data(), (size_t)n * k.qm);
          fprintf(stderr, "[  F16  ] Qm=%d %s pattern %d lambda %.0f: signDisagree=%.4f%% fitScale=%.4f residFrac=%.5f\n", k.qm,
                  clean ? "clean " : "random", pattern, lambda, f.signDisagree_pct, f.fitScale, f.residFrac);
          const char *what = clean ? "clean" : "random";
          EXPECT_LT(f.signDisagree_pct, 0.05) << "Qm=" << k.qm << " " << what << " pattern " << pattern << " lambda " << lambda;
          EXPECT_NEAR(f.fitScale, 1.0, 0.005) << "Qm=" << k.qm << " " << what << " pattern " << pattern << " lambda " << lambda;
          EXPECT_LT(f.residFrac, 0.001) << "Qm=" << k.qm << " " << what << " pattern " << pattern << " lambda " << lambda;
          // REs are independent: a short call (fewer REs than one block) gives the long call's LLRs
          AlignedVector512<int16_t> d((size_t)5 * k.qm + 64);
          k.f16(in.s0.data(), in.s1.data(), in.mag.data(), in.magi.data(), d.data(), in.rho.data(), 5, pattern, lambda);
          EXPECT_EQ(0, memcmp(b.data(), d.data(), (size_t)5 * k.qm * sizeof(int16_t))) << "short call differs from the long one";
        }
}

// fused FP16 inner RX against the int16 compensation + detector chain (nr_front_end_ref, detect_2layer) on noisy 2-layer channels:
// at a normal input level the same LLR units (best-fit scale ~1) and decisions; at 3x that level, where the int16 MRC
// sums wrap at this output_shift, the FP16 path still decides the MSBs right
TEST(test_llr_2layer, fused_f16_units)
{
  if (!nr_lbest_f16_enabled())
    GTEST_SKIP() << "no FP16 vector arithmetic";
  std::mt19937 rng(0xFE16);
  std::normal_distribution<double> g(0, 1);
  for (double amp : {400.0, 1200.0})
  for (int qm : {6, 8})
    for (int nb_rx : {2, 4})
      for (int lbest : {NR_LBEST_ML, NR_LBEST_WINDOW, NR_LBEST_L1}) {
        const uint32_t n = 1272 + 3, bl = (n + 15) & ~15u;
        const int shift = nb_rx == 2 ? 8 : 9;
        std::vector<int> sgn[2];
        AlignedVector512<c16_t> rx(nb_rx * bl), ch(2 * nb_rx * bl);
        for (uint32_t i = 0; i < n; i++) {
          double h[2][8][2], x[2][2];
          for (int l = 0; l < 2; l++) {
            x[l][0] = (2 * (int)(rng() % (1 << (qm / 2))) - (1 << (qm / 2)) + 1) / (qm == 6 ? 6.48 : 13.04);
            x[l][1] = (2 * (int)(rng() % (1 << (qm / 2))) - (1 << (qm / 2)) + 1) / (qm == 6 ? 6.48 : 13.04);
            sgn[l].push_back(x[l][0] > 0 ? 1 : -1);
            for (int a = 0; a < nb_rx; a++) {
              h[l][a][0] = g(rng) * amp;
              h[l][a][1] = g(rng) * amp;
              ch[(l * nb_rx + a) * bl + i] = {(int16_t)lrint(h[l][a][0]), (int16_t)lrint(h[l][a][1])};
            }
          }
          for (int a = 0; a < nb_rx; a++) {
            double yr = g(rng) * amp * 0.05, yi = g(rng) * amp * 0.05;
            for (int l = 0; l < 2; l++) {
              yr += h[l][a][0] * x[l][0] - h[l][a][1] * x[l][1];
              yi += h[l][a][0] * x[l][1] + h[l][a][1] * x[l][0];
            }
            rx[a * bl + i] = {(int16_t)lrint(yr), (int16_t)lrint(yi)};
          }
        }
        AlignedVector512<c16_t> comp(2 * bl), maga(2 * bl), magb(2 * bl), magc(2 * bl), rho(4 * bl);
        AlignedVector512<int16_t> r0(bl * qm + 64), r1(bl * qm + 64), f0(bl * qm + 64), f1(bl * qm + 64);
        int16_t *ref[2] = {r0.data(), r1.data()};
        nr_front_end_ref(bl,
                         nb_rx,
                         2,
                         rx.data(),
                         ch.data(),
                         {32767, 0},
                         qm,
                         shift,
                         comp.data(),
                         maga.data(),
                         magb.data(),
                         magc.data(),
                         rho.data());
        detect_2layer(comp.data(), maga.data(), rho.data(), bl, n, qm, qm, lbest, 1.0f, ref);
        nr_inner_rx_2layer_f16(n, bl, nb_rx, rx.data(), ch.data(), (c16_t){32767, 0}, qm, lbest, 1.0f, shift, f0.data(), f1.data(), nullptr, nullptr);
        for (int l = 0; l < 2; l++) {
          const Fit f = fit_stats(l ? f1.data() : f0.data(), ref[l], (size_t)n * qm);
          int er = 0, ef = 0;
          for (uint32_t i = 0; i < n; i++) {
            er += (ref[l][i * qm] > 0 ? 1 : -1) != sgn[l][i];
            ef += ((l ? f1 : f0)[i * qm] > 0 ? 1 : -1) != sgn[l][i];
          }
          const char *what = lbest == NR_LBEST_L1 ? "l1" : lbest ? "lbest" : "ml";
          if (amp < 1000) {
            EXPECT_NEAR(f.fitScale, 1.0, 0.01) << "Qm=" << qm << " nb_rx=" << nb_rx << " " << what << " layer " << l;
            EXPECT_LT(f.residFrac, 0.01) << "Qm=" << qm << " nb_rx=" << nb_rx << " " << what << " layer " << l;
            EXPECT_LT(f.signDisagree_pct, 0.5) << "Qm=" << qm << " nb_rx=" << nb_rx << " " << what << " layer " << l;
            EXPECT_LE(ef, er + 5) << "Qm=" << qm << " nb_rx=" << nb_rx << " " << what << " layer " << l;
          } else {
            EXPECT_LT(ef, (int)n / 50) << "high level: Qm=" << qm << " nb_rx=" << nb_rx << " " << what << " layer " << l;
          }
        }
      }
}
#endif

// 16QAM exact ML, scalar model of the fixed-point kernels (one RE): 16-bit saturating sums, mulhi products
namespace {
int sat16(int x)
{
  return std::min(32767, std::max(-32768, x));
}
int wrap16(int x)
{
  return (int16_t)x;
}
int mulhi(int a, int b)
{
  return (a * b) >> 16;
}
void qam16_ml_ref(c16_t z0, c16_t z1, int mag0, int mag1, c16_t rho, int16_t *llr)
{
  const int C1 = 20724, C3 = 31086, A1 = 10362, S = 25905; // 1/sqrt(10) Q16, 3/sqrt(10) Q15, 1/sqrt(10) Q15, sqrt(10)/4 Q15
  auto x1 = [&](int v) { return mulhi(v, C1); };
  auto x3 = [&](int v) { return wrap16(2 * mulhi(v, C3)); };
  // best interfering amplitude of one axis: |psi| a and a^2 |h1|^2
  auto axis = [&](int psi, int &lin, int &sq) {
    psi = wrap16(std::abs(psi));
    const int a = psi < mag1 ? A1 : C3;
    lin = wrap16(2 * mulhi(psi, a));
    sq = wrap16(2 * mulhi(wrap16(2 * mulhi(wrap16(2 * mulhi(a, a)), S)), mag1));
  };
  const int energy[4] = {mulhi(mag0, A1), wrap16(2 * mulhi(mag0, S)), wrap16(2 * mulhi(mag0, S)), wrap16(4 * mulhi(mag0, 23315))};
  int best[4][2];
  for (auto &b : best)
    b[0] = b[1] = -32768;
  // re + j im = desired symbol; amplitude 3 if ar (ai), sign - if sr (si)
  for (int m = 0; m < 16; m++) {
    const int sr = m >> 3, si = (m >> 2) & 1, ar = (m >> 1) & 1, ai = m & 1;
    auto amp = [&](int v, int a) { return a ? x3(v) : x1(v); };
    // u * re + v * im (plus) or u * re - v * im, up to the sign of re; equal amplitudes: the sum is scaled
    auto comb = [&](int u, int v, int au, int av, bool plus, bool scale_sum) {
      if (scale_sum && au == av)
        return amp(sat16(plus ? u + v : u - v), au);
      return sat16(plus ? amp(u, au) + amp(v, av) : amp(u, au) - amp(v, av));
    };
    const bool same = sr == si;
    // psi_r = Re(rho* x) - y1r, psi_i = Im(..) - y1i, both up to a sign
    const int tr = comb(rho.r, rho.i, ar, ai, same, true);
    const int psi_r = sat16(sr ? tr + z1.r : tr - z1.r);
    const int ti = comb(rho.r, rho.i, ai, ar, !same, true);
    const int psi_i = sat16(si ? ti + z1.i : ti - z1.i);
    int lr, li, qr, qi;
    axis(psi_r, lr, qr);
    axis(psi_i, li, qi);
    const int y = comb(z0.r, z0.i, ar, ai, same, false);
    int met = sat16(sat16(lr + li) - sat16(qr + qi));
    met = sat16(sat16(sr ? met - y : met + y) - energy[2 * ar + ai]);
    const int bits[4] = {sr, si, ar, ai};
    for (int b = 0; b < 4; b++)
      best[b][bits[b]] = std::max(best[b][bits[b]], met);
  }
  for (int b = 0; b < 4; b++)
    llr[b] = sat16(best[b][0] - best[b][1]);
}
} // namespace

// All widths equal the scalar model, for every length up to three vectors, without writing past the end
TEST(test_llr_2layer, qam16_ml_widths_and_reference)
{
  std::mt19937 rng(16);
  for (int shift = 0; shift < 12; shift++) { // amplitude, full scale at 0
    for (uint32_t n = 1; n <= 100; n++) {
      AlignedVector512<c16_t> s0(n), s1(n), mag(n), magi(n), rho(n);
      auto v = [&]() { return (int16_t)((int16_t)rng() >> shift); };
      std::vector<int16_t> ref(4 * n);
      for (uint32_t i = 0; i < n; i++) {
        s0[i] = {v(), v()};
        s1[i] = {v(), v()};
        rho[i] = {v(), v()};
        const int16_t m0 = v() & 0x7fff, m1 = v() & 0x7fff;
        mag[i] = {m0, m0};
        magi[i] = {m1, m1};
        qam16_ml_ref(s0[i], s1[i], m0, m1, rho[i], &ref[4 * i]);
      }
      auto check = [&](const char *what, auto f) {
        std::vector<int16_t> out(4 * n + 16, 0x5555);
        f(s0.data(), s1.data(), mag.data(), magi.data(), out.data(), rho.data(), n);
        ASSERT_EQ(0, memcmp(ref.data(), out.data(), 4 * n * sizeof(int16_t))) << what << " n=" << n << " shift=" << shift;
        for (int i = 0; i < 16; i++)
          ASSERT_EQ(0x5555, out[4 * n + i]) << what << " store past the end, n=" << n;
      };
      check("native", nr_qam16_llr_2layer);
      check("w128", nr_qam16_llr_2layer_simd_w128);
      check("w256", nr_qam16_llr_2layer_simd_w256);
#ifdef NRLB_TEST_HAVE_W512
      check("w512", nr_qam16_llr_2layer_simd_w512);
#endif
    }
  }
}

int main(int argc, char **argv)
{
  logInit();
  testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}

