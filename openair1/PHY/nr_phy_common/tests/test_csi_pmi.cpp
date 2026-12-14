/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include <gtest/gtest.h>
#include <complex>
#include <random>
#include <vector>
#include <cstring>
#include "nr_csi_pmi.h"

using cd = std::complex<double>;

// Type I single-panel codebook, written directly from TS 38.214 5.2.2.2.1 (codebookMode 1)
struct Codebook {
  int n1, n2, o1, o2;
  int ports() const
  {
    return 2 * n1 * n2;
  }
  std::vector<cd> v(int l, int m) const
  {
    std::vector<cd> out(n1 * n2);
    for (int a1 = 0; a1 < n1; a1++)
      for (int a2 = 0; a2 < n2; a2++)
        out[a1 * n2 + a2] = std::polar(1.0, 2 * M_PI * l * a1 / (n1 * o1)) * std::polar(1.0, 2 * M_PI * m * a2 / (n2 * o2));
    return out;
  }
  // Table 5.2.2.2.1-3
  void k1k2(int i13, int &k1, int &k2) const
  {
    k1 = k2 = 0;
    if (n1 == 1) {
      return;
    } else if (n2 == 1) {
      k1 = i13 * o1;
    } else if (n1 == n2) {
      k1 = (i13 & 1) * o1;
      k2 = (i13 >> 1) * o2;
    } else {
      const int t1[4] = {0, 1, 0, 2}, t2[4] = {0, 0, 1, 0};
      k1 = t1[i13] * o1;
      k2 = t2[i13] * o2;
    }
  }
  // columns of W, P x rank
  std::vector<std::vector<cd>> W(int rank, const nr_csi_pmi_t &p) const
  {
    const cd phi = std::pow(cd(0, 1), p.i_2);
    const int half = n1 * n2;
    std::vector<std::vector<cd>> w(rank, std::vector<cd>(ports()));
    auto v1 = v(p.i_1_1, p.i_1_2);
    if (rank == 1) {
      for (int i = 0; i < half; i++) {
        w[0][i] = v1[i] / std::sqrt(ports());
        w[0][half + i] = phi * v1[i] / std::sqrt(ports());
      }
      return w;
    }
    int k1, k2;
    k1k2(p.i_1_3, k1, k2);
    auto v2 = v(p.i_1_1 + k1, p.i_1_2 + k2);
    const double s = std::sqrt(2.0 * ports());
    for (int i = 0; i < half; i++) {
      w[0][i] = v1[i] / s;
      w[0][half + i] = phi * v1[i] / s;
      w[1][i] = v2[i] / s;
      w[1][half + i] = -phi * v2[i] / s;
    }
    return w;
  }
  int num_i13() const
  {
    return n1 == 1 ? 1 : (n1 == 2 && n2 == 1) ? 2 : 4;
  }
};

// TS 38.214 Table 5.2.2.1-2
static double cqi_efficiency(int cqi)
{
  static const double se[16] =
      {0, 0.1523, 0.2344, 0.3770, 0.6016, 0.8770, 1.1758, 1.4766, 1.9141, 2.4063, 2.7305, 3.3223, 3.9023, 4.5234, 5.1152, 5.5547};
  return se[cqi];
}

// R = sum over RX antennas of h^H h for channel rows h, scaled to int, num_re identical REs
static std::vector<c64_t> covariance(const std::vector<std::vector<cd>> &H, int num_re, double scale)
{
  const int P = H[0].size();
  std::vector<c64_t> R(P * P);
  for (int i = 0; i < P; i++)
    for (int j = 0; j < P; j++) {
      cd acc = 0;
      for (auto &h : H) {
        // quantize like the c16_t channel estimate
        cd hi(std::round(h[i].real() * scale), std::round(h[i].imag() * scale));
        cd hj(std::round(h[j].real() * scale), std::round(h[j].imag() * scale));
        acc += std::conj(hi) * hj;
      }
      R[i * P + j] = {(int64_t)std::llround(acc.real() * num_re), (int64_t)std::llround(acc.imag() * num_re)};
    }
  return R;
}

struct Config {
  int n1, n2;
};

