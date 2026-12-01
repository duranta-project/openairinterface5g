/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include <gtest/gtest.h>
#include <algorithm>
#include <random>
#include <vector>
extern "C" {
#include "PHY/nr_phy_common/inc/filt16a_32.h"
#include "PHY/NR_ESTIMATION/nr_ul_chest_interp.h"
}

// The per-pilot filter calls that nr_pusch_dmrs_type1_interp() replaces
static void interp_per_pilot(const c16_t *ls_est, const c16_t *delay, int nb_rb, c16_t *ul_ch)
{
  for (int p = 0; p < 6 * nb_rb; p++) {
    c16_t ch16 = c16mulShift(ls_est[2 * p], delay[2 * p], 8);
    if (p == 0) {
      c16multaddVectRealComplex(filt16_ul_p0, &ch16, ul_ch, 16);
    } else if (p == 1 || p == 2) {
      c16multaddVectRealComplex(filt16_ul_p1p2, &ch16, ul_ch, 16);
    } else if (p == 6 * nb_rb - 1) {
      c16multaddVectRealComplex(filt16_ul_last, &ch16, ul_ch, 16);
    } else {
      c16multaddVectRealComplex(filt16_ul_middle, &ch16, ul_ch, 16);
      if (p % 2 == 0)
        ul_ch += 4;
    }
  }
}

static void check(int nb_rb, int16_t amp, int16_t delay_amp, std::mt19937 &gen)
{
  const int n = 12 * nb_rb + 64;
  std::uniform_int_distribution<int> d(-amp - 1, amp), dd(-delay_amp - 1, delay_amp), ext(0, 15);
  std::vector<c16_t> ls(n), dl(n), ref(n), out(n);
  for (int k = 0; k < n; k++) {
    ls[k] = {(int16_t)d(gen), (int16_t)d(gen)};
    if (ext(gen) == 0) // full-scale values, where the saturating sums matter
      ls[k] = {(int16_t)(ext(gen) & 1 ? INT16_MAX : INT16_MIN), (int16_t)(ext(gen) & 1 ? INT16_MAX : INT16_MIN)};
    dl[k] = {(int16_t)dd(gen), (int16_t)dd(gen)};
  }
  interp_per_pilot(ls.data(), dl.data(), nb_rb, ref.data());
  nr_pusch_dmrs_type1_interp(ls.data(), dl.data(), nb_rb, out.data());
  for (int k = 0; k < n; k++) {
    ASSERT_EQ(ref[k].r, out[k].r) << "nb_rb " << nb_rb << " amp " << amp << " delay " << delay_amp << " re " << k;
    ASSERT_EQ(ref[k].i, out[k].i) << "nb_rb " << nb_rb << " amp " << amp << " delay " << delay_amp << " re " << k;
  }
}

TEST(ul_chest_interp, matches_per_pilot_filters)
{
  std::mt19937 gen(42);
  for (int nb_rb = 1; nb_rb <= 275; nb_rb++)
    for (int16_t amp : {300, 4000, INT16_MAX})
      for (int16_t delay_amp : {256, INT16_MAX})
        check(nb_rb, amp, delay_amp, gen);
}

// the LS loop of nr_pusch_antenna_processing() that nr_pusch_dmrs_type1_ls() replaces
static int ls_per_pilot(const c16_t *pil, const c16_t *rx, int nb_rb, c16_t *ls, int max_ch)
{
  for (int n = 0; n < 3 * nb_rb; n++) {
    c32_t ch = {0};
    for (int k_line = 0; k_line <= 1; k_line++)
      ch = c32x16maddShift(pil[2 * n + k_line], rx[(n << 2) + (k_line << 1)], ch, 16);
    c16_t ch16 = {(int16_t)ch.r, (int16_t)ch.i};
    max_ch = std::max(max_ch, std::max(abs(ch.r), abs(ch.i)));
    for (int k = 4 * n; k < 4 * n + 4; k++)
      ls[k] = ch16;
  }
  return max_ch;
}

