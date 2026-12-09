/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/* fh_timer_wait_symbol_end() against a mock CLOCK_REALTIME and nanosleep(). */

#include "fh_timer.h"
#include <errno.h>
#include <stdio.h>
#include <time.h>

#define NS_PER_SEC 1000000000ULL

typedef enum { SLEEP_EXACT, SLEEP_HALF, SLEEP_LATE } sleep_mode_t;

static uint64_t mock_gps_ns;
static sleep_mode_t sleep_mode;
static int sleep_calls;

int __wrap_clock_gettime(clockid_t clk_id, struct timespec *tp)
{
  if (clk_id == CLOCK_REALTIME) {
    const uint64_t unix_ns = mock_gps_ns + (GPS_EPOCH_OFFSET_UNIX - GPS_LEAP_SECONDS) * NS_PER_SEC;
    tp->tv_sec = unix_ns / NS_PER_SEC;
    tp->tv_nsec = unix_ns % NS_PER_SEC;
    return 0;
  }
  extern int __real_clock_gettime(clockid_t clk_id, struct timespec * tp);
  return __real_clock_gettime(clk_id, tp);
}

int __wrap_nanosleep(const struct timespec *req, struct timespec *rem)
{
  const uint64_t ns = req->tv_sec * NS_PER_SEC + req->tv_nsec;
  sleep_calls++;
  switch (sleep_mode) {
    case SLEEP_EXACT:
      mock_gps_ns += ns;
      return 0;
    case SLEEP_HALF: // woken early, e.g. by a signal
      mock_gps_ns += ns / 2 ? ns / 2 : 1;
      errno = EINTR;
      return -1;
    case SLEEP_LATE:
      mock_gps_ns += ns + 5 * 1000000ULL;
      return 0;
  }
  return 0;
}

static int fails;

static void check(int cond, const char *what, uint64_t s_abs)
{
  if (!cond) {
    fprintf(stderr, "FAIL: %s (s_abs %lu)\n", what, s_abs);
    fails++;
  }
}

int main(void)
{
  mock_gps_ns = (1718000000ULL - GPS_EPOCH_OFFSET_UNIX + GPS_LEAP_SECONDS) * NS_PER_SEC;

  fh_timer_t timer;
  if (fh_timer_init(&timer, 1) < 0) {
    fprintf(stderr, "Timer init failed\n");
    return 1;
  }

  // 7 consecutive symbols cover every rounding of a 250000/7 ns symbol boundary.
  const uint64_t s0 = fh_timer_get_current_symbol(&timer);
  for (uint64_t s = s0; s < s0 + 7; s++) {
    // Start halfway into symbol s.
    mock_gps_ns = (uint64_t)((unsigned __int128)s * 1000000 / 28) + 17857;
    check(fh_timer_get_current_symbol(&timer) == s, "start symbol", s);

    sleep_mode = SLEEP_EXACT;
    sleep_calls = 0;
    fh_timer_wait_symbol_end(&timer, s + 4);
    check(fh_timer_get_current_symbol(&timer) == s + 5, "exact sleep returns in the next symbol", s);
    mock_gps_ns--;
    check(fh_timer_get_current_symbol(&timer) == s + 4, "exact sleep returns at the symbol boundary", s);
    mock_gps_ns++;
    check(sleep_calls == 1, "exact sleep sleeps once", s);

    const uint64_t end = mock_gps_ns;
    mock_gps_ns = (uint64_t)((unsigned __int128)s * 1000000 / 28) + 17857;
    sleep_mode = SLEEP_HALF;
    sleep_calls = 0;
    fh_timer_wait_symbol_end(&timer, s + 4);
    check(mock_gps_ns == end, "interrupted sleep returns at the symbol boundary", s);
    check(sleep_calls > 1, "interrupted sleep sleeps again", s);

    mock_gps_ns = (uint64_t)((unsigned __int128)s * 1000000 / 28) + 17857;
    sleep_mode = SLEEP_LATE;
    sleep_calls = 0;
    fh_timer_wait_symbol_end(&timer, s + 4);
    check(sleep_calls == 1, "late wakeup does not sleep again", s);

    // Past and just-ended symbols return without sleeping.
    sleep_calls = 0;
    fh_timer_wait_symbol_end(&timer, s);
    mock_gps_ns = end;
    fh_timer_wait_symbol_end(&timer, s + 4);
    check(sleep_calls == 0, "ended symbol does not sleep", s);
  }

  if (fails)
    return 1;
  printf("ALL TESTS PASSED\n");
  return 0;
}
