/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include <stdio.h>
#include <stdint.h>
#include <assert.h>
#include <string.h>
#include <stdlib.h>
#include "fh_compression.h"
#include "fh_compression_scalar.h"

void exit_function(const char *file, const char *function, const int line, const char *s, const int assertflag)
{
  fprintf(stderr, "Error at %s:%s:%d - %s\n", file, function, line, s ? s : "None");
  exit(1);
}

static void test_bfp_roundtrip(void)
{
  printf("Testing BFP compress/decompress round-trip...\n");
  const int n_prb = 1;
  const int iq_bits = 9;
  int16_t src[FH_VALS_PER_PRB];
  for (int i = 0; i < FH_VALS_PER_PRB; i += 2) {
    src[i] = 100;
    src[i + 1] = -200;
  }
  int8_t compressed[FH_COMP_PRB_BYTES(iq_bits)];
  memset(compressed, 0, sizeof(compressed));
  int16_t recovered[FH_VALS_PER_PRB];

  fh_compress_prbs(FH_COMP_BFP, iq_bits, n_prb, src, compressed);
  /* I=100, Q=-200: max_abs=200, lzc=8, exponent=16-9+1-8=0 -> exact round-trip */
  assert((uint8_t)compressed[0] == 0);
  fh_decompress_prbs(FH_COMP_BFP, iq_bits, n_prb, compressed, recovered);

  for (int i = 0; i < FH_VALS_PER_PRB; i++)
    assert(recovered[i] == src[i]);
  printf("BFP round-trip passed!\n");
}

static void test_bfp_known_vector(void)
{
  printf("Testing BFP decompression of hand-constructed vector...\n");
  /* For iq_bits=8, packed values land on byte boundaries so the compressed
   * bytes can be written by hand without bit-arithmetic.
   * exponent=0, I=4 (0x04), Q=-4 (0xFC) for all 12 subcarriers. */
  const int iq_bits = 8;
  const int n_prb = 1;
  int8_t known[FH_COMP_PRB_BYTES(iq_bits)]; /* 1 + 3*8 = 25 bytes */
  memset(known, 0, sizeof(known));
  known[0] = 0; /* exponent */
  for (int i = 0; i < FH_VALS_PER_PRB; i += 2) {
    known[1 + i] = 0x04;          /* I = 4 */
    known[1 + i + 1] = (int8_t)0xFC; /* Q = -4 in 8-bit two's complement */
  }
  int16_t recovered[FH_VALS_PER_PRB];
  fh_decompress_prbs(FH_COMP_BFP, iq_bits, n_prb, known, recovered);
  for (int i = 0; i < FH_VALS_PER_PRB; i += 2) {
    assert(recovered[i] == 4);
    assert(recovered[i + 1] == -4);
  }
  printf("BFP known-vector check passed!\n");
}

#define BFP_MAX_PRB 273
#define BFP_MAX_PRB_BYTES FH_COMP_PRB_BYTES(16)

static int16_t rand_i16(void)
{
  return (int16_t)(rand() & 0xFFFF);
}

/* Random PRBs, many of them edge cases: all zero, all INT16_MIN / INT16_MAX, extremes mixed, and
 * every amplitude so that every exponent occurs. */
static void fill_bfp_prbs(int16_t *iq, int n_prb)
{
  static const int16_t extremes[] = {INT16_MIN, INT16_MIN + 1, -256, -255, -1, 0, 1, 255, 256, INT16_MAX};
  for (int p = 0; p < n_prb; p++) {
    int16_t *v = iq + p * FH_VALS_PER_PRB;
    const int kind = rand() % 6;
    const int amplitude_bits = rand() % 16;
    for (int i = 0; i < FH_VALS_PER_PRB; i++) {
      switch (kind) {
        case 0:
          v[i] = 0;
          break;
        case 1:
          v[i] = INT16_MIN;
          break;
        case 2:
          v[i] = INT16_MAX;
          break;
        case 3:
          v[i] = extremes[rand() % (sizeof(extremes) / sizeof(extremes[0]))];
          break;
        case 4:
          v[i] = (int16_t)(rand_i16() >> (15 - amplitude_bits));
          break;
        default:
          v[i] = rand_i16();
      }
    }
  }
}