class CsiPmi : public ::testing::TestWithParam<Config> {
 protected:
  Codebook cb() const
  {
    auto c = GetParam();
    return {c.n1, c.n2, c.n1 > 1 ? 4 : 1, c.n2 > 1 ? 4 : 1};
  }
};

static const uint64_t all_allowed[NR_CSI_SUBSET_WORDS] = {UINT64_MAX, UINT64_MAX, UINT64_MAX, UINT64_MAX};
static const uint64_t none_allowed[NR_CSI_SUBSET_WORDS] = {0};

// A channel matched to a codeword (H = W^H) must select exactly that codeword.
TEST_P(CsiPmi, Rank1MatchedChannel)
{
  const Codebook c = cb();
  for (int l = 0; l < c.n1 * c.o1; l++)
    for (int m = 0; m < c.n2 * c.o2; m++)
      for (int i2 = 0; i2 < 4; i2++) {
        nr_csi_pmi_t want = {(uint8_t)l, (uint8_t)m, 0, (uint8_t)i2};
        auto w = c.W(1, want);
        std::vector<std::vector<cd>> H(1, std::vector<cd>(c.ports()));
        for (int p = 0; p < c.ports(); p++)
          H[0][p] = std::conj(w[0][p]);
        auto R = covariance(H, 10, 4000);
        nr_csi_pmi_t got;
        int sinr;
        ASSERT_TRUE(nr_csi_pmi_type1_single_panel(c.n1, c.n2, 1, R.data(), 10, 100, all_allowed, &got, &sinr));
        EXPECT_EQ(got.i_1_1, l);
        EXPECT_EQ(got.i_1_2, m);
        EXPECT_EQ(got.i_2, i2);
        EXPECT_EQ(got.i_1_3, 0);
      }
}

// With two RX antennas matched to the two columns of a rank-2 codeword, that codeword is selected.
TEST_P(CsiPmi, Rank2MatchedChannel)
{
  const Codebook c = cb();
  for (int l = 0; l < c.n1 * c.o1; l++)
    for (int m = 0; m < c.n2 * c.o2; m++)
      for (int i13 = 0; i13 < c.num_i13(); i13++)
        for (int i2 = 0; i2 < 2; i2++) {
          nr_csi_pmi_t want = {(uint8_t)l, (uint8_t)m, (uint8_t)i13, (uint8_t)i2};
          auto w = c.W(2, want);
          std::vector<std::vector<cd>> H(2, std::vector<cd>(c.ports()));
          for (int r = 0; r < 2; r++)
            for (int p = 0; p < c.ports(); p++)
              H[r][p] = std::conj(w[r][p]);
          auto R = covariance(H, 10, 4000);
          nr_csi_pmi_t got;
          int sinr;
          ASSERT_TRUE(nr_csi_pmi_type1_single_panel(c.n1, c.n2, 2, R.data(), 10, 100, all_allowed, &got, &sinr));
          // Another codeword can span the same space (same log det), so compare the precoded gain
          auto wg = c.W(2, got);
          auto gain = [&](const std::vector<std::vector<cd>> &W) {
            cd g[2][2] = {};
            for (int a = 0; a < 2; a++)
              for (int b = 0; b < 2; b++)
                for (auto &h : H) {
                  cd ha = 0, hb = 0;
                  for (int p = 0; p < c.ports(); p++) {
                    ha += h[p] * W[a][p];
                    hb += h[p] * W[b][p];
                  }
                  g[a][b] += std::conj(ha) * hb;
                }
            const double s = 1e3;
            return ((1.0 + s * g[0][0]) * (1.0 + s * g[1][1]) - s * s * g[0][1] * g[1][0]).real();
          };
          EXPECT_NEAR(gain(wg), gain(w), 1e-3 * gain(w)) << "l " << l << " m " << m << " i13 " << i13 << " i2 " << i2;
          EXPECT_GT(sinr, 0);
        }
}

static bool subset_bit(const uint64_t *subset, int k)
{
  return (subset[k / 64] >> (k % 64)) & 1;
}

