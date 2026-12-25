/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

// UCI polar coding (TS 38.212 6.3.1.2-6.3.1.4 and 5.3.1, 5.4.1) against a bit-by-bit reference of the spec:
// code length selection, encoder output for N = 32 .. 1024 and E not a multiple of 8, and a noiseless
// encode/decode round trip.

#include "gtest/gtest.h"
#include <algorithm>
#include <cstdint>
#include <random>
#include <vector>

extern "C" {
#include "openair1/PHY/CODING/nrPolar_tools/nr_polar_uci_defs.h"
uint32_t nr_polar_output_length(uint16_t K, uint16_t E, uint8_t n_max);
const uint16_t *nr_polar_sequence_pattern(uint8_t n);
void polar_encoder_fast(uint64_t *A,
                        void *out,
                        int32_t crcmask,
                        uint8_t ones_flag,
                        int8_t messageType,
                        uint16_t messageLength,
                        int aggregation_level);
uint32_t polar_decoder_int16(const int16_t *input,
                             uint64_t *out,
                             uint8_t ones_flag,
                             int8_t messageType,
                             uint16_t messageLength,
                             int aggregation_level);
void crcTableInit(void);
}

namespace {

using Bits = std::vector<uint8_t>;

int ceil_log2(int x)
{
  int n = 0;
  while ((1 << n) < x)
    n++;
  return n;
}

// TS 38.212 5.3.1, in integers: E <= (9/8) 2^(ceil(log2 E) - 1) and K / E < 9 / 16
int ref_output_length(int K, int E, int n_max)
{
  const int c = ceil_log2(E);
  const int n1 = (8 * E <= 9 * (1 << (c - 1)) && 16 * K < 9 * E) ? c - 1 : c;
  const int n2 = ceil_log2(8 * K); // R_min = 1/8
  return 1 << std::max(std::min({n1, n2, n_max}), 5);
}

// TS 38.212 5.1: CRC6 = D^6 + D^5 + 1, CRC11 = D^11 + D^10 + D^9 + D^5 + 1
Bits ref_attach_crc(const Bits &a, int L)
{
  const uint32_t poly = L == 6 ? 0x21 : 0x621; // without the D^L term
  uint32_t r = 0;
  for (uint8_t bit : a) {
    const uint32_t fb = ((r >> (L - 1)) & 1) ^ bit;
    r = (r << 1) & ((1u << L) - 1);
    if (fb)
      r ^= poly;
  }
  Bits c = a;
  for (int i = L - 1; i >= 0; i--)
    c.push_back((r >> i) & 1);
  return c;
}

// TS 38.212 Table 5.4.1.1-1
const int P[32] = {0,  1,  2,  4,  3,  5,  6,  7,  8,  16, 9,  17, 10, 18, 11, 19,
                   12, 20, 13, 21, 14, 22, 15, 23, 24, 25, 26, 28, 27, 29, 30, 31};

int sub_block_J(int n, int N)
{
  return P[32 * n / N] * (N / 32) + n % (N / 32);
}

// TS 38.212 6.3.1.2-6.3.1.4 for UCI without segmentation: CRC, polar coding with I_IL = 0, rate matching with
// I_BIL = 1. Returns the E coded bits f_0 .. f_{E-1}.
Bits ref_uci_encode(const Bits &a, int E)
{
  const int A = a.size();
  const int L = A <= 19 ? 6 : 11;
  const Bits c = ref_attach_crc(a, L);
  const int K = c.size();
  const int n_PC = (K >= 18 && K <= 25) ? 3 : 0;
  const int n_PC_wm = (n_PC && E - K + 3 > 192) ? 1 : 0;
  const int N = ref_output_length(K, E, NR_POLAR_UCI_N_MAX);
  const uint16_t *Q = nr_polar_sequence_pattern(ceil_log2(N)); // ascending reliability

  // 5.4.1.1: frozen positions forced by puncturing or shortening
  std::vector<bool> frozen(N, false);
  if (E < N) {
    if (16 * K <= 7 * E) { // puncturing
      for (int n = 0; n < N - E; n++)
        frozen[sub_block_J(n, N)] = true;
      const int T = 4 * E >= 3 * N ? (3 * N - 2 * E + 3) / 4 : (9 * N - 4 * E + 15) / 16; // ceil(3N/4 - E/2), ceil(9N/16 - E/4)
      for (int n = 0; n < T; n++)
        frozen[n] = true;
    } else { // shortening
      for (int n = E; n < N; n++)
        frozen[sub_block_J(n, N)] = true;
    }
  }
  // 5.3.1.2: the K + n_PC most reliable of the remaining positions, listed from the most reliable
  std::vector<int> Q_I;
  for (int i = N - 1; i >= 0 && (int)Q_I.size() < K + n_PC; i--)
    if (!frozen[Q[i]])
      Q_I.push_back(Q[i]);

  std::vector<bool> info(N, false), pc(N, false);
  for (int q : Q_I)
    info[q] = true;
  for (int i = 0; i < n_PC - n_PC_wm; i++) // least reliable of Q_I
    pc[Q_I[K + n_PC - 1 - i]] = true;
  if (n_PC_wm) { // minimum row weight among the K most reliable, the most reliable of those on ties
    int best = Q_I[0];
    for (int i = 1; i < K; i++)
      if (__builtin_popcount(Q_I[i]) < __builtin_popcount(best))
        best = Q_I[i];
    pc[best] = true;
  }

  // 5.3.1.2: u with parity check bits from the cyclic shift register
  Bits u(N, 0);
  int y[5] = {0};
  for (int n = 0, k = 0; n < N; n++) {
    std::rotate(y, y + 1, y + 5);
    if (!info[n])
      continue;
    if (pc[n]) {
      u[n] = y[0];
    } else {
      u[n] = c[k++];
      y[0] ^= u[n];
    }
  }

  // 5.3.1.2: d = u G_N, G_N = F^{(x) n}
  Bits d = u;
  for (int bit = 1; bit < N; bit <<= 1)
    for (int i = 0; i < N; i++)
      if (i & bit)
        d[i ^ bit] ^= d[i];

  // 5.4.1.1 sub-block interleaving, 5.4.1.2 bit selection
  Bits yb(N), e(E);
  for (int n = 0; n < N; n++)
    yb[n] = d[sub_block_J(n, N)];
  for (int k = 0; k < E; k++) {
    if (E >= N)
      e[k] = yb[k % N];
    else if (16 * K <= 7 * E)
      e[k] = yb[k + N - E];
    else
      e[k] = yb[k];
  }

  // 5.4.1.3 coded bit interleaving: write rows of the triangle, read columns
  int T = 0;
  while (T * (T + 1) / 2 < E)
    T++;
  std::vector<std::vector<int>> v(T, std::vector<int>(T, -1));
  for (int i = 0, k = 0; i < T; i++)
    for (int j = 0; j < T - i; j++)
      if (k < E)
        v[i][j] = e[k++];
  Bits f;
  for (int j = 0; j < T; j++)
    for (int i = 0; i < T - j; i++)
      if (v[i][j] >= 0)
        f.push_back(v[i][j]);
  return f;
}

// polar_encoder_fast takes a_0 in bit A - 1 and outputs f_k in bit k % 64 of word k / 64
uint64_t pack_payload(const Bits &a)
{
  uint64_t p = 0;
  for (uint8_t bit : a)
    p = (p << 1) | bit;
  return p;
}

Bits oai_uci_encode(const Bits &a, int E)
{
  uint64_t payload = pack_payload(a);
  // guard words past the end: the encoder writes only (E + 63) / 64 words
  std::vector<uint64_t> out((E + 63) / 64 + 1, 0);
  // on PUSCH the "aggregation level" argument is E itself
  polar_encoder_fast(&payload, out.data(), 0, 0, NR_POLAR_UCI_PUSCH_MESSAGE_TYPE, a.size(), E);
  Bits f(E);
  for (int k = 0; k < E; k++)
    f[k] = (out[k / 64] >> (k % 64)) & 1;
  return f;
}

Bits random_bits(std::mt19937 &rng, int A)
{
  Bits a(A);
  for (auto &bit : a)
    bit = rng() & 1;
  return a;
}

struct Case {
  int A; // payload bits
  int E; // rate matched length
};

// A from 12 (K = 18, CRC6 with parity check bits) to 64 (K = 75), E covering all three bit selection modes,
// E just above powers of two, E not a multiple of 8 and N from 32 to 1024
const Case cases[] = {
    {12, 32},  {12, 36},  {16, 36},  {19, 36},  {12, 30},   {12, 45},   {20, 36},   {20, 72},   {30, 72},
    {33, 72},  {40, 72},  {16, 144}, {64, 144}, {50, 100},  {24, 61},   {12, 200},  {12, 300},  {13, 251},
    {20, 513}, {64, 576}, {64, 577}, {64, 700}, {64, 1000}, {64, 1023}, {40, 1500}, {64, 1087}, {33, 1001},
};

TEST(nr_polar_uci, output_length_matches_spec)
{
  for (int K = 18; K <= 1023; K++)
    for (int E = K; E <= 8192; E++)
      ASSERT_EQ(nr_polar_output_length(K, E, NR_POLAR_UCI_N_MAX), (uint32_t)ref_output_length(K, E, NR_POLAR_UCI_N_MAX))
          << "K " << K << " E " << E;
  // K / E < 9 / 16 must not be an integer division: E just above a power of two gets the larger code
  EXPECT_EQ(nr_polar_output_length(22, 36, NR_POLAR_UCI_N_MAX), 64u);
  EXPECT_EQ(nr_polar_output_length(18, 36, NR_POLAR_UCI_N_MAX), 32u);
}

TEST(nr_polar_uci, encoder_matches_reference)
{
  crcTableInit();
  std::mt19937 rng(1234);
  for (const Case &t : cases) {
    for (int trial = 0; trial < 20; trial++) {
      const Bits a = random_bits(rng, t.A);
      const Bits ref = ref_uci_encode(a, t.E);
      const Bits oai = oai_uci_encode(a, t.E);
      ASSERT_EQ(oai, ref) << "A " << t.A << " E " << t.E << " N "
                          << ref_output_length(t.A + (t.A <= 19 ? 6 : 11), t.E, NR_POLAR_UCI_N_MAX);
    }
  }
}

TEST(nr_polar_uci, round_trip)
{
  crcTableInit();
  std::mt19937 rng(5678);
  for (const Case &t : cases) {
    for (int trial = 0; trial < 5; trial++) {
      const Bits a = random_bits(rng, t.A);
      const Bits f = oai_uci_encode(a, t.E);
      std::vector<int16_t> llr(t.E);
      for (int k = 0; k < t.E; k++)
        llr[k] = f[k] ? -8 : 8;
      uint64_t decoded[2] = {0};
      ASSERT_EQ(polar_decoder_int16(llr.data(), decoded, 0, NR_POLAR_UCI_PUSCH_MESSAGE_TYPE, t.A, t.E), 0u)
          << "A " << t.A << " E " << t.E;
      EXPECT_EQ(decoded[0], pack_payload(a)) << "A " << t.A << " E " << t.E;
    }
  }
}

} // namespace
