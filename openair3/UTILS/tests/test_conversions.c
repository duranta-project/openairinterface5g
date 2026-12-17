/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

#include "openair3/UTILS/conversions.h"
#include "SIMULATION/TOOLS/sim.h"

static int g_failures = 0;

void exit_function(const char *file, const char *function, const int line, const char *s, const int assert)
{
  fprintf(stderr, "exit_function %s:%d %s: %s (assert=%d)\n", file, line, function, s, assert);
  abort();
}

static void run_test(const char *name, int result, int expected)
{
  if (result != expected) {
    fprintf(stderr, "FAIL [%s]: got %d, want %d\n", name, result, expected);
    g_failures++;
  } else {
    printf("PASS [%s]\n", name);
  }
}

/* Repo RNG: seeded by randominit(), reproducible via OAI_RNGSEED. */
static uint32_t rand_u32(void)
{
  const uint32_t out = uniformrandom() * (UINT32_MAX + 1.0);
  return out;
}

static uint64_t rand_u64(void)
{
  const uint64_t hi = rand_u32();
  const uint64_t lo = rand_u32();
  return (hi << 32) | lo;
}

/* Uniform random in [0, 2^bits) for bits in [1..64]. */
static uint64_t rand_bits(unsigned bits)
{
  return bits >= 64 ? rand_u64() : rand_u64() & ((UINT64_C(1) << bits) - 1);
}

/* asn1c-shaped containers: the conversion macros are duck-typed on these fields. */
typedef struct {
  uint8_t *buf;
  size_t size;
} test_octet_string_t;

typedef struct {
  uint8_t *buf;
  size_t size;
  int bits_unused;
} test_bit_string_t;

/* Run BODY in a child and require it to die: DevCheck/DevAssert abort. */
#define RUN_DEATH_TEST(NAME, ...)                                                                      \
  do {                                                                                                 \
    fflush(NULL);                                                                                      \
    const pid_t child_ = fork();                                                                       \
    if (child_ == 0) {                                                                                 \
      __VA_ARGS__;                                                                                     \
      _exit(0); /* guard did not fire */                                                               \
    }                                                                                                  \
    int status_ = 0;                                                                                   \
    const bool died_ = child_ >= 0 && waitpid(child_, &status_, 0) == child_                           \
                       && (WIFSIGNALED(status_) || (WIFEXITED(status_) && WEXITSTATUS(status_) != 0)); \
    run_test((NAME), died_, 1);                                                                        \
  } while (0)

/* pack_be / unpack_be: round trip, byte order and width truncation. */
static void test_pack_unpack_be(void)
{
  int ok = 1;
  for (size_t n = 1; n <= 8; n++) {
    const uint64_t mask = n == 8 ? UINT64_MAX : (UINT64_C(1) << (8 * n)) - 1;
    for (int t = 0; t < 64; t++) {
      const uint64_t v = rand_bits(8 * n);
      uint8_t buf[8];
      pack_be(v, buf, n);
      for (size_t i = 0; i < n; i++) {
        const uint8_t want = (v >> (8 * (n - 1 - i))) & 0xff;
        ok &= buf[i] == want;
      }
      ok &= unpack_be(buf, n) == v;

      const uint64_t full = rand_u64();
      pack_be(full, buf, n);
      ok &= unpack_be(buf, n) == (full & mask);
    }
  }
  run_test("pack_be_unpack_be_1..8", ok, 1);
}

/* OCTET STRING: PACK_/UNPACK_OCTET_STRING for widths 1..8. */
static void test_octet_string(void)
{
  int ok = 1;
  for (int t = 0; t < 64; t++) {
    for (size_t n = 1; n <= 8; n++) {
      const uint64_t v = rand_bits(8 * n);
      test_octet_string_t packed = {0};
      PACK_OCTET_STRING(v, &packed, n);
      uint64_t out = 0;
      UNPACK_OCTET_STRING(&packed, out, n);
      ok &= packed.size == n && out == v;
      free(packed.buf);
    }
  }

  const uint64_t v8 = rand_bits(8);
  const uint64_t v16 = rand_bits(16);
  const uint64_t v24 = rand_bits(24);
  const uint64_t v32 = rand_bits(32);
  const uint64_t v40 = rand_bits(40);
  const uint64_t v48 = rand_bits(48);
  test_octet_string_t s8 = {0}, s16 = {0}, s24 = {0}, s32 = {0}, s40 = {0}, s48 = {0};
  PACK_OCTET_STRING(v8, &s8, 1);
  PACK_OCTET_STRING(v16, &s16, 2);
  PACK_OCTET_STRING(v24, &s24, 3);
  PACK_OCTET_STRING(v32, &s32, 4);
  PACK_OCTET_STRING(v40, &s40, 5);
  PACK_OCTET_STRING(v48, &s48, 6);
  ok &= s8.size == 1 && s16.size == 2 && s24.size == 3;
  ok &= s32.size == 4 && s40.size == 5 && s48.size == 6;

  uint8_t r8 = 0;
  uint16_t r16 = 0;
  uint32_t r24 = 0, r32 = 0;
  uint64_t r40 = 0, r48 = 0;
  UNPACK_OCTET_STRING(&s8, r8, 1);
  UNPACK_OCTET_STRING(&s16, r16, 2);
  UNPACK_OCTET_STRING(&s24, r24, 3);
  UNPACK_OCTET_STRING(&s32, r32, 4);
  UNPACK_OCTET_STRING(&s40, r40, 5);
  UNPACK_OCTET_STRING(&s48, r48, 6);
  ok &= r8 == v8 && r16 == v16 && r24 == v24;
  ok &= r32 == v32 && r40 == v40 && r48 == v48;

  free(s8.buf);
  free(s16.buf);
  free(s24.buf);
  free(s32.buf);
  free(s40.buf);
  free(s48.buf);

  run_test("octet_string_family", ok, 1);

  uint8_t bad_size_buf[] = {0xde, 0xad};
  test_octet_string_t bad_size = {.buf = bad_size_buf, .size = 2};
  RUN_DEATH_TEST("octet_string_wrong_size_aborts", {
    uint16_t out = 0;
    UNPACK_OCTET_STRING(&bad_size, out, 3);
  });
  uint8_t narrow_buf[] = {0xde, 0xad, 0xbe, 0xef};
  test_octet_string_t narrow = {.buf = narrow_buf, .size = 4};
  RUN_DEATH_TEST("octet_string_narrow_destination_aborts", {
    uint8_t out = 0;
    UNPACK_OCTET_STRING(&narrow, out, 4);
  });
}