// Codebook subset restriction, TS 38.214 Section 5.2.2.2.1: 2 ports a_k per precoder, k = 4 * (rank - 1) + i_2;
// more ports a_k per beam v_lm, k = N2 O2 l + m, and a precoder is allowed if all its beams are
static bool precoder_allowed(const Codebook &c, const uint64_t *subset, int rank, const nr_csi_pmi_t &p)
{
  if (c.ports() == 2)
    return subset_bit(subset, 4 * (rank - 1) + p.i_2);
  auto beam = [&](int l, int m) { return subset_bit(subset, c.n2 * c.o2 * (l % (c.n1 * c.o1)) + m % (c.n2 * c.o2)); };
  if (!beam(p.i_1_1, p.i_1_2))
    return false;
  if (rank == 1)
    return true;
  int k1, k2;
  c.k1k2(p.i_1_3, k1, k2);
  return beam(p.i_1_1 + k1, p.i_1_2 + k2);
}

// Random channels: the selected codeword is the best of an exhaustive search over the reference codebook, restricted
// to the precoders whose beams are all allowed by the codebook subset restriction, and the SINR is the one of that
// codeword.
static void random_channel_is_exhaustive_optimum(const Codebook &c, bool restrict_subset)
{
  std::mt19937 rng(1234);
  std::normal_distribution<double> g(0, 1);
  std::uniform_int_distribution<uint64_t> bits;
  const double noise = 100;
  // the exhaustive search grows as the number of precoders times P^2
  const int trials = c.ports() > 12 ? 8 : 50;
  for (int trial = 0; trial < trials; trial++) {
    std::vector<std::vector<cd>> H(2, std::vector<cd>(c.ports()));
    for (auto &h : H)
      for (auto &x : h)
        x = cd(g(rng), g(rng)) * 0.3;
    // about a quarter of the beams allowed, so that rank 2 pairs are often restricted
    uint64_t subset[NR_CSI_SUBSET_WORDS];
    for (auto &w : subset)
      w = restrict_subset ? bits(rng) & bits(rng) : UINT64_MAX;
    auto R = covariance(H, 1, 4000);
    // reference metric on the same integer covariance
    const int P = c.ports();
    auto Rf = [&](int i, int j) {
      c64_t r = i <= j ? R[i * P + j] : R[j * P + i];
      cd v((double)r.r, (double)r.i);
      return i <= j ? v : std::conj(v);
    };
    auto quad = [&](const std::vector<cd> &a, const std::vector<cd> &b) {
      cd s = 0;
      for (int i = 0; i < P; i++)
        for (int j = 0; j < P; j++)
          s += std::conj(a[i]) * Rf(i, j) * b[j];
      return s;
    };
    auto metric = [&](int rank, const nr_csi_pmi_t &p) {
      auto W = c.W(rank, p);
      if (rank == 1)
        return quad(W[0], W[0]).real();
      cd g11 = quad(W[0], W[0]) / noise, g22 = quad(W[1], W[1]) / noise, g12 = quad(W[0], W[1]) / noise;
      return ((1.0 + g11) * (1.0 + g22) - g12 * std::conj(g12)).real();
    };
    // rank 1: precoded SNR; rank 2: the SINR of the capacity of both layers after an MMSE receiver,
    // SINR_k = 1 / [(I + G)^-1]_kk - 1
    auto sinr_db = [&](int rank, const nr_csi_pmi_t &p) {
      auto W = c.W(rank, p);
      double sinr = quad(W[0], W[0]).real() / noise;
      if (rank == 2) {
        const double g11 = quad(W[0], W[0]).real() / noise, g22 = quad(W[1], W[1]).real() / noise;
        const double det = metric(2, p);
        sinr = std::sqrt(det / (1 + g22) * det / (1 + g11)) - 1;
      }
      return sinr > 1e-3 ? (int)std::lround(10 * std::log10(sinr)) : -30;
    };
    auto allowed = [&](int rank, const nr_csi_pmi_t &p) { return precoder_allowed(c, subset, rank, p); };
    for (int rank = 1; rank <= 2; rank++) {
      double best = -1, second = -1;
      nr_csi_pmi_t best_pmi = {};
      for (int l = 0; l < c.n1 * c.o1; l++)
        for (int m = 0; m < c.n2 * c.o2; m++)
          for (int i13 = 0; i13 < (rank == 1 ? 1 : c.num_i13()); i13++)
            for (int i2 = 0; i2 < (rank == 1 ? 4 : 2); i2++) {
              const nr_csi_pmi_t p = {(uint8_t)l, (uint8_t)m, (uint8_t)i13, (uint8_t)i2};
              if (!allowed(rank, p))
                continue;
              const double x = metric(rank, p);
              if (x > best) {
                second = best;
                best = x;
                best_pmi = p;
              } else {
                second = std::max(second, x);
              }
            }
      nr_csi_pmi_t got;
      int sinr;
      const bool found = nr_csi_pmi_type1_single_panel(c.n1, c.n2, rank, R.data(), 1, noise, subset, &got, &sinr);
      ASSERT_EQ(found, best >= 0) << "trial " << trial << " rank " << rank;
      if (!found)
        continue;
      EXPECT_TRUE(allowed(rank, got)) << "trial " << trial << " rank " << rank;
      EXPECT_NEAR(metric(rank, got), best, 1e-9 * best) << "trial " << trial << " rank " << rank;
      // rank 2 codewords of the same beams can span the same space (equal metric)
      if (second < best * (1 - 1e-6)) {
        EXPECT_EQ(memcmp(&got, &best_pmi, sizeof(got)), 0) << "trial " << trial << " rank " << rank;
      }
      EXPECT_EQ(sinr, sinr_db(rank, got)) << "trial " << trial << " rank " << rank;
      // index ranges match the X1/X2 bit widths of TS 38.212 Table 6.3.1.1.2-1
      EXPECT_LT(got.i_1_1, c.n1 * c.o1);
      EXPECT_LT(got.i_1_2, c.n2 * c.o2);
      EXPECT_LT(got.i_2, rank == 1 ? 4 : 2);
      EXPECT_LT(got.i_1_3, rank == 1 ? 1 : c.num_i13());
    }
  }
}

