/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include <gtest/gtest.h>
#include <atomic>
#include <cstring>
#include <sched.h>
#include <thread>
#include <vector>
extern "C" {
#include "pktbuf.h"
#include "common/utils/ds/spsc_q.h"
#include "l2_alloc.h"
}

static const pktbuf_class_cfg_t small_mtu[] = {{256, 4}, {2048, 4}, {9216, 0}};

static pktbuf_stats_t stats(pktbuf_pool_t *pool, int cls)
{
  pktbuf_stats_t s;
  pktbuf_pool_stats(pool, cls, &s);
  return s;
}

TEST(pktbuf, window)
{
  pktbuf_pool_t *pool = pktbuf_pool_create("test", small_mtu, 3);
  pkt_t *p = pkt_alloc(pool, PKTBUF_HEADROOM, 100);
  ASSERT_NE(p, nullptr);
  uint8_t *start = pkt_data(p);
  EXPECT_EQ(pkt_len(p), 100u);
  EXPECT_EQ(pkt_headroom(p), 64u);
  EXPECT_EQ(pkt_tailroom(p), 256u - 164);

  EXPECT_EQ(pkt_push_head(p, 3), start - 3);
  EXPECT_EQ(pkt_len(p), 103u);
  EXPECT_EQ(pkt_headroom(p), 61u);
  EXPECT_EQ(pkt_push_tail(p, 4), start + 100);
  EXPECT_EQ(pkt_len(p), 107u);
  EXPECT_EQ(pkt_tailroom(p), 256u - 168);
  EXPECT_EQ(pkt_pull_head(p, 3), start);
  pkt_trim_tail(p, 4);
  EXPECT_EQ(pkt_len(p), 100u);
  EXPECT_EQ(pkt_headroom(p) + pkt_len(p) + pkt_tailroom(p), 256u);

  pkt_free(p);
  pktbuf_pool_destroy(pool);
}

TEST(pktbuf, window_overrun)
{
  GTEST_FLAG_SET(death_test_style, "threadsafe");
  pktbuf_pool_t *pool = pktbuf_pool_create("test", small_mtu, 3);
  pkt_t *p = pkt_alloc(pool, 8, 100);
  EXPECT_DEATH(pkt_push_head(p, 9), "Assertion");
  EXPECT_DEATH(pkt_pull_head(p, 101), "Assertion");
  EXPECT_DEATH(pkt_push_tail(p, pkt_tailroom(p) + 1), "Assertion");
  EXPECT_DEATH(pkt_trim_tail(p, 101), "Assertion");
  pkt_free(p);
  pktbuf_pool_destroy(pool);
}

TEST(pktbuf, class_choice)
{
  pktbuf_pool_t *pool = pktbuf_pool_create("test", small_mtu, 3);
  EXPECT_EQ(pktbuf_pool_classes(pool), 2); /* the count 0 class is not created */

  pkt_t *a = pkt_alloc(pool, 64, 256 - 64 - PKTBUF_TAILROOM);
  pkt_t *b = pkt_alloc(pool, 64, 256 - 64 - PKTBUF_TAILROOM + 1);
  pkt_t *c = pkt_alloc(pool, 64, 1518);
  EXPECT_EQ(a->size, 256u);
  EXPECT_EQ(b->size, 2048u);
  EXPECT_EQ(c->size, 2048u);
  /* no jumbo class: a 9000 B packet does not fit anywhere */
  EXPECT_EQ(pkt_alloc(pool, 64, 9000), nullptr);
  EXPECT_EQ(pkt_alloc(pool, UINT32_MAX, UINT32_MAX), nullptr);
  EXPECT_EQ(stats(pool, 1).exhausted, 0u);

  pkt_free(a);
  pkt_free(b);
  pkt_free(c);
  pktbuf_pool_destroy(pool);
}

TEST(pktbuf, exhaustion)
{
  pktbuf_pool_t *pool = pktbuf_pool_create("test", small_mtu, 3);
  pkt_t *p[4];
  for (auto &x : p) {
    x = pkt_alloc(pool, 0, 10);
    ASSERT_NE(x, nullptr);
  }
  /* the small class is empty: refused, never taken from the larger class */
  EXPECT_EQ(pkt_alloc(pool, 0, 10), nullptr);
  EXPECT_EQ(stats(pool, 0).exhausted, 1u);
  EXPECT_EQ(stats(pool, 1).alloc, 0u);

  pkt_free(p[2]);
  p[2] = pkt_alloc(pool, 0, 10);
  EXPECT_NE(p[2], nullptr);
  for (auto x : p)
    pkt_free(x);
  pktbuf_pool_destroy(pool);
}

