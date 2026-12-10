/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include <gtest/gtest.h>
#include <cstdlib>
#include <stdexcept>
#include "l2_alloc.h"
#include "l2_clock.h"
#include "l2_hex.h"
#include "l2_link.h"
#include "l2_rng.h"

using l2::Bytes;

TEST(l2_hex, round_trip)
{
  Bytes b = {0x00, 0x7f, 0x80, 0xff, 0x12};
  EXPECT_EQ(l2::to_hex(b), "007f80ff12");
  EXPECT_EQ(l2::from_hex("00 7F 80\tff12"), b);
  EXPECT_TRUE(l2::from_hex("").empty());
  EXPECT_THROW(l2::from_hex("abc"), std::invalid_argument);
  EXPECT_THROW(l2::from_hex("zz"), std::invalid_argument);
}

TEST(l2_hex, golden_loader)
{
  auto pdus = l2::load_golden(L2_HARNESS_TEST_DIR "/test_golden.hex");
  ASSERT_EQ(pdus.size(), 2u);
  EXPECT_EQ(pdus[0], Bytes({0x80, 0x01, 0x02, 0x03}));
  EXPECT_EQ(pdus[1], Bytes({0xff}));
  EXPECT_THROW(l2::load_golden("/nonexistent/golden.hex"), std::runtime_error);
}

TEST(l2_rng, deterministic)
{
  l2::Rng a(42), b(42), c(43);
  bool differs = false;
  for (int i = 0; i < 100; i++) {
    uint64_t x = a.next();
    EXPECT_EQ(x, b.next());
    differs |= x != c.next();
  }
  EXPECT_TRUE(differs);
  /* reference xoshiro256** output, pins the sequence across platforms */
  l2::Rng r(0);
  EXPECT_EQ(r.next(), 0x99ec5f36cb75f2b4ULL);
}

TEST(l2_rng, seed_from_test_name_or_env)
{
  if (getenv("L2_SEED"))
    GTEST_SKIP() << "L2_SEED overrides the name-derived seed";
  uint64_t s = l2::test_seed();
  EXPECT_EQ(s, l2::test_seed());
  EXPECT_EQ(l2::Rng().seed(), s);
  setenv("L2_SEED", "1234", 1);
  EXPECT_EQ(l2::test_seed(), 1234u);
  unsetenv("L2_SEED");
}

TEST(l2_rng, ranges)
{
  l2::Rng r(7);
  for (int i = 0; i < 10000; i++) {
    EXPECT_LT(r.below(10), 10u);
    double u = r.uniform();
    EXPECT_GE(u, 0.0);
    EXPECT_LT(u, 1.0);
  }
}

TEST(l2_clock, callbacks_every_ms)
{
  l2::Clock clock(100);
  std::vector<uint64_t> a, b;
  clock.on_tick([&](uint64_t now) { a.push_back(now); });
  clock.on_tick([&](uint64_t now) { b.push_back(now); });
  clock.advance(3);
  EXPECT_EQ(clock.now(), 103u);
  EXPECT_EQ(a, std::vector<uint64_t>({101, 102, 103}));
  EXPECT_EQ(a, b);
}

TEST(l2_link, ideal_with_delay)
{
  l2::Rng rng(1);
  l2::Clock clock;
  l2::Link::Config cfg;
  cfg.delay_ms = 5;
  l2::Link link(rng, clock, cfg);
  for (uint8_t i = 0; i < 10; i++)
    link.send(Bytes{i});
  std::vector<Bytes> rx;
  auto sink = [&](const Bytes &b) { rx.push_back(b); };
  clock.advance(4);
  EXPECT_EQ(link.deliver_due(sink), 0u);
  clock.advance(1);
  EXPECT_EQ(link.deliver_due(sink), 10u);
  for (uint8_t i = 0; i < 10; i++)
    EXPECT_EQ(rx[i], Bytes{i});
  EXPECT_EQ(link.counters().delivered, 10u);
}

TEST(l2_link, impairment_statistics)
{
  const int n = 20000;
  l2::Rng rng(12345);
  l2::Clock clock;
  l2::Link::Config cfg;
  cfg.loss = 0.1;
  cfg.dup = 0.05;
  cfg.reorder = 0.2;
  cfg.reorder_max_ms = 10;
  cfg.delay_ms = 2;
  l2::Link link(rng, clock, cfg);
  uint32_t last = 0;
  int reordered = 0;
  for (uint32_t i = 0; i < n; i++) {
    link.send(Bytes{uint8_t(i >> 24), uint8_t(i >> 16), uint8_t(i >> 8), uint8_t(i)});
    clock.advance(1);
    link.deliver_due([&](const Bytes &b) {
      uint32_t sn = b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3];
      reordered += sn < last;
      last = sn;
    });
  }
  clock.advance(20);
  link.deliver_due([](const Bytes &) {});
  const auto &c = link.counters();
  EXPECT_EQ(c.sent, uint64_t(n));
  EXPECT_NEAR(double(c.lost) / n, 0.1, 0.01);
  EXPECT_NEAR(double(c.duplicated) / (n - c.lost), 0.05, 0.01);
  EXPECT_EQ(c.delivered, c.sent - c.lost + c.duplicated);
  EXPECT_EQ(link.in_flight(), 0u);
  EXPECT_GT(reordered, n / 20);
}

TEST(l2_alloc, counts_malloc)
{
  l2_alloc_reset();
  EXPECT_EQ(l2_alloc_count(), 0u);
  void *volatile p = malloc(16);
  void *volatile q = calloc(2, 8);
  p = realloc(p, 32);
  free(p);
  free(q);
  EXPECT_EQ(l2_alloc_count(), 3u);
}