TEST_P(CsiPmi, RandomChannelIsExhaustiveOptimum)
{
  random_channel_is_exhaustive_optimum(cb(), false);
}

TEST_P(CsiPmi, RandomChannelWithSubsetRestriction)
{
  random_channel_is_exhaustive_optimum(cb(), true);
}

// Every beam restricted: no PMI
TEST_P(CsiPmi, AllBeamsRestricted)
{
  const Codebook c = cb();
  std::vector<c64_t> R(c.ports() * c.ports());
  for (int i = 0; i < c.ports(); i++)
    R[i * c.ports() + i] = {1000, 0};
  nr_csi_pmi_t p;
  int s;
  EXPECT_FALSE(nr_csi_pmi_type1_single_panel(c.n1, c.n2, 1, R.data(), 1, 1, none_allowed, &p, &s));
  EXPECT_FALSE(nr_csi_pmi_type1_single_panel(c.n1, c.n2, 2, R.data(), 1, 1, none_allowed, &p, &s));
  int rank;
  EXPECT_FALSE(nr_csi_ri_pmi_type1_single_panel(c.n1, c.n2, 2, 0xff, R.data(), 1, 1, none_allowed, &rank, &p, &s));
}

// Random channels and SNRs: the joint selection is the rank of the largest rank * efficiency(CQI) among the allowed
// ranks with an allowed precoder, and reports the PMI and SINR of that rank
TEST_P(CsiPmi, JointRankIsBestEfficiency)
{
  const Codebook c = cb();
  std::mt19937 rng(99);
  std::normal_distribution<double> g(0, 1);
  std::uniform_real_distribution<double> snr_db(-10, 30);
  int ranks_seen[3] = {};
  for (int trial = 0; trial < 200; trial++) {
    // a partially correlated second RX antenna, so that both ranks win for some SNRs
    std::vector<std::vector<cd>> H(2, std::vector<cd>(c.ports()));
    const double rho = std::uniform_real_distribution<double>(0, 1)(rng);
    for (int p = 0; p < c.ports(); p++) {
      H[0][p] = cd(g(rng), g(rng));
      H[1][p] = rho * H[0][p] + std::sqrt(1 - rho * rho) * cd(g(rng), g(rng));
    }
    auto R = covariance(H, 1, 1000);
    const double h2 = c.ports() * 2 * 1000.0 * 1000.0; // E|h|^2 summed over ports and RX antennas
    const uint32_t noise = std::max(1.0, h2 / c.ports() / 2 / std::pow(10, snr_db(rng) / 10));
    const uint8_t ri_restriction = trial % 4 == 3 ? 0b10 : 0b11;
    double best = -1;
    int want_rank = 0;
    nr_csi_pmi_t want_pmi = {};
    int want_sinr = 0;
    for (int r = 1; r <= 2; r++) {
      if (!((ri_restriction >> (r - 1)) & 1))
        continue;
      nr_csi_pmi_t p;
      int s;
      ASSERT_TRUE(nr_csi_pmi_type1_single_panel(c.n1, c.n2, r, R.data(), 1, noise, all_allowed, &p, &s));
      const double se = r * cqi_efficiency(nr_csi_cqi_from_sinr(s));
      if (se > best) {
        best = se;
        want_rank = r;
        want_pmi = p;
        want_sinr = s;
      }
    }
    int rank, sinr;
    nr_csi_pmi_t pmi;
    ASSERT_TRUE(nr_csi_ri_pmi_type1_single_panel(c.n1, c.n2, 2, ri_restriction, R.data(), 1, noise, all_allowed, &rank, &pmi, &sinr));
    EXPECT_EQ(rank, want_rank) << "trial " << trial;
    EXPECT_EQ(sinr, want_sinr) << "trial " << trial;
    EXPECT_EQ(memcmp(&pmi, &want_pmi, sizeof(pmi)), 0) << "trial " << trial;
    ranks_seen[rank]++;
  }
  // the selection is not degenerate
  EXPECT_GT(ranks_seen[1], 0);
  EXPECT_GT(ranks_seen[2], 0);
}