TEST(pktbuf, pool_low)
{
  pktbuf_pool_t *pool = pktbuf_pool_create("test", small_mtu, 3);
  EXPECT_FALSE(pktbuf_pool_low(pool, 2));
  pkt_t *p[4];
  for (auto &x : p)
    x = pkt_alloc(pool, 0, 10);
  EXPECT_TRUE(pktbuf_pool_low(pool, 2)) << "the small class is empty";
  pkt_free(p[0]);
  EXPECT_FALSE(pktbuf_pool_low(pool, 2));
  for (int i = 1; i < 4; i++)
    pkt_free(p[i]);
  pktbuf_pool_destroy(pool);
}

TEST(pktbuf, accounting)
{
  pktbuf_pool_t *pool = pktbuf_pool_create("test", small_mtu, 3);
  pkt_free(nullptr);

  /* a thread takes and frees every small packet, then exits: its cache must go back */
  std::thread([pool] {
    pkt_t *p[4];
    for (auto &x : p)
      x = pkt_alloc(pool, 0, 10);
    for (auto x : p) {
      ASSERT_NE(x, nullptr);
      pkt_free(x);
    }
  }).join();

  pkt_t *p[4];
  for (auto &x : p) {
    x = pkt_alloc(pool, 0, 10);
    ASSERT_NE(x, nullptr);
  }
  pktbuf_stats_t s = stats(pool, 0);
  EXPECT_EQ(s.alloc, 8u);
  EXPECT_EQ(s.free, 4u);
  EXPECT_EQ(s.in_use, 4u);
  EXPECT_EQ(s.in_use_max, 4u);
  for (auto x : p)
    pkt_free(x);
  EXPECT_EQ(stats(pool, 0).in_use, 0u);
  pktbuf_pool_destroy(pool); /* asserts every packet is back */
}

TEST(pktbuf, copy_in)
{
  pktbuf_pool_t *pool = pktbuf_pool_create("test", small_mtu, 3);
  const char msg[] = "payload";
  pktbuf_copies_t before = pktbuf_copies();
  pkt_t *p = pkt_copy_in(pool, PKTBUF_HEADROOM, msg, sizeof(msg));
  ASSERT_NE(p, nullptr);
  EXPECT_EQ(pkt_headroom(p), (uint32_t)PKTBUF_HEADROOM);
  EXPECT_EQ(memcmp(pkt_data(p), msg, sizeof(msg)), 0);
  pktbuf_copies_t after = pktbuf_copies();
  EXPECT_EQ(after.calls - before.calls, 1u);
  EXPECT_EQ(after.bytes - before.bytes, sizeof(msg));
  pkt_free(p);
  pktbuf_pool_destroy(pool);
}

TEST(pktbuf, no_heap_in_steady_state)
{
  static const pktbuf_class_cfg_t cfg[] = {{256, 1024}, {2048, 1024}};
  pktbuf_pool_t *pool = pktbuf_pool_create("test", cfg, 2);
  pkt_t *p[64];
  for (int warm = 0; warm < 2; warm++) {
    uint64_t before = l2_alloc_count();
    for (int round = 0; round < 1000; round++) {
      for (int i = 0; i < 64; i++)
        p[i] = pkt_alloc(pool, PKTBUF_HEADROOM, (i % 2) ? 40 : 1500);
      for (auto x : p)
        pkt_free(x);
    }
    if (warm) {
      EXPECT_EQ(l2_alloc_count() - before, 0u);
    }
  }
  pktbuf_pool_destroy(pool);
}

/* producers take packets and pass them to consumers, which free them; a
 * packet handed out twice or lost fails the test */
