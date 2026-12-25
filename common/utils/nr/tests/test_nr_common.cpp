/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include <gtest/gtest.h>
extern "C" {
#include "nr_common.h"
#include "common/utils/LOG/log.h"
}

TEST(nr_common, nr_timer) {
  NR_timer_t timer;
  nr_timer_setup(&timer, 10, 1);
  nr_timer_start(&timer);
  EXPECT_TRUE(nr_timer_is_active(&timer));
  EXPECT_FALSE(nr_timer_expired(&timer));
  for (auto i = 0; i < 10; i++) {
    nr_timer_tick(&timer);
  }
  EXPECT_FALSE(nr_timer_is_active(&timer));
  EXPECT_TRUE(nr_timer_expired(&timer));
}

TEST(nr_common, si_window_end_slots)
{
  // 30 kHz SCS (20 slots/frame), w = 20 slots, first SI message: window = frame 0 slots 0..19
  EXPECT_EQ(nr_si_window_end_slots(1, 20, 20, 0, 0), 20);
  EXPECT_EQ(nr_si_window_end_slots(1, 20, 20, 0, 7), 13);
  // second SI message: x = 20, window = frame 1 slots 0..19 -> boundary at start of frame 2
  EXPECT_EQ(nr_si_window_end_slots(2, 20, 20, 0, 3), 17);
  // w = 5 slots ending mid-frame: reference is the next frame boundary
  EXPECT_EQ(nr_si_window_end_slots(1, 5, 20, 0, 2), 18);
  // x = 5: window slots 5..9 of frame 0
  EXPECT_EQ(nr_si_window_end_slots(2, 5, 20, 0, 6), 14);
  // window spans several frames: w = 40 slots at 15 kHz SCS (10 slots/frame)
  EXPECT_EQ(nr_si_window_end_slots(1, 40, 10, 2, 5), 15);
  // window crossing a frame boundary: N = 10, w = 15, x = 15 -> window = frame 1 slot 5 .. frame 2 slot 9
  EXPECT_EQ(nr_si_window_end_slots(2, 15, 10, 0, 5), 15);
  EXPECT_EQ(nr_si_window_end_slots(2, 15, 10, 1, 0), 10);
}

TEST(nr_common, utc_10ms_since_1900)
{
  struct timespec t = {.tv_sec = 0, .tv_nsec = 0};
  EXPECT_EQ(nr_utc_10ms_since_1900(&t, 0), UINT64_C(220898880000));
  // 2026-01-01T00:00:00Z
  t.tv_sec = 1767225600;
  const uint64_t base = (UINT64_C(1767225600) + UINT64_C(2208988800)) * 100;
  EXPECT_EQ(nr_utc_10ms_since_1900(&t, 0), base);
  // rounding to nearest 10 ms
  t.tv_nsec = 4999999;
  EXPECT_EQ(nr_utc_10ms_since_1900(&t, 0), base);
  t.tv_nsec = 5000000;
  EXPECT_EQ(nr_utc_10ms_since_1900(&t, 0), base + 1);
  // offset applied before rounding
  t.tv_nsec = 0;
  EXPECT_EQ(nr_utc_10ms_since_1900(&t, 160000), base + 16);
  EXPECT_EQ(nr_utc_10ms_since_1900(&t, -10000), base - 1);
  t.tv_nsec = 999999999;
  EXPECT_EQ(nr_utc_10ms_since_1900(&t, 0), base + 100);
}


int main(int argc, char **argv)
{
  logInit();
  testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