// the delay-revert loop of nr_pusch_antenna_processing() that nr_pusch_chest_revert() replaces
static uint64_t revert_per_re(c16_t *ul_ch, const c16_t *inv, const c16_t *ls, int nb_rb)
{
  uint64_t noise_amp2 = 0;
  for (int n = 0; n < 3 * nb_rb; n++)
    for (int k_line = 0; k_line <= 1; k_line++) {
      const int k = (2 * n + k_line) << 1;
      ul_ch[k] = c16mulShift(ul_ch[k], inv[k], 8);
      ul_ch[k + 1] = c16mulShift(ul_ch[k + 1], inv[k + 1], 8);
      noise_amp2 += c16amp2(c16sub(ls[k], ul_ch[k]));
      noise_amp2 += c16amp2(c16sub(ls[k + 1], ul_ch[k + 1]));
    }
  return noise_amp2;
}

static std::vector<c16_t> random_c16(int n, int16_t amp, std::mt19937 &gen)
{
  std::uniform_int_distribution<int> d(-amp - 1, amp), ext(0, 15);
  std::vector<c16_t> v(n);
  for (auto &x : v) {
    x = {(int16_t)d(gen), (int16_t)d(gen)};
    if (ext(gen) == 0)
      x = {(int16_t)(ext(gen) & 1 ? INT16_MAX : INT16_MIN), (int16_t)(ext(gen) & 1 ? INT16_MAX : INT16_MIN)};
  }
  return v;
}

TEST(ul_chest_interp, ls_matches_per_pilot)
{
  std::mt19937 gen(7);
  for (int nb_rb = 1; nb_rb <= 275; nb_rb++)
    for (int16_t amp : {300, 4000, INT16_MAX})
      for (int off : {0, 1}) { // rx 8- and 4-byte aligned
        const int n = 12 * nb_rb;
        auto pil = random_c16(6 * nb_rb, amp, gen), rx = random_c16(n + 8, amp, gen);
        std::vector<c16_t> ref(n), out(n);
        const int mr = ls_per_pilot(pil.data(), rx.data() + off, nb_rb, ref.data(), 5);
        const int mo = nr_pusch_dmrs_type1_ls(pil.data(), rx.data() + off, nb_rb, out.data(), 5);
        ASSERT_EQ(mr, mo) << "nb_rb " << nb_rb << " amp " << amp;
        for (int k = 0; k < n; k++) {
          ASSERT_EQ(ref[k].r, out[k].r) << "nb_rb " << nb_rb << " amp " << amp << " off " << off << " re " << k;
          ASSERT_EQ(ref[k].i, out[k].i) << "nb_rb " << nb_rb << " amp " << amp << " off " << off << " re " << k;
        }
      }
}

TEST(ul_chest_interp, revert_matches_per_re)
{
  std::mt19937 gen(11);
  for (int nb_rb = 1; nb_rb <= 275; nb_rb++)
    for (int16_t amp : {300, 4000, INT16_MAX}) {
      const int n = 12 * nb_rb;
      auto ch = random_c16(n, amp, gen), inv = random_c16(n, INT16_MAX, gen), ls = random_c16(n, amp, gen);
      auto ref = ch, out = ch;
      const uint64_t er = revert_per_re(ref.data(), inv.data(), ls.data(), nb_rb);
      const uint64_t eo = nr_pusch_chest_revert(out.data(), inv.data(), ls.data(), n);
      ASSERT_EQ(er, eo) << "nb_rb " << nb_rb << " amp " << amp;
      for (int k = 0; k < n; k++) {
        ASSERT_EQ(ref[k].r, out[k].r) << "nb_rb " << nb_rb << " re " << k;
        ASSERT_EQ(ref[k].i, out[k].i) << "nb_rb " << nb_rb << " re " << k;
      }
    }
}

int main(int argc, char **argv)
{
  testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