TEST(pktbuf, stress)
{
  const int pairs = 4;
  const uint32_t per_producer = 10000000 / pairs;
  static const pktbuf_class_cfg_t cfg[] = {{256, 1024}};
  pktbuf_pool_t *pool = pktbuf_pool_create("stress", cfg, 1);
  std::vector<spsc_q_t> q(pairs);
  for (auto &x : q)
    ASSERT_TRUE(spsc_q_alloc(&x, 256, sizeof(pkt_t *)));
  std::atomic<int> errors{0};
  const uint32_t used = 0x55534544;

  std::vector<std::thread> th;
  for (int t = 0; t < pairs; t++) {
    th.emplace_back([&, t] {
      for (uint32_t i = 0; i < per_producer; i++) {
        pkt_t *p;
        while (!(p = pkt_alloc(pool, 0, 8)))
          sched_yield();
        uint32_t *mark = (uint32_t *)pkt_data(p);
        if (__atomic_exchange_n(mark, used, __ATOMIC_RELAXED) == used)
          errors++;
        mark[1] = i;
        while (!spsc_q_put(&q[t], &p, sizeof(p)))
          sched_yield();
      }
    });
    th.emplace_back([&, t] {
      for (uint32_t i = 0; i < per_producer; i++) {
        pkt_t *p;
        while (!spsc_q_get(&q[t], &p, sizeof(p)))
          sched_yield();
        uint32_t *mark = (uint32_t *)pkt_data(p);
        if (mark[1] != i)
          errors++;
        __atomic_store_n(mark, 0, __ATOMIC_RELAXED);
        pkt_free(p);
      }
    });
  }
  for (auto &x : th)
    x.join();
  EXPECT_EQ(errors, 0);

  pktbuf_stats_t s = stats(pool, 0);
  EXPECT_EQ(s.alloc, 10000000u);
  EXPECT_EQ(s.free, 10000000u);
  /* every packet is free again and can be taken from here */
  std::vector<pkt_t *> all;
  for (pkt_t *p; (p = pkt_alloc(pool, 0, 8));)
    all.push_back(p);
  EXPECT_EQ(all.size(), 1024u);
  for (auto p : all)
    pkt_free(p);
  for (auto &x : q)
    spsc_q_free(&x);
  pktbuf_pool_destroy(pool);
}

TEST(pktbuf, borrow)
{
  pktbuf_pool_t *pool = pktbuf_pool_create("test", small_mtu, 3);
  uint8_t bytes[100];
  memset(bytes, 0x5a, sizeof(bytes));
  pkt_t b = pkt_borrow(bytes, sizeof(bytes));
  EXPECT_TRUE(pkt_is_borrowed(&b));
  pkt_pull_head(&b, 10);
  EXPECT_EQ(pkt_data(&b), bytes + 10);
  pkt_free(&b); /* nothing to free */

  pktbuf_copies_t before = pktbuf_copies();
  pkt_t *kept = pkt_keep(pool, &b);
  ASSERT_NE(kept, nullptr);
  EXPECT_NE(kept, &b);
  EXPECT_FALSE(pkt_is_borrowed(kept));
  EXPECT_EQ(pkt_len(kept), 90u);
  EXPECT_EQ(pkt_data(kept)[0], 0x5a);
  EXPECT_EQ(pktbuf_copies().calls - before.calls, 1u);
  /* an owned packet is kept as it is */
  EXPECT_EQ(pkt_keep(pool, kept), kept);
  EXPECT_EQ(pktbuf_copies().calls - before.calls, 1u);
  pkt_free(kept);
  pktbuf_pool_destroy(pool);
}

static const pktbuf_class_cfg_t pieces_tb[] = {{0, 8}, {256, 2}, {16384, 2}};

TEST(pktbuf, cut)
{
  pktbuf_pool_t *pool = pktbuf_pool_create("test", pieces_tb, 3);
  pkt_t *tb = pkt_alloc(pool, 0, 3000);
  ASSERT_NE(tb, nullptr);
  for (uint32_t i = 0; i < pkt_len(tb); i++)
    pkt_data(tb)[i] = i;

  pkt_t *a = pkt_cut(tb, 10, 1000);
  pkt_t *b = pkt_cut(tb, 1010, 1990);
  ASSERT_NE(a, nullptr);
  ASSERT_NE(b, nullptr);
  EXPECT_EQ(pkt_data(a), pkt_data(tb) + 10);
  EXPECT_EQ(pkt_len(a), 1000u);
  EXPECT_EQ(pkt_headroom(a), 0u);
  EXPECT_EQ(pkt_tailroom(a), 0u);
  EXPECT_EQ(pkt_data(b)[0], 1010 & 0xff);
  /* out of the window */
  EXPECT_EQ(pkt_cut(tb, 2999, 2), nullptr);
  EXPECT_EQ(pkt_cut(tb, UINT32_MAX, 2), nullptr);

  /* a piece of a piece holds the storage too */
  pkt_t *c = pkt_cut(a, 100, 50);
  ASSERT_NE(c, nullptr);
  EXPECT_EQ(pkt_data(c), pkt_data(tb) + 110);

  /* the window of a piece moves like any window */
  pkt_pull_head(a, 2);
  pkt_trim_tail(a, 4);
  EXPECT_EQ(pkt_len(a), 994u);

  /* the storage stays out until the last holder lets go, in any order */
  pkt_free(tb);
  EXPECT_EQ(stats(pool, 2).in_use, 1u);
  pkt_free(a);
  pkt_free(c);
  EXPECT_EQ(stats(pool, 2).in_use, 1u);
  EXPECT_EQ(pkt_data(b)[1], 1011 & 0xff);
  pkt_free(b);
  EXPECT_EQ(stats(pool, 2).in_use, 0u);
  EXPECT_EQ(stats(pool, 0).in_use, 0u);

  /* the storage is reusable as a whole packet */
  tb = pkt_alloc(pool, 0, 3000);
  ASSERT_NE(tb, nullptr);
  pkt_free(tb);
  pktbuf_pool_destroy(pool);
}

