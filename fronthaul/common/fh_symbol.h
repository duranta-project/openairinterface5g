/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#ifndef FH_SYMBOL_H
#define FH_SYMBOL_H

#include <stdint.h>
#include "common/utils/nr/nr_common.h"

#ifdef __cplusplus
extern "C" {
#endif

// Arithmetic on absolute symbols, the fh_timer clock: symbols since the GPS epoch, counted at the
// carrier's numerology mu. A frame is 10 ms, a hyper frame 1024 frames.

#define FH_SUBFRAMES_PER_FRAME 10
#define FH_FRAMES_PER_HYPER_FRAME 1024
#define FH_MAX_SLOTS_PER_FRAME (FH_SUBFRAMES_PER_FRAME << 4) // numerology 4
// Bytes of a per-symbol bitmask covering a TDD period of up to 10 ms at numerology 2
#define FH_SYMBOL_BITMASK_SIZE ((NR_SYMBOLS_PER_SLOT * FH_SUBFRAMES_PER_FRAME * 4 + 7) / 8)

// A TDD period of tdd_pattern_length_slots slots: num_dl_slots DL slots, one slot of num_dl_symbols
// DL symbols then num_ul_symbols UL symbols, and num_ul_slots UL slots
typedef struct {
  uint32_t num_ul_slots;
  uint32_t num_dl_slots;
  uint32_t num_ul_symbols;
  uint32_t num_dl_symbols;
  uint32_t tdd_pattern_length_slots;
} fh_tdd_pattern_t;

static inline uint32_t fh_slots_per_frame(int mu)
{
  return FH_SUBFRAMES_PER_FRAME << mu;
}

static inline uint32_t fh_symbols_per_frame(int mu)
{
  return fh_slots_per_frame(mu) * NR_SYMBOLS_PER_SLOT;
}

// Whole symbols in a duration, with the symbol duration itself rounded down to whole microseconds
static inline uint32_t fh_us_to_symbols(int mu, uint32_t us)
{
  uint32_t symbol_duration_us = 1000 / (1 << mu) / NR_SYMBOLS_PER_SLOT;
  return us / symbol_duration_us;
}

static inline uint64_t fh_absolute_symbol(int mu, uint64_t hyper_frame, uint32_t frame, uint32_t slot, uint32_t symbol)
{
  return ((hyper_frame * FH_FRAMES_PER_HYPER_FRAME + frame) * fh_slots_per_frame(mu) + slot) * NR_SYMBOLS_PER_SLOT + symbol;
}

static inline void fh_split_absolute_symbol(int mu, uint64_t absolute_symbol, uint64_t *hyper_frame, int *frame, int *slot, int *symbol)
{
  uint64_t frames = absolute_symbol / fh_symbols_per_frame(mu);
  uint32_t symbol_in_frame = absolute_symbol % fh_symbols_per_frame(mu);
  *hyper_frame = frames / FH_FRAMES_PER_HYPER_FRAME;
  *frame = frames % FH_FRAMES_PER_HYPER_FRAME;
  *slot = symbol_in_frame / NR_SYMBOLS_PER_SLOT;
  *symbol = symbol_in_frame % NR_SYMBOLS_PER_SLOT;
}

// Symbols from the current symbol to the one a C-Plane or U-Plane header names: its 8-bit frame
// number, read relative to the current frame, and its subframe, slot and symbol. Positive is ahead.
static inline int32_t fh_header_symbol_diff(int mu, uint64_t current_absolute_symbol, uint8_t frame_id, int subframe_id, int slot_id, int symbol_id)
{
  int32_t symbols_per_frame = fh_symbols_per_frame(mu);
  int32_t current_symbol_in_frame = current_absolute_symbol % symbols_per_frame;
  int32_t symbol_in_frame = NR_SYMBOLS_PER_SLOT * (slot_id + subframe_id * (1 << mu)) + symbol_id;
  uint8_t current_frame_id = (current_absolute_symbol / symbols_per_frame) % 256;
  int frame_diff = (int)frame_id - (int)current_frame_id;
  if (frame_diff < -128) {
    frame_diff += 256;
  } else if (frame_diff > 127) {
    frame_diff -= 256;
  }
  return frame_diff * symbols_per_frame + symbol_in_frame - current_symbol_in_frame;
}

static inline void fh_bitmap_set(uint8_t *bits, uint64_t bit)
{
  bits[bit / 8] |= 1 << (bit % 8);
}

static inline int fh_bitmap_test(const uint8_t *bits, uint64_t bit)
{
  return bits[bit / 8] & (1 << (bit % 8));
}

#ifdef __cplusplus
}
#endif

#endif /* FH_SYMBOL_H */