// One RX antenna: rank 1 even if rank 2 is allowed
TEST_P(CsiPmi, JointRankLimitedByRxAntennas)
{
  const Codebook c = cb();
  std::vector<std::vector<cd>> H(2, std::vector<cd>(c.ports()));
  for (int r = 0; r < 2; r++)
    for (int p = 0; p < c.ports(); p++)
      H[r][p] = std::polar(1.0, 0.7 * p * (r + 1));
  auto R = covariance(H, 1, 4000);
  int rank, sinr;
  nr_csi_pmi_t pmi;
  ASSERT_TRUE(nr_csi_ri_pmi_type1_single_panel(c.n1, c.n2, 1, 0xff, R.data(), 1, 1, all_allowed, &rank, &pmi, &sinr));
  EXPECT_EQ(rank, 1);
}

INSTANTIATE_TEST_SUITE_P(Type1SinglePanel,
                         CsiPmi,
                         ::testing::Values(Config{1, 1},
                                           Config{2, 1},
                                           Config{2, 2},
                                           Config{4, 1},
                                           Config{3, 2},
                                           Config{6, 1},
                                           Config{4, 2},
                                           Config{8, 1},
                                           Config{4, 3},
                                           Config{6, 2},
                                           Config{12, 1},
                                           Config{4, 4},
                                           Config{8, 2},
                                           Config{16, 1}),
                         [](const ::testing::TestParamInfo<Config> &info) {
                           return "N1_" + std::to_string(info.param.n1) + "_N2_" + std::to_string(info.param.n2);
                         });

TEST(CsiPmiInvalid, Unsupported)
{
  c64_t R[32 * 32] = {};
  nr_csi_pmi_t p;
  int s;
  EXPECT_FALSE(nr_csi_pmi_type1_single_panel(2, 1, 3, R, 1, 1, all_allowed, &p, &s)); // rank 3
  EXPECT_FALSE(nr_csi_pmi_type1_single_panel(1, 2, 1, R, 1, 1, all_allowed, &p, &s)); // N2 > N1
  EXPECT_FALSE(nr_csi_pmi_type1_single_panel(3, 1, 1, R, 1, 1, all_allowed, &p, &s)); // 6 ports: not in Table 5.2.2.2.1-2
  EXPECT_FALSE(nr_csi_pmi_type1_single_panel(8, 4, 1, R, 1, 1, all_allowed, &p, &s)); // 64 ports
}

