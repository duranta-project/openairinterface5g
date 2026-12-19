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

// 5G-S-TMSI: TS 23.003 2.11, Part1 (rightmost 39 bits) and Part2 (leftmost 9 bits): TS 38.331 6.2.2
TEST(nr_common, fiveg_s_tmsi_part1_part2)
{
  const uint64_t s_tmsi = nr_construct_5g_s_tmsi(0x203, 0x2a, 0xc00000c4);
  EXPECT_EQ(s_tmsi, 0x80eac00000c4ULL);

  const uint64_t part1 = nr_extract_5g_s_tmsi_part1(s_tmsi);
  const uint16_t part2 = nr_extract_5g_s_tmsi_part2(s_tmsi);
  EXPECT_EQ(part1, 0x6ac00000c4ULL);
  EXPECT_EQ(part2, 0x101);
  EXPECT_EQ(nr_build_full_5g_s_tmsi(part1, part2), s_tmsi);

  uint16_t amf_set_id;
  uint8_t amf_pointer;
  uint32_t tmsi;
  nr_deconstruct_5g_s_tmsi(s_tmsi, &amf_set_id, &amf_pointer, &tmsi);
  EXPECT_EQ(amf_set_id, 0x203);
  EXPECT_EQ(amf_pointer, 0x2a);
  EXPECT_EQ(tmsi, 0xc00000c4);
}

int main(int argc, char **argv)
{
  logInit();
  testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