/* BIT STRING: full-octet macros, left-aligned pack/unpack, fixed-width helpers. */
static void test_bit_string(void)
{
  int ok = 1;

  for (int t = 0; t < 64; t++) {
    for (size_t n = 1; n <= 7; n++) {
      const uint64_t v = rand_bits(8 * n);
      test_bit_string_t bs = {0};
      PACK_BIT_STRING(v, &bs, n);
      ok &= bs.size == n && bs.bits_unused == 0;
      uint64_t out = 0;
      UNPACK_BIT_STRING(&bs, out, n);
      ok &= out == v;
      free(bs.buf);
    }
  }

  for (unsigned bits = 1; bits <= 63; bits++) {
    const unsigned n = (bits + 7) / 8;
    const int u = (8 - (bits & 7)) & 7;
    for (int t = 0; t < 16; t++) {
      const uint64_t v = rand_bits(bits);
      test_bit_string_t bs = {0};
      pack_bit_string(v, &bs.buf, &bs.size, &bs.bits_unused, bits);
      ok &= bs.size == n && bs.bits_unused == u;
      ok &= u == 0 || (unpack_be(bs.buf, n) & ((UINT64_C(1) << u) - 1)) == 0;
      ok &= unpack_bit_string(bs.buf, bs.size, bs.bits_unused, bits) == v;
      free(bs.buf);
    }
  }

  for (int t = 0; t < 64; t++) {
    const uint64_t nrcell = rand_bits(36);
    const uint64_t gnb = rand_bits(28);
    const uint64_t enb = rand_bits(20);
    const uint32_t ipv4 = rand_bits(32);

    test_bit_string_t nr = {0}, g = {0}, e = {0}, ip = {0};
    NR_CELL_ID_TO_BIT_STRING(nrcell, &nr);
    MACRO_GNB_ID_TO_BIT_STRING(gnb, &g);
    MACRO_ENB_ID_TO_BIT_STRING(enb, &e);
    TRANSPORT_LAYER_ADDRESS_IPv4_TO_BIT_STRING(ipv4, &ip);

    ok &= nr.size == 5 && nr.bits_unused == 4;
    ok &= g.size == 4 && g.bits_unused == 4;
    ok &= e.size == 3 && e.bits_unused == 4;
    ok &= ip.size == 4 && ip.bits_unused == 0;

    uint64_t nrcell_out = 0;
    uint64_t gnb_out = 0;
    uint32_t ipv4_out = 0;
    BIT_STRING_TO_NR_CELL_IDENTITY(&nr, nrcell_out);
    MACRO_BIT_STRING_TO_GNB_ID(&g, gnb_out);
    BIT_STRING_TO_TRANSPORT_LAYER_ADDRESS_IPv4(&ip, ipv4_out);
    ok &= nrcell_out == nrcell && gnb_out == gnb && ipv4_out == ipv4;

    free(nr.buf);
    free(g.buf);
    free(e.buf);
    free(ip.buf);
  }

  run_test("bit_string", ok, 1);

  uint8_t bad_unused_buf[] = {0x80};
  test_bit_string_t bad_unused = {.buf = bad_unused_buf, .size = 1, .bits_unused = 7};
  RUN_DEATH_TEST("bit_string_wrong_unused_bits_aborts",
                 { unpack_bit_string(bad_unused.buf, bad_unused.size, bad_unused.bits_unused, 6); });
}

static void test_tla_ipv4(void)
{
  /* 192.0.2.1 (C0 00 02 01) */
  const uint8_t expect[4] = {0xc0, 0x00, 0x02, 0x01};
  in_addr_t addr;
  memcpy(&addr, expect, 4);

  test_bit_string_t bs = {0};
  TRANSPORT_LAYER_ADDRESS_IPv4_TO_BIT_STRING(addr, &bs);
  int ok = bs.size == 4 && bs.bits_unused == 0 && memcmp(bs.buf, expect, 4) == 0;

  in_addr_t round = 0;
  BIT_STRING_TO_TRANSPORT_LAYER_ADDRESS_IPv4(&bs, round);
  ok &= memcmp(&round, expect, 4) == 0;

  free(bs.buf);
  run_test("tla_ipv4_192.0.2.1_wire_bytes", ok, 1);
}

int main(void)
{
  randominit();
  test_pack_unpack_be();
  test_octet_string();
  test_bit_string();
  test_tla_ipv4();

  if (g_failures > 0) {
    fprintf(stderr, "\n%d test(s) FAILED.\n", g_failures);
    return 1;
  }
  printf("\nAll tests passed.\n");
  return 0;
}
