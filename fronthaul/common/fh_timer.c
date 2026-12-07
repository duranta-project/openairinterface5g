/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "fh_timer.h"
#include "fh_symbol.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>
#include <rte_eal.h>
#include <rte_cycles.h>

#define NS_PER_SEC 1000000000ULL
#define NS_PER_MS 1000000ULL
#define NS_PER_FRAME (10 * NS_PER_MS)

static uint64_t get_gps_utc_ns(void)
{
  struct timespec ts;
  clock_gettime(CLOCK_REALTIME, &ts);
  return ((uint64_t)ts.tv_sec - GPS_EPOCH_OFFSET_UNIX + GPS_LEAP_SECONDS) * NS_PER_SEC + ts.tv_nsec;
}

static uint64_t get_gps_tai_ns(void)
{
  struct timespec ts;
  clock_gettime(CLOCK_REALTIME, &ts);
  return ((uint64_t)ts.tv_sec - GPS_EPOCH_OFFSET_UNIX - GPS_TAI_LAG_SECONDS) * NS_PER_SEC + ts.tv_nsec;
}

static void fh_timer_apply_timebase(fh_timer_t *timer, fh_clock_timebase_t timebase)
{
  /* Only TAI is special-cased; anything else uses UTC. */
  timer->timebase = (timebase == FH_CLOCK_TAI) ? FH_CLOCK_TAI : FH_CLOCK_UTC;
  timer->get_gps_ns = (timebase == FH_CLOCK_TAI) ? get_gps_tai_ns : get_gps_utc_ns;
}

static void fh_timer_seed_from_now(fh_timer_t *timer)
{
  uint64_t total_syms_per_ms = 14 << timer->numerology;
  uint64_t gps_now = timer->get_gps_ns();
  typedef unsigned __int128 int128;
  uint64_t s_abs = (uint64_t)((int128)gps_now * total_syms_per_ms / NS_PER_MS);
  rte_atomic64_set(&timer->s_abs, s_abs);
  timer->next_s_abs = s_abs + 1;
  timer->target_gps_ns = (uint64_t)((int128)timer->next_s_abs * NS_PER_MS / total_syms_per_ms);
}

void fh_timer_tick(fh_timer_t *timer)
{
  if (!timer->running)
    return;

  uint64_t now = timer->get_gps_ns();
  if (now >= timer->target_gps_ns) {
    typedef unsigned __int128 int128;
    uint64_t total_syms_per_ms = 14 << timer->numerology;

    // 1. Calculate how many symbols *should* have elapsed up to 'now'
    // This catches up if the clock jumped forward, or processes at least 1 symbol.
    uint64_t expected_s_abs = (uint64_t)((int128)now * total_syms_per_ms / NS_PER_MS);

    // PTP sync backwards adjustment - don't run callbacks until we catch up to the previously expected symbol index
    if (expected_s_abs < timer->next_s_abs) {
      return;
    }

    // 2. Drive the loop using the absolute symbol counter, not the volatile 'now' time
    while (timer->next_s_abs <= expected_s_abs && timer->running) {
      uint64_t s_abs = timer->next_s_abs;
      rte_atomic64_set(&timer->s_abs, s_abs);

      // Execute all registered callbacks
      for (int i = 0; i < timer->num_cbs; i++) {
        timer->cbs[i].fn(s_abs, timer->cbs[i].user_data);
      }

      // Prepare for next symbol
      timer->next_s_abs++;
    }

    // 3. Recalculate the next target timestamp based purely on the new symbol index
    timer->target_gps_ns = (uint64_t)((int128)timer->next_s_abs * NS_PER_MS / total_syms_per_ms);
  }
}

int fh_timer_init(fh_timer_t *timer, int numerology)
{
  if (numerology < 0 || numerology > 3)
    return -1;

  timer->numerology = numerology;
  timer->num_cbs = 0;
  timer->running = true;
  fh_timer_apply_timebase(timer, FH_CLOCK_UTC);

  uint64_t total_syms_per_ms = 14 << numerology;
  timer->ns_per_symbol = NS_PER_MS / total_syms_per_ms;
  timer->symbols_per_frame = 10 * total_syms_per_ms;
  timer->slots_per_frame = 10 << numerology;

  fh_timer_seed_from_now(timer);
  return 0;
}

