/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "fh_symbol.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_frame_sizes(void)
{
  assert(fh_slots_per_frame(0) == 10);
  assert(fh_slots_per_frame(1) == 20);
  assert(fh_slots_per_frame(3) == 80);
  assert(fh_symbols_per_frame(1) == 280);
  assert(FH_MAX_SLOTS_PER_FRAME == 160);
}

static void test_us_to_symbols(void)
{
  // Symbol durations rounded down to whole microseconds: 71, 35, 17 and 8 us
  assert(fh_us_to_symbols(0, 71) == 1);
  assert(fh_us_to_symbols(0, 70) == 0);
  assert(fh_us_to_symbols(1, 100) == 2);
  assert(fh_us_to_symbols(1, 500) == 14);
  assert(fh_us_to_symbols(2, 170) == 10);
  assert(fh_us_to_symbols(3, 80) == 10);
}

static void test_split_absolute_symbol(void)
{
  for (int mu = 0; mu <= 3; mu++) {
    uint64_t hyper_frame = 3;
    uint32_t frame = 1023, slot = fh_slots_per_frame(mu) - 1, symbol = 13;
    uint64_t absolute = fh_absolute_symbol(mu, hyper_frame, frame, slot, symbol);
    uint64_t hf;
    int f, s, sym;
    fh_split_absolute_symbol(mu, absolute, &hf, &f, &s, &sym);
    assert(hf == hyper_frame && f == (int)frame && s == (int)slot && sym == (int)symbol);
    // The next symbol starts hyper frame 4
    fh_split_absolute_symbol(mu, absolute + 1, &hf, &f, &s, &sym);
    assert(hf == 4 && f == 0 && s == 0 && sym == 0);
  }
  assert(fh_absolute_symbol(1, 0, 0, 0, 0) == 0);
  assert(fh_absolute_symbol(1, 0, 1, 0, 0) == 280);
  assert(fh_absolute_symbol(1, 1, 0, 0, 0) == 1024 * 280);
}

static void test_header_symbol_diff(void)
{
  const int mu = 1;
  // Now: frame 300 (frame_id 300 % 256 = 44), subframe 2, slot 1, symbol 5
  uint64_t now = fh_absolute_symbol(mu, 0, 300, 2 * 2 + 1, 5);
  assert(fh_header_symbol_diff(mu, now, 44, 2, 1, 5) == 0);
  assert(fh_header_symbol_diff(mu, now, 44, 2, 1, 7) == 2);
  assert(fh_header_symbol_diff(mu, now, 44, 2, 0, 5) == -14);
  assert(fh_header_symbol_diff(mu, now, 44, 3, 1, 5) == 28);
  // The next frame, and the previous one
  assert(fh_header_symbol_diff(mu, now, 45, 2, 1, 5) == 280);
  assert(fh_header_symbol_diff(mu, now, 43, 2, 1, 5) == -280);
  // The 8-bit frame number wraps: frame_id 255 is one behind frame 256, and 0 one ahead of 255
  now = fh_absolute_symbol(mu, 0, 256, 0, 0);
  assert(fh_header_symbol_diff(mu, now, 255, 9, 1, 13) == -1);
  now = fh_absolute_symbol(mu, 0, 255, 9 * 2 + 1, 13);
  assert(fh_header_symbol_diff(mu, now, 0, 0, 0, 0) == 1);
  // Hyper frame boundary
  now = fh_absolute_symbol(mu, 1, 0, 0, 0);
  assert(fh_header_symbol_diff(mu, now, 255, 9, 1, 13) == -1);
}

static void test_bitmap(void)
{
  uint8_t bits[FH_SYMBOL_BITMASK_SIZE];
  memset(bits, 0, sizeof(bits));
  assert(FH_SYMBOL_BITMASK_SIZE * 8 >= 40 * NR_SYMBOLS_PER_SLOT); // 10 ms at numerology 2
  fh_bitmap_set(bits, 0);
  fh_bitmap_set(bits, 9);
  fh_bitmap_set(bits, 40 * NR_SYMBOLS_PER_SLOT - 1);
  assert(fh_bitmap_test(bits, 0));
  assert(!fh_bitmap_test(bits, 1));
  assert(!fh_bitmap_test(bits, 8));
  assert(fh_bitmap_test(bits, 9));
  assert(fh_bitmap_test(bits, 40 * NR_SYMBOLS_PER_SLOT - 1));
  assert(!fh_bitmap_test(bits, 40 * NR_SYMBOLS_PER_SLOT - 2));
}

int main(void)
{
  test_frame_sizes();
  test_us_to_symbols();
  test_split_absolute_symbol();
  test_header_symbol_diff();
  test_bitmap();
  printf("test_fh_symbol: all tests passed\n");
  return 0;
}