/* The selected BFP path (AVX2 on x86, NEON for 9 bits on aarch64) against the scalar kernels, for every
 * width. off = 1 shifts src and dst by one element, off their natural alignment. */
static void test_bfp_vs_scalar(int off)
{
  printf("Testing BFP compress/decompress against the scalar kernels (offset %d)...\n", off);
  static const int sizes[] = {1, 2, 3, 4, 5, 106, 273};
  static int16_t iq_buf[BFP_MAX_PRB * FH_VALS_PER_PRB + 1];
  static int8_t packed_buf[BFP_MAX_PRB * BFP_MAX_PRB_BYTES + 1];
  static int8_t ref_packed[BFP_MAX_PRB * BFP_MAX_PRB_BYTES];
  static int16_t out_buf[BFP_MAX_PRB * FH_VALS_PER_PRB + 1];
  static int16_t ref_out[BFP_MAX_PRB * FH_VALS_PER_PRB];
  int16_t *iq = iq_buf + off;
  int8_t *packed = packed_buf + off;
  int16_t *out = out_buf + off;
  srand(1);
  for (int w = 1; w <= 16; w++) {
    const int iters = w == 9 ? 200 : 20;
    for (int iter = 0; iter < iters; iter++) {
      for (size_t s = 0; s < sizeof(sizes) / sizeof(sizes[0]); s++) {
        const int n_prb = sizes[s];
        const size_t n_bytes = (size_t)n_prb * FH_COMP_PRB_BYTES(w);
        const size_t n_vals = (size_t)n_prb * FH_VALS_PER_PRB;

        fill_bfp_prbs(iq, n_prb);
        fh_compress_prbs(FH_COMP_BFP, w, n_prb, iq, packed);
        fh_bfp_compress_prbs_scalar(w, n_prb, iq, ref_packed);
        assert(memcmp(packed, ref_packed, n_bytes) == 0);

        /* Round trip: each value comes back as (x >> exponent) << exponent. */
        fh_decompress_prbs(FH_COMP_BFP, w, n_prb, packed, out);
        fh_bfp_decompress_prbs_scalar(w, n_prb, packed, ref_out);
        assert(memcmp(out, ref_out, n_vals * sizeof(int16_t)) == 0);
        for (size_t i = 0; i < n_vals; i++) {
          const int exponent = (uint8_t)packed[(i / FH_VALS_PER_PRB) * FH_COMP_PRB_BYTES(w)];
          assert(out[i] == (int16_t)((iq[i] >> exponent) * (1 << exponent)));
        }

        /* Arbitrary packed bytes, with exponents 0..31: from 16 on, every value decompresses to 0. */
        for (size_t i = 0; i < n_bytes; i++)
          packed[i] = (int8_t)rand();
        for (int p = 0; p < n_prb; p++)
          packed[p * FH_COMP_PRB_BYTES(w)] = (int8_t)(rand() % 32);
        fh_decompress_prbs(FH_COMP_BFP, w, n_prb, packed, out);
        fh_bfp_decompress_prbs_scalar(w, n_prb, packed, ref_out);
        assert(memcmp(out, ref_out, n_vals * sizeof(int16_t)) == 0);
        for (size_t i = 0; i < n_vals; i++)
          if ((uint8_t)packed[(i / FH_VALS_PER_PRB) * FH_COMP_PRB_BYTES(w)] >= 16)
            assert(out[i] == 0);
      }
    }
  }
  printf("BFP scalar reference check passed!\n");
}

int main(void)
{
  test_bfp_roundtrip();
  test_bfp_known_vector();
  test_bfp_vs_scalar(0);
  test_bfp_vs_scalar(1);
  printf("All compression tests passed!\n");
  return 0;
}