// 2 ports: rank 2 allowed by the RI restriction, every rank 2 precoder restricted (bits 4 and 5)
TEST(CsiRiPmi, TwoPortsRank2PrecodersRestricted)
{
  const Codebook c = {1, 1, 1, 1};
  nr_csi_pmi_t w = {0, 0, 0, 0};
  auto W = c.W(2, w);
  std::vector<std::vector<cd>> H(2, std::vector<cd>(2));
  for (int r = 0; r < 2; r++)
    for (int p = 0; p < 2; p++)
      H[r][p] = std::conj(W[r][p]);
  auto R = covariance(H, 1, 4000);
  const uint64_t rank1_only[NR_CSI_SUBSET_WORDS] = {0x0f, 0};
  int rank, sinr;
  nr_csi_pmi_t pmi;
  ASSERT_TRUE(nr_csi_ri_pmi_type1_single_panel(1, 1, 2, 0x03, R.data(), 1, 1, all_allowed, &rank, &pmi, &sinr));
  EXPECT_EQ(rank, 2);
  ASSERT_TRUE(nr_csi_ri_pmi_type1_single_panel(1, 1, 2, 0x03, R.data(), 1, 1, rank1_only, &rank, &pmi, &sinr));
  EXPECT_EQ(rank, 1);
  EXPECT_LT(pmi.i_2, 4);
  // rank 2 only: no valid rank and PMI
  EXPECT_FALSE(nr_csi_ri_pmi_type1_single_panel(1, 1, 2, 0x02, R.data(), 1, 1, rank1_only, &rank, &pmi, &sinr));
}

TEST(CsiRiPmi, AllRestricted)
{
  const uint64_t rank1_only_2ports[NR_CSI_SUBSET_WORDS] = {0x0f, 0};
  EXPECT_FALSE(nr_csi_ri_pmi_all_restricted(1, 1, 2, 0x03, rank1_only_2ports));
  EXPECT_TRUE(nr_csi_ri_pmi_all_restricted(1, 1, 2, 0x02, rank1_only_2ports));
  EXPECT_TRUE(nr_csi_ri_pmi_all_restricted(1, 1, 2, 0x00, all_allowed));
  EXPECT_TRUE(nr_csi_ri_pmi_all_restricted(2, 1, 2, 0x03, none_allowed));
  // 4 ports (2, 1): beams 0..7; rank 2 pairs beam l with l + 4 (i_1,3 = 1) or l + 0
  const uint64_t beam0[NR_CSI_SUBSET_WORDS] = {0x01, 0};
  EXPECT_FALSE(nr_csi_ri_pmi_all_restricted(2, 1, 2, 0x02, beam0)); // i_1,3 = 0: v_0 twice
  const uint64_t beam0_4[NR_CSI_SUBSET_WORDS] = {0x11, 0};
  EXPECT_FALSE(nr_csi_ri_pmi_all_restricted(2, 1, 1, 0x01, beam0_4));
  EXPECT_TRUE(nr_csi_ri_pmi_all_restricted(2, 1, 1, 0x02, beam0_4)); // rank 2 only, UE up to rank 1
  // (N1, N2) not supported: not reported as restricted
  EXPECT_FALSE(nr_csi_ri_pmi_all_restricted(3, 1, 2, 0x03, none_allowed));
}

