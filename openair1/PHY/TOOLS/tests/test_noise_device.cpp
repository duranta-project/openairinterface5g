/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include <gtest/gtest.h>
#include <cmath>
#include <vector>
extern "C" {
#include "openair1/SIMULATION/TOOLS/noise_device.h"
}

namespace {

struct Moments {
  double mean_r, mean_i, std_r, std_i;
};

// Moments of out - in, per component.
Moments noise_moments(const std::vector<c16_t> &in, const std::vector<c16_t> &out)
{
  double s_r = 0, s_i = 0, s2_r = 0, s2_i = 0;
  for (size_t k = 0; k < in.size(); k++) {
    const double d_r = out[k].r - in[k].r, d_i = out[k].i - in[k].i;
    s_r += d_r;
    s_i += d_i;
    s2_r += d_r * d_r;
    s2_i += d_i * d_i;
  }
  const double n = in.size();
  return {s_r / n, s_i / n, std::sqrt(s2_r / n - (s_r / n) * (s_r / n)), std::sqrt(s2_i / n - (s_i / n) * (s_i / n))};
}

class NoiseDeviceC16 : public ::testing::Test {
 protected:
  void TearDown() override
  {
    if (dev)
      free_noise_device(dev);
  }
  noise_device_t *dev = nullptr;
};

TEST_F(NoiseDeviceC16, AddsZeroMeanNoiseOfTheGivenSigmaToEachComponent)
{
  const float sigma = 300;
  dev = init_noise_device(sigma);
  // Longer than the noise table, so the read wraps; odd, so the scalar tail runs too.
  std::vector<c16_t> in(100003);
  for (size_t k = 0; k < in.size(); k++)
    in[k] = {(int16_t)((int)(k * 37 % 2001) - 1000), (int16_t)((int)(k * 91 % 2001) - 1000)};
  std::vector<c16_t> out = in;
  add_noise_vector_c16(dev, out.data(), out.size());
  const Moments m = noise_moments(in, out);
  EXPECT_NEAR(m.std_r, sigma, 0.02 * sigma);
  EXPECT_NEAR(m.std_i, sigma, 0.02 * sigma);
  EXPECT_NEAR(m.mean_r, 0, 0.02 * sigma);
  EXPECT_NEAR(m.mean_i, 0, 0.02 * sigma);
}

TEST_F(NoiseDeviceC16, SaturatesInsteadOfWrapping)
{
  dev = init_noise_device(2000);
  const int n = 1001;
  std::vector<c16_t> top(n, c16_t{INT16_MAX, INT16_MIN});
  add_noise_vector_c16(dev, top.data(), n);
  int at_rail = 0;
  for (const c16_t &s : top) {
    // A wrapped sum would land at the other rail's sign.
    ASSERT_GT(s.r, 0);
    ASSERT_LT(s.i, 0);
    at_rail += s.r == INT16_MAX;
  }
  EXPECT_GT(at_rail, n / 4) << "noise above the rail must clip to it";
}

TEST_F(NoiseDeviceC16, TouchesExactlyTheGivenSamples)
{
  dev = init_noise_device(1000);
  const c16_t guard = {0x1234, -0x1234};
  for (int n : {0, 1, 2, 3, 4, 5, 7, 8, 9, 31}) {
    std::vector<c16_t> buf(n + 8, guard);
    add_noise_vector_c16(dev, buf.data() + 4, n);
    for (int k = 0; k < 4; k++) {
      EXPECT_EQ(buf[k].r, guard.r) << "n " << n;
      EXPECT_EQ(buf[k].i, guard.i) << "n " << n;
      EXPECT_EQ(buf[n + 4 + k].r, guard.r) << "n " << n;
      EXPECT_EQ(buf[n + 4 + k].i, guard.i) << "n " << n;
    }
    for (int k = 4; k < n + 4; k++)
      EXPECT_TRUE(buf[k].r != guard.r || buf[k].i != guard.i) << "n " << n << " sample " << k - 4;
  }
}

} // namespace

int main(int argc, char **argv)
{
  testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
