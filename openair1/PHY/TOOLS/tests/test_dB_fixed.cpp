// SPDX-License-Identifier: LicenseRef-CSSL-1.0

#include <gtest/gtest.h>
extern "C" {
#include "openair1/PHY/TOOLS/tools_defs.h"
}
#include <cmath>

// Maximum errors in dB: the tenths-of-a-dB core is within 0.07 dB, and rounding to whole dB adds 0.5 dB
static const double max_err_x10 = 0.07;
static const double max_err_int = 0.5 + max_err_x10;
// dB_fixed2() rounds a difference of two core results
static const double max_err_ratio = 0.5 + 2 * max_err_x10;

static double dB(double x)
{
  return 10 * std::log10(x);
}

static void check(uint64_t x)
{
  if (x <= UINT32_MAX) {
    const double ref = dB(x);
    EXPECT_NEAR(dB_fixed_x10(x) / 10.0, ref, max_err_x10) << "x = " << x;
    EXPECT_NEAR(dB_fixed(x), std::min(ref, 90.0), max_err_int) << "x = " << x;
  }
  EXPECT_NEAR(dB_fixed64(x), dB(x), max_err_int) << "x = " << x;
  EXPECT_NEAR(dB_fixed64_x10(x) / 10.0, dB(x), max_err_x10) << "x = " << x;
}

TEST(dB_fixed, zero)
{
  EXPECT_EQ(dB_fixed(0), -90);
  EXPECT_EQ(dB_fixed64(0), -90);
  EXPECT_EQ(dB_fixed_x10(0), 0);
  EXPECT_EQ(dB_fixed64_x10(0), -900);
  EXPECT_EQ(dB_fixed2(1, 0), 127);
  EXPECT_EQ(dB_fixed2(0, 1), -128);
}

TEST(dB_fixed, powers_of_two)
{
  for (int e = 0; e < 64; e++) {
    const uint64_t p = 1ULL << e;
    check(p);
    check(p + 1);
    check(p - 1 + p); // all ones below the leading one
    if (e > 0)
      check(p - 1);
  }
}

TEST(dB_fixed, sweep)
{
  check(598978750440275967ULL); // top of a mantissa bucket at e = 59
  for (uint64_t x = 1; x < UINT64_MAX / 2; x += x / 16 + 1)
    check(x);
}

TEST(dB_fixed, x10_to_dB)
{
  EXPECT_EQ(dB_x10_to_dB(14), 1);
  EXPECT_EQ(dB_x10_to_dB(15), 2);
  EXPECT_EQ(dB_x10_to_dB(-14), -1);
  EXPECT_EQ(dB_x10_to_dB(-15), -2);
  EXPECT_EQ(dB_x10_to_dB(0), 0);
}

TEST(dB_fixed, ratio)
{
  for (uint32_t x = 1; x < 1000; x += 37)
    for (uint32_t y = 1; y < 1000; y += 41)
      EXPECT_NEAR(dB_fixed2(x, y), dB((double)x / y), max_err_ratio) << "x = " << x << ", y = " << y;
  EXPECT_NEAR(dB_fixed2(UINT32_MAX, 1), dB(UINT32_MAX), max_err_ratio);
  EXPECT_NEAR(dB_fixed2(1, UINT32_MAX), -dB(UINT32_MAX), max_err_ratio);
}