void fh_timer_set_timebase(fh_timer_t *timer, fh_clock_timebase_t timebase)
{
  fh_timer_apply_timebase(timer, timebase);
  fh_timer_seed_from_now(timer);
}

int fh_timer_register_cb(fh_timer_t *timer, fh_timer_cb cb, void *user_data)
{
  if (timer->num_cbs >= MAX_FH_TIMER_CBS)
    return -1;

  timer->cbs[timer->num_cbs].fn = cb;
  timer->cbs[timer->num_cbs].user_data = user_data;
  timer->num_cbs++;

  return 0;
}

void fh_timer_stop(fh_timer_t *timer)
{
  timer->running = false;
}

void fh_timer_wait_symbol_end(const fh_timer_t *timer, uint64_t s_abs)
{
  typedef __int128_t int128;
  uint64_t total_syms_per_ms = 14 << timer->numerology;
  // Round up: the first ns that fh_timer_get_current_symbol() maps to s_abs + 1.
  const uint64_t target_gps_ns = (uint64_t)(((int128)(s_abs + 1) * NS_PER_MS + total_syms_per_ms - 1) / total_syms_per_ms);
  for (uint64_t now = timer->get_gps_ns(); now < target_gps_ns; now = timer->get_gps_ns()) {
    const uint64_t remaining = target_gps_ns - now;
    struct timespec ts = {.tv_sec = remaining / NS_PER_SEC, .tv_nsec = remaining % NS_PER_SEC};
    nanosleep(&ts, NULL);
  }
}

int fh_timer_get_utc_anchor_point(fh_timer_t *timer, uint64_t *hyper_frame, uint32_t *frame, uint32_t *slot, struct timespec *ts)
{
  if (!timer || !hyper_frame || !frame || !slot || !ts)
    return -1;
  uint64_t absolute_gps_symbol = fh_timer_get_current_symbol(timer);
  absolute_gps_symbol -= absolute_gps_symbol % NR_SYMBOLS_PER_SLOT; // Round down to start of current slot
  uint64_t absolute_slot = absolute_gps_symbol / NR_SYMBOLS_PER_SLOT;
  uint32_t slots_per_frame = fh_slots_per_frame(timer->numerology);
  *hyper_frame = (absolute_slot / slots_per_frame) / FH_FRAMES_PER_HYPER_FRAME;
  *frame = (absolute_slot / slots_per_frame) % FH_FRAMES_PER_HYPER_FRAME;
  *slot = absolute_slot % slots_per_frame;

  uint64_t total_syms_per_sec = (NR_SYMBOLS_PER_SLOT * 1000) << timer->numerology;
  uint64_t leftover_syms = absolute_gps_symbol % total_syms_per_sec;
  /* Invert get_gps_ns(): system_sec = gps_sec + epoch - clock_to_gps */
  int64_t clock_to_gps = (timer->timebase == FH_CLOCK_TAI) ? -(int64_t)GPS_TAI_LAG_SECONDS : (int64_t)GPS_UTC_LEAP_SECONDS;
  ts->tv_sec = (absolute_gps_symbol / total_syms_per_sec) + GPS_EPOCH_OFFSET_UNIX - clock_to_gps;
  // Retain the slot duration from TS 38.211, 4.3.2; rounding each symbol first biases the slot anchor.
  ts->tv_nsec = leftover_syms * 1000000000ULL / total_syms_per_sec;
  return 0;
}

uint64_t fh_timer_get_current_symbol(fh_timer_t *timer)
{
  uint64_t gps_now = timer->get_gps_ns();

  typedef unsigned __int128 int128;
  uint64_t total_syms_per_ms = 14 << timer->numerology;

  uint64_t cur_s_abs = (uint64_t)((int128)gps_now * total_syms_per_ms / NS_PER_MS);
  return cur_s_abs;
}