TEST(pktbuf, cut_exhausted)
{
  pktbuf_pool_t *pool = pktbuf_pool_create("test", pieces_tb, 3);
  pkt_t *tb = pkt_alloc(pool, 0, 100);
  std::vector<pkt_t *> pieces;
  for (pkt_t *p; (p = pkt_cut(tb, pieces.size(), 1));)
    pieces.push_back(p);
  EXPECT_EQ(pieces.size(), 8u);
  EXPECT_EQ(stats(pool, 0).exhausted, 1u);
  for (auto p : pieces)
    pkt_free(p);
  pkt_free(tb);

  /* a pool without piece headers cannot cut */
  pktbuf_pool_t *plain = pktbuf_pool_create("plain", small_mtu, 3);
  pkt_t *p = pkt_alloc(plain, 0, 100);
  EXPECT_EQ(pkt_cut(p, 0, 10), nullptr);
  pkt_free(p);
  pktbuf_pool_destroy(plain);
  pktbuf_pool_destroy(pool);
}

/* a TB is cut on one thread and its pieces freed on others, as MAC hands
 * pieces to RLC and PDCP; the TB must come back exactly once */
TEST(pktbuf, cut_stress)
{
  static const pktbuf_class_cfg_t cfg[] = {{0, 4096}, {16384, 64}};
  pktbuf_pool_t *pool = pktbuf_pool_create("cut", cfg, 2);
  const int consumers = 3;
  const int tbs = 200000;
  std::vector<spsc_q_t> q(consumers);
  for (auto &x : q)
    ASSERT_TRUE(spsc_q_alloc(&x, 1024, sizeof(pkt_t *)));
  std::atomic<int> errors{0};

  std::vector<std::thread> th;
  th.emplace_back([&] {
    for (int i = 0; i < tbs; i++) {
      pkt_t *tb;
      while (!(tb = pkt_alloc(pool, 0, 900)))
        sched_yield();
      memset(pkt_data(tb), i & 0xff, pkt_len(tb));
      for (int k = 0; k < 9; k++) {
        pkt_t *p;
        while (!(p = pkt_cut(tb, k * 100, 100)))
          sched_yield();
        while (!spsc_q_put(&q[k % consumers], &p, sizeof(p)))
          sched_yield();
      }
      pkt_free(tb);
    }
    pkt_t *stop = nullptr;
    for (auto &x : q)
      while (!spsc_q_put(&x, &stop, sizeof(stop)))
        sched_yield();
  });
  for (int t = 0; t < consumers; t++) {
    th.emplace_back([&, t] {
      for (;;) {
        pkt_t *p;
        while (!spsc_q_get(&q[t], &p, sizeof(p)))
          sched_yield();
        if (!p)
          break;
        uint8_t v = pkt_data(p)[0];
        for (uint32_t i = 0; i < pkt_len(p); i++)
          if (pkt_data(p)[i] != v)
            errors++;
        pkt_free(p);
      }
    });
  }
  for (auto &x : th)
    x.join();
  EXPECT_EQ(errors, 0);
  EXPECT_EQ(stats(pool, 1).alloc, (uint64_t)tbs);
  EXPECT_EQ(stats(pool, 1).in_use, 0u);
  EXPECT_EQ(stats(pool, 0).in_use, 0u);
  for (auto &x : q)
    spsc_q_free(&x);
  pktbuf_pool_destroy(pool);
}

int main(int argc, char **argv)
{
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