// Without PMI: layer k on port k, W = [I_r; 0] / sqrt(r)
TEST(CsiRiPortSelection, Sinr)
{
  // 2 RX, 2 ports, H = 2 * I: rank 1 SINR |h_00|^2 / noise, rank 2 two layers of half power each
  std::vector<std::vector<cd>> H = {{2, 0}, {0, 2}};
  auto R = covariance(H, 1, 1000);
  int rank, sinr;
  ASSERT_TRUE(nr_csi_ri_port_selection(2, 1, 0xff, R.data(), 1, 40000, &rank, &sinr));
  EXPECT_EQ(rank, 1);
  EXPECT_EQ(sinr, 20); // 4e6 / 4e4
  ASSERT_TRUE(nr_csi_ri_port_selection(2, 2, 0x02, R.data(), 1, 40000, &rank, &sinr));
  EXPECT_EQ(rank, 2);
  EXPECT_EQ(sinr, 17); // 2e6 / 4e4 per layer, orthogonal
  // high SINR: rank 2 doubles the throughput
  ASSERT_TRUE(nr_csi_ri_port_selection(2, 2, 0xff, R.data(), 1, 40000, &rank, &sinr));
  EXPECT_EQ(rank, 2);
  // low SINR: rank 2 at -8 dB is CQI 0, rank 1 at -5 dB is CQI 1
  ASSERT_TRUE(nr_csi_ri_port_selection(2, 2, 0xff, R.data(), 1, 12649111, &rank, &sinr));
  EXPECT_EQ(rank, 1);
  EXPECT_EQ(sinr, -5);
  // RI restriction, RX antennas and ports bound the rank
  ASSERT_TRUE(nr_csi_ri_port_selection(2, 2, 0x01, R.data(), 1, 40000, &rank, &sinr));
  EXPECT_EQ(rank, 1);
  ASSERT_TRUE(nr_csi_ri_port_selection(1, 2, 0xff, R.data(), 1, 40000, &rank, &sinr));
  EXPECT_EQ(rank, 1);
  EXPECT_FALSE(nr_csi_ri_port_selection(1, 2, 0x02, R.data(), 1, 40000, &rank, &sinr));
  EXPECT_FALSE(nr_csi_ri_port_selection(2, 1, 0x02, R.data(), 1, 40000, &rank, &sinr));
}

// A rank-1 channel: both ports see the same RX antenna, rank 2 is singular
TEST(CsiRiPortSelection, CorrelatedChannelRank1)
{
  std::vector<std::vector<cd>> H = {{2, 2}, {0, 0}};
  auto R = covariance(H, 1, 1000);
  int rank, sinr;
  ASSERT_TRUE(nr_csi_ri_port_selection(2, 2, 0xff, R.data(), 1, 40000, &rank, &sinr));
  EXPECT_EQ(rank, 1);
  EXPECT_EQ(sinr, 20);
}

// Same thresholds as the SINR to CQI chain this replaced in csi_rx.c
TEST(CsiCqi, FromSinr)
{
  auto old = [](int s) {
    if (s >= -6 && s <= -5) return 1;
    if (s >= -4 && s <= -3) return 2;
    if (s >= -2 && s <= 0) return 3;
    if (s > 0 && s <= 2) return 4;
    if (s == 3) return 5;
    if (s > 3 && s <= 5) return 6;
    if (s > 5 && s <= 7) return 7;
    if (s > 7 && s <= 9) return 8;
    if (s == 10) return 9;
    if (s > 10 && s <= 12) return 10;
    if (s > 12 && s <= 15) return 11;
    if (s == 16) return 12;
    if (s > 16 && s <= 18) return 13;
    if (s == 19) return 14;
    if (s > 19) return 15;
    return 0;
  };
  for (int s = -40; s <= 40; s++)
    EXPECT_EQ(nr_csi_cqi_from_sinr(s), old(s)) << "SINR " << s;
}

TEST(CsiRiRestriction, RestrictRank)
{
  EXPECT_EQ(nr_csi_restrict_rank(2, 0xff), 2); // no restriction
  EXPECT_EQ(nr_csi_restrict_rank(2, 0), 1); // no allowed rank: rank 1, as the RI field encodes
  EXPECT_EQ(nr_csi_restrict_rank(2, 0b11), 2);
  EXPECT_EQ(nr_csi_restrict_rank(2, 0b01), 1); // largest allowed below
  EXPECT_EQ(nr_csi_restrict_rank(1, 0b10), 2); // none below: smallest allowed above
  EXPECT_EQ(nr_csi_restrict_rank(3, 0b0101), 3);
  EXPECT_EQ(nr_csi_restrict_rank(2, 0b0101), 1);
  EXPECT_EQ(nr_csi_restrict_rank(4, 0b1010), 4);
  EXPECT_EQ(nr_csi_restrict_rank(1, 0b1000), 4);
}
