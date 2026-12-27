/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 *
 * Unit tests of the 3/4-layer deflation (nr_mimo_deflate) and of the receivers it forms with the 2-layer kernels.
 */
#include "gtest/gtest.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <random>
#include <vector>

extern "C" {
#include "openair1/PHY/TOOLS/tools_defs.h"
#include "openair1/PHY/impl_defs_top.h"
#include "openair1/PHY/nr_phy_common/inc/nr_compute_llr.h"
#include "openair1/PHY/nr_phy_common/src/nr_lbest_simd.h"
}

#include "common/utils/LOG/log.h"
#include "openair1/PHY/TOOLS/phy_test_tools.hpp"

namespace {

using cd = std::complex<double>;
using Buf = AlignedVector512<c16_t>;
const uint32_t PAD = 64; // the 2-layer kernels work on whole vectors

c16_t quant(cd x)
{
  auto q = [](double v) { return (int16_t)std::lrint(std::max(-32768.0, std::min(32767.0, v))); };
  return {q(x.real()), q(x.imag())};
}

cd cx(c16_t x)
{
  return {(double)x.r, (double)x.i};
}

const int NR = 4, SHIFT = 9;
const c16_t NO_CPE = {INT16_MAX, 0};

// Random nl x 4 Rayleigh channels and received symbols, their exact matched-filter outputs and Gram matrix in the units of
// output shift SHIFT, and these in int16
struct Mimo {
  int nl, qm;
  uint32_t n, bl;
  float lambda;
  Buf rx, ch; // [NR][bl], [nl][NR][bl]
  std::vector<std::vector<cd>> zd, gd;
  std::vector<Buf> z, rho, mag;
  std::vector<std::vector<uint8_t>> bits; // per layer, qm per RE
  std::vector<uint8_t> qms;
};

// NR Gray mapping (TS 38.211 5.1) of one axis: bits b[0..nb-1] -> odd level
int pam_level(const uint8_t *b, int nb)
{
  int v = 1;
  for (int k = nb - 1; k > 0; k--)
    v = (1 << (nb - k)) - (b[k] ? -v : v);
  return b[0] ? -v : v;
}

Mimo make_mimo(int nl, int qm, uint32_t n, double snr_db, double energy, unsigned seed)
{
  const int nr = NR, nb = qm / 2;
  const double amp = std::sqrt(energy * (1 << SHIFT)); // of the channel coefficients
  const double norm[] = {0, 2, 10, 42, 170};
  const double nvar = nl * std::pow(10, -snr_db / 10);
  std::mt19937 rng(seed);
  std::normal_distribution<double> g(0, std::sqrt(0.5));
  Mimo m = {nl, qm, n, ((n + 15) & ~15u) + 16, (float)(nvar * energy)};
  m.qms.assign(nl, qm);
  m.rx = Buf(nr * m.bl);
  m.ch = Buf(nl * nr * m.bl);
  m.zd.assign(nl, std::vector<cd>(n));
  m.gd.assign(nl * nl, std::vector<cd>(n));
  m.z = std::vector<Buf>(nl, Buf(n + PAD));
  m.mag = std::vector<Buf>(nl, Buf(n + PAD));
  m.rho = std::vector<Buf>(nl * nl, Buf(n + PAD));
  m.bits.assign(nl, std::vector<uint8_t>(n * qm));
  const int n1 = qm == 4 ? QAM16_n1 : qm == 6 ? QAM64_n1 : qm == 8 ? QAM256_n1 : 0;
  for (uint32_t re = 0; re < n; re++) {
    cd h[4][4], y[4];
    for (int r = 0; r < nr; r++)
      y[r] = std::sqrt(nvar) * cd(g(rng), g(rng));
    for (int l = 0; l < nl; l++) {
      uint8_t ax[2][4] = {};
      for (int k = 0; k < qm; k++)
        m.bits[l][re * qm + k] = ax[k & 1][k / 2] = rng() & 1;
      const cd x = cd(pam_level(ax[0], nb), pam_level(ax[1], nb)) / std::sqrt(norm[nb]);
      for (int r = 0; r < nr; r++) {
        h[r][l] = cd(g(rng), g(rng));
        y[r] += h[r][l] * x;
      }
    }
    for (int r = 0; r < nr; r++) {
      m.rx[r * m.bl + re] = quant(y[r] * amp);
      y[r] = cx(m.rx[r * m.bl + re]);
      for (int l = 0; l < nl; l++) {
        m.ch[(l * nr + r) * m.bl + re] = quant(h[r][l] * amp);
        h[r][l] = cx(m.ch[(l * nr + r) * m.bl + re]);
      }
    }
    for (int i = 0; i < nl; i++) {
      cd z = 0;
      for (int r = 0; r < nr; r++)
        z += std::conj(h[r][i]) * y[r];
      m.zd[i][re] = z / (double)(1 << SHIFT);
      m.z[i][re] = quant(m.zd[i][re]);
      for (int j = 0; j < nl; j++) {
        cd c = 0;
        for (int r = 0; r < nr; r++)
          c += std::conj(h[r][i]) * h[r][j];
        m.gd[i * nl + j][re] = c / (double)(1 << SHIFT);
        m.rho[i * nl + j][re] = quant(m.gd[i * nl + j][re]);
      }
      const int16_t a = (int16_t)((m.rho[i * nl + i][re].r * n1 + (1 << 14)) >> 15);
      m.mag[i][re] = {a, a};
    }
  }
  return m;
}

// 2-layer problems of all the target layers
struct Deflated {
  std::vector<std::array<Buf, 7>> b;
  std::vector<nr_deflated_2layer_t> o;
  Deflated(int nl, uint32_t n) : b(nl)
  {
    for (auto &t : b) {
      for (auto &x : t) {
        x.resize(n + PAD);
        std::fill(x.begin(), x.end(), c16_t{0x5a5a, 0x5a5a});
      }
      o.push_back({{t[0].data(), t[1].data()}, {t[2].data(), t[3].data()}, {t[4].data(), t[5].data()}, t[6].data()});
    }
  }
};

using deflate_fn = decltype(&nr_mimo_deflate);

Deflated deflate(deflate_fn f, const Mimo &m, c16_t cpe = NO_CPE)
{
  Deflated d(m.nl, m.n);
  f(m.nl, NR, m.n, m.bl, m.rx.data(), m.ch.data(), cpe, SHIFT, m.qms.data(), m.lambda, d.o.data());
  return d;
}

// equal, or within tol units in the last place
bool same(const Deflated &a, const Deflated &b, uint32_t n, int tol = 0)
{
  for (size_t t = 0; t < a.b.size(); t++)
    for (size_t k = 0; k < a.b[t].size(); k++)
      for (uint32_t i = 0; i < n; i++) {
        const c16_t x = a.b[t][k][i], y = b.b[t][k][i];
        if (abs(x.r - y.r) > tol || abs(x.i - y.i) > tol)
          return false;
      }
  return true;
}

// lambda and the channel estimation error term of the kernels
double lambda_eff(const Mimo &m, uint32_t re)
{
  double s = 0;
  for (int l = 0; l < m.nl; l++)
    s += m.gd[l * m.nl + l][re].real();
  return m.lambda + NR_DEFLATION_CSI_EPS * s / m.nl;
}

// eliminates layer c, with regularization lam, from the double-precision problem
void eliminate(int nl, cd z[4], cd g[4][4], int c, double lam)
{
  const double p = g[c][c].real() + lam;
  cd col[4], row[4];
  for (int i = 0; i < nl; i++) {
    col[i] = g[i][c] / p;
    row[i] = g[c][i];
  }
  for (int i = 0; i < nl; i++) {
    if (i == c)
      continue;
    z[i] -= col[i] * z[c];
    for (int j = 0; j < nl; j++)
      if (j != c)
        g[i][j] -= col[i] * row[j];
  }
}

void load_re(const Mimo &m, uint32_t re, cd z[4], cd g[4][4])
{
  for (int i = 0; i < m.nl; i++) {
    z[i] = m.zd[i][re];
    for (int j = 0; j < m.nl; j++)
      g[i][j] = m.gd[i * m.nl + j][re];
  }
}

long bit_errors(const int16_t *llr, const std::vector<uint8_t> &bits)
{
  long e = 0;
  for (size_t k = 0; k < bits.size(); k++)
    e += (llr[k] < 0) != (bits[k] != 0);
  return e;
}

TEST(mimo_deflation, widths_and_lengths)
{
  std::vector<deflate_fn> wide = {nr_mimo_deflate_w256};
#if defined(__AVX512BW__) && defined(__AVX512VL__) && defined(__AVX512F__)
  wide.push_back(nr_mimo_deflate_w512);
#endif
#ifdef __riscv
  const int tol = 1; // the compiler fuses multiply-adds
#else
  const int tol = 0;
#endif
  for (int nl = 3; nl <= 4; nl++)
    for (int qm = 2; qm <= 8; qm += 2)
      for (uint32_t n : {1u, 5u, 12u, 31u, 1200u}) {
        const Mimo m = make_mimo(nl, qm, n, 15, 1000, 10 * nl + qm);
        const Deflated a = deflate(nr_mimo_deflate_w128, m), p = deflate(nr_mimo_deflate, m);
        for (auto &t : p.b) // whole vectors at most
          for (auto &b : t)
            for (uint32_t i = (n + NR_DEFLATION_MAX_VEC - 1) / NR_DEFLATION_MAX_VEC * NR_DEFLATION_MAX_VEC; i < n + PAD; i++)
              ASSERT_TRUE(b[i].r == 0x5a5a && b[i].i == 0x5a5a);
        if (!nr_mimo_deflate_in_f16(nl, m.qms.data())) {
          EXPECT_TRUE(same(a, p, n, tol)) << "nl " << nl << " Qm " << qm << " n " << n;
        }
        for (auto f : wide)
          EXPECT_TRUE(same(a, deflate(f, m), n, tol)) << "nl " << nl << " Qm " << qm << " n " << n;
      }
}

// the common phase error rotates the matched filters
TEST(mimo_deflation, phase_error)
{
  const double phi = 0.3;
  const uint32_t n = 1200;
  for (int nl = 3; nl <= 4; nl++) {
    Mimo m = make_mimo(nl, 6, n, 20, 1000, 50 + nl);
    const Deflated a = deflate(nr_mimo_deflate, m);
    const Deflated b =
        deflate(nr_mimo_deflate, m, {(int16_t)std::lrint(32767 * std::cos(phi)), (int16_t)std::lrint(32767 * std::sin(phi))});
    double err = 0, ref = 0;
    for (int t = 0; t < nl; t++)
      for (uint32_t re = 0; re < n; re++)
        for (int k = 0; k < 2; k++) {
          const cd e = cx(a.b[t][k][re]) * std::polar(1.0, -phi);
          err += std::norm(cx(b.b[t][k][re]) - e);
          ref += std::norm(e);
        }
    EXPECT_LT(err, 1e-5 * ref) << "nl " << nl;
  }
}

// every output within the rounding of a double-precision elimination of the set of least regularized determinant; in FP16
// within its precision (11 bits of the largest Gram entry, amplified by the elimination), but for nearly singular REs.
// 4 layers of 64QAM must be in fp32
TEST(mimo_deflation, reference)
{
  const uint32_t n = 6000;
  for (int nl = 3; nl <= 4; nl++)
    for (double snr : {5.0, 20.0, 40.0}) {
      const Mimo m = make_mimo(nl, 6, n, snr, 1000, 100 + nl);
      const bool f16 = nl == 3 && nr_mimo_deflate_in_f16(nl, m.qms.data());
      const Deflated d = deflate(nr_mimo_deflate, m);
      for (int t = 0; t < nl; t++) {
        const auto &a = d.b[t];
        long bad = 0;
        for (uint32_t re = 0; re < n; re++) {
          const double lam = lambda_eff(m, re);
          // the 2-layer problem of the best set, and of the runner-up if its determinant ties within fp32
          double det[4] = {0}, best = 1e300;
          for (int d = 0; d < nl; d++) {
            if (d == t)
              continue;
            cd z[4], g[4][4];
            load_re(m, re, z, g);
            det[d] = 1;
            for (int c = 0; c < nl; c++)
              if (c != t && c != d) {
                det[d] *= g[c][c].real() + lam;
                eliminate(nl, z, g, c, lam);
              }
            best = std::min(best, det[d]);
          }
          bool ok = false;
          for (int d = 0; d < nl && !ok; d++) {
            if (d == t || det[d] > best * (1 + (f16 ? 3e-2 : 1e-3)))
              continue;
            cd z[4], g[4][4];
            load_re(m, re, z, g);
            for (int c = 0; c < nl; c++)
              if (c != t && c != d)
                eliminate(nl, z, g, c, lam);
            double pmax = 0; // FP16: a few units in the last place of the largest Gram entry
            for (int l = 0; l < nl; l++)
              pmax = std::max(pmax, m.gd[l * nl + l][re].real());
            const double tol = f16 ? 0.6 + pmax / 256 : 0.6;
            auto near = [&](c16_t x, cd y) { return std::abs(x.r - y.real()) < tol && std::abs(x.i - y.imag()) < tol; };
            const double pt = std::max(0.0, g[t][t].real()), pd = std::max(0.0, g[d][d].real());
            ok = near(a[0][re], z[t]) && near(a[1][re], z[d]) && near(a[2][re], cd(pt, pt)) && near(a[3][re], cd(pd, pd))
                 && near(a[6][re], g[t][d]) && std::abs(a[4][re].r - pt * QAM64_n1 / 32768) < tol + 0.5
                 && std::abs(a[5][re].i - pd * QAM64_n1 / 32768) < tol + 0.5;
          }
          bad += !ok;
        }
        EXPECT_LE(bad, f16 ? n / 50 : 0) << "nl " << nl << " SNR " << snr << " target " << t;
      }
    }
}

// L = 1 on the deflated problem is the nl-layer linear MMSE, in the same LLR units
TEST(mimo_deflation, l1_is_mmse)
{
  const uint32_t n = 6000;
  for (int nl = 3; nl <= 4; nl++)
    for (double snr : {5.0, 15.0, 30.0}) {
      const Mimo m = make_mimo(nl, 2, n, snr, 1000, 200 + nl);
      const Deflated d = deflate(nr_mimo_deflate, m);
      for (int t = 0; t < nl; t++) {
        const nr_deflated_2layer_t &o = d.o[t];
        std::vector<int16_t> l0((n + PAD) * 2);
        nr_llr_2layer_mmse_ref(o.z[0], o.z[1], o.g[0], o.g[1], o.rho, l0.data(), n, 2, m.lambda);
        double err = 0, ref = 0;
        for (uint32_t re = 0; re < n; re++) {
          cd z[4], g[4][4];
          load_re(m, re, z, g);
          for (int c = 0; c < nl; c++)
            if (c != t)
              eliminate(nl, z, g, c, lambda_eff(m, re));
          const cd e = std::sqrt(2) * z[t]; // QPSK LLR of the unbiased estimate, 2 / K * Peff * sqrt(K) * x
          err += std::norm(cd(l0[2 * re], l0[2 * re + 1]) - e);
          ref += std::norm(e);
        }
        EXPECT_LT(err, 1e-3 * ref) << "nl " << nl << " SNR " << snr << " target " << t;
      }
    }
}

// Raw bit errors of the receivers the deflation forms with the production 2-layer kernels: the near-ML ones beat L = 1
// (linear MMSE), and for 3 layers QPSK / 16QAM come close to the exact 3-layer max-log search
TEST(mimo_deflation, receivers)
{
  const uint32_t n = 12000;
  const double snr[2][3] = {{8, 15, 21}, {12, 20, 26}};
  for (int nl = 3; nl <= 4; nl++)
    for (int qm = 2; qm <= 6; qm += 2) {
      const Mimo m = make_mimo(nl, qm, n, snr[nl - 3][qm / 2 - 1], 1000, 300 + 10 * nl + qm);
      long e1 = 0, eml = 0, ewin = 0, eref = 0;
      const Deflated d = deflate(nr_mimo_deflate, m);
      for (int t = 0; t < nl; t++) {
        const nr_deflated_2layer_t &o = d.o[t];
        std::vector<int16_t> l0((n + PAD) * qm), l1((n + PAD) * qm);
        Buf rho10(n + PAD);
        for (uint32_t re = 0; re < n; re++)
          rho10[re] = {o.rho[re].r, (int16_t)-o.rho[re].i};
        auto errors = [&]() { return bit_errors(l0.data(), m.bits[t]); };
        nr_compute_lbest1_llr(o.z[0], o.z[1], o.g[0], o.rho, rho10.data(), o.g[1], l0.data(), l1.data(), n, qm, qm, m.lambda);
        e1 += errors();
        auto ml = [&](int lbest) {
          nr_compute_ML_llr(o.z[0], o.z[1], o.mag[0], o.mag[1], l0.data(), l1.data(), o.rho, rho10.data(), n, qm, lbest, m.lambda);
          return errors();
        };
        eml += ml(NR_LBEST_ML);
        ewin += ml(NR_LBEST_WINDOW);
        if (nl == 3 && qm <= 4) {
          const int a1 = t == 0 ? 1 : 0, a2 = t == 2 ? 1 : 2;
          Mimo &w = const_cast<Mimo &>(m);
          if (qm == 2) // the reference takes ||h||^2 / sqrt(2) as ch_mag for QPSK
            for (int l = 0; l < nl; l++)
              for (uint32_t re = 0; re < n; re++)
                w.mag[l][re] = {(int16_t)std::lrint(w.rho[l * nl + l][re].r / std::sqrt(2)), 0};
          nr_qam_llr_3layer_ml(w.z[t].data(),
                               w.z[a1].data(),
                               w.z[a2].data(),
                               w.mag[t].data(),
                               w.mag[a1].data(),
                               w.mag[a2].data(),
                               w.rho[t * nl + a1].data(),
                               w.rho[t * nl + a2].data(),
                               w.rho[a1 * nl + a2].data(),
                               l0.data(),
                               n,
                               qm);
          eref += errors();
        }
      }
      printf("%d layers Qm %d: bit errors of %ld: L1 %ld, window %ld, ML %ld", nl, qm, (long)n * nl * qm, e1, ewin, eml);
      printf(eref ? ", 3-layer ML %ld\n" : "\n", eref);
      EXPECT_LT(eml, e1) << "nl " << nl << " Qm " << qm;
      EXPECT_LT(ewin, e1) << "nl " << nl << " Qm " << qm;
      if (eref) {
        EXPECT_LT(2 * (eml - eref), e1 - eref) << "nl " << nl << " Qm " << qm;
      }
    }
}

} // namespace

int main(int argc, char **argv)
{
  logInit();
  testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
