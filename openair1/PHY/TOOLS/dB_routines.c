/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "tools_defs.h"

// 100*log10(1 + (m + 0.5) / 128) in Q8, for the 7 bits m below the leading one of x
static const uint16_t mantissa_dB10_q8[128] = {
    43,   130,  215,  300,  384,  468,  551,  633,  715,  796,  877,  957,  1036, 1115, 1193, 1271, 1348, 1425, 1501,
    1577, 1652, 1726, 1800, 1874, 1947, 2020, 2092, 2164, 2235, 2306, 2376, 2446, 2516, 2585, 2653, 2721, 2789, 2857,
    2924, 2990, 3056, 3122, 3188, 3253, 3317, 3381, 3445, 3509, 3572, 3635, 3697, 3759, 3821, 3883, 3944, 4005, 4065,
    4125, 4185, 4244, 4303, 4362, 4421, 4479, 4537, 4594, 4652, 4709, 4766, 4822, 4878, 4934, 4990, 5045, 5100, 5155,
    5209, 5263, 5317, 5371, 5425, 5478, 5531, 5583, 5636, 5688, 5740, 5792, 5843, 5894, 5945, 5996, 6047, 6097, 6147,
    6197, 6247, 6296, 6345, 6394, 6443, 6491, 6540, 6588, 6636, 6684, 6731, 6778, 6826, 6872, 6919, 6966, 7012, 7058,
    7104, 7150, 7195, 7241, 7286, 7331, 7376, 7420, 7465, 7509, 7553, 7597, 7641, 7685};

// 10*log10(x) in tenths of a dB, rounded, for x > 0. Error at most 0.07 dB.
static int dB10(uint64_t x)
{
  const int e = 63 - __builtin_clzll(x); // x = 2^e * (1 + m / 128 + ...)
  const uint32_t m = (e >= 7 ? x >> (e - 7) : x << (7 - e)) & 127;
  // exponent term in Q16: in Q8, the rounding error of 100*log10(2) adds up to 0.01 dB at e = 63
  return (e * 1972830 + (mantissa_dB10_q8[m] << 8) + (1 << 15)) >> 16; // 1972830 = 100*log10(2) in Q16
}

// 10*log10(x) in dB, rounded; -90 for x = 0, at most 90
int8_t dB_fixed(uint32_t x)
{
  if (x == 0)
    return -90;
  const int dB = (dB10(x) + 5) / 10;
  return dB > 90 ? 90 : dB;
}

// 10*log10(x) in dB, rounded; -90 for x = 0
int dB_fixed64(uint64_t x)
{
  if (x == 0)
    return -90;
  return (dB10(x) + 5) / 10;
}

// 10*log10(x / y) in dB, rounded; 127 for y = 0, -128 for x = 0
int8_t dB_fixed2(uint32_t x, uint32_t y)
{
  if (y == 0)
    return 127;
  if (x == 0)
    return -128;
  const int dB10_ratio = dB10(x) - dB10(y);
  return (dB10_ratio + (dB10_ratio >= 0 ? 5 : -5)) / 10;
}

// 10*log10(x) in tenths of a dB; 0 for x = 0
int16_t dB_fixed_x10(uint32_t x)
{
  if (x == 0)
    return 0;
  return dB10(x);
}

// 10*log10(x) in tenths of a dB; -900 for x = 0
int dB_fixed64_x10(uint64_t x)
{
  if (x == 0)
    return -900;
  return dB10(x);
}
