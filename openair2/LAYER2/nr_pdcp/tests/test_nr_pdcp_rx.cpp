/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/* PDCP receive side (TS 38.323 5.2.2): PDUs received out of order, duplicated
 * or lost must be delivered in COUNT order, each at most once. With NEA/NIA,
 * PDUs are made by a transmitting entity; checks content, the MAC-I/COUNT
 * passed up, that in-order SDUs are delivered from the PDU itself, and
 * integrity failures. */

#include "gtest/gtest.h"
extern "C" {
#include "openair2/LAYER2/nr_pdcp/nr_pdcp_entity.h"
#include "openair2/LAYER2/nr_l2_pool/nr_l2_pool.h"
#include "common/utils/LOG/log.h"
}
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <numeric>
#include <random>
#include <set>
#include <vector>

typedef std::vector<uint8_t> bytes_t;

static const int t_reordering = 100;

/* SDU of COUNT c: size and content both depend on c */
static bytes_t sdu_of(int c)
{
  bytes_t sdu(1 + (c * 37) % 1400);
  for (size_t i = 0; i < sdu.size(); i++)
    sdu[i] = c * 7 + i;
  return sdu;
}

static std::vector<bytes_t> sdus_of(const std::vector<int> &counts)
{
  std::vector<bytes_t> sdus;
  for (int c : counts)
    sdus.push_back(sdu_of(c));
  return sdus;
}

/* a transmitting entity, a receiving entity and what the receiving one delivered */
class pdcp_link {
 public:
  nr_pdcp_entity_t *tx;
  nr_pdcp_entity_t *rx;
  std::vector<bytes_t> sdus;
  std::vector<nr_pdcp_integrity_data_t> integrity;
  /* SDU delivered in the packet given to recv_pdu, not in a copy */
  std::vector<bool> from_pdu;
  /* send() passes borrowed packets, as F1-U on the CU does */
  bool borrowed = false;

  pdcp_link(nr_pdcp_entity_type_t type, int nea, int nia, int sn_size = 12)
  {
    nr_pdcp_entity_security_keys_and_algos_t sec = {};
    sec.ciphering_algorithm = nea;
    sec.integrity_algorithm = nia;
    for (int i = 0; i < NR_K_KEY_SIZE; i++) {
      sec.ciphering_key[i] = 0x10 + i;
      sec.integrity_key[i] = 0x80 + i;
    }
    nr_pdpc_max_count_reached_data_t mcr = {};
    tx = new_nr_pdcp_entity(type, 1, 1, 0, false, false, NULL, NULL, NULL, mcr, UINT32_MAX, sn_size, t_reordering, -1, &sec);
    rx = new_nr_pdcp_entity(type, 0, 1, 0, false, false, deliver_sdu, this, NULL, mcr, UINT32_MAX, sn_size, t_reordering, -1, &sec);
    /* t_reordering_start == 0 means "not running", so time must not be 0 */
    advance(1);
  }

  ~pdcp_link()
  {
    tx->delete_entity(tx);
    rx->delete_entity(rx);
  }

  /* next PDU of the transmitting entity, carrying sdu_of(its COUNT) */
  bytes_t make_pdu(int count)
  {
    bytes_t sdu = sdu_of(count);
    pkt_t *p = tx->process_sdu(tx, pkt_copy_in(nr_l2_pool(false), PKTBUF_HEADROOM, sdu.data(), sdu.size()), count);
    EXPECT_NE(p, nullptr);
    if (p == nullptr)
      return {};
    EXPECT_GT(pkt_len(p), sdu.size());
    bytes_t pdu(pkt_data(p), pkt_data(p) + pkt_len(p));
    pkt_free(p);
    return pdu;
  }

  std::vector<bytes_t> make_pdus(int n)
  {
    std::vector<bytes_t> pdus;
    for (int c = 0; c < n; c++)
      pdus.push_back(make_pdu(c));
    return pdus;
  }

  /* recv_pdu works in place: it gets a copy so a PDU can be sent again */
  void send(bytes_t pdu)
  {
    if (borrowed) {
      pkt_t b = pkt_borrow(pdu.data(), pdu.size());
      sent.insert(&b);
      rx->recv_pdu(rx, &b);
      sent.erase(&b);
      return;
    }
    pkt_t *p = pkt_copy_in(nr_l2_pool(false), 0, pdu.data(), pdu.size());
    ASSERT_NE(p, nullptr);
    sent.insert(p);
    rx->recv_pdu(rx, p);
  }

  void advance(int ms)
  {
    now += ms;
    rx->set_time(rx, now);
  }

  nr_pdcp_statistics_t stats()
  {
    nr_pdcp_statistics_t st;
    rx->get_stats(rx, &st);
    return st;
  }

  void clear()
  {
    sdus.clear();
    integrity.clear();
    from_pdu.clear();
  }

 private:
  uint64_t now = 0;
  /* packets given to recv_pdu and not delivered yet */
  std::set<const pkt_t *> sent;

  static void deliver_sdu(void *data, nr_pdcp_entity_t *entity, pkt_t *sdu, const nr_pdcp_integrity_data_t *msg_integrity)
  {
    UNUSED(entity);
    pdcp_link *l = (pdcp_link *)data;
    l->sdus.emplace_back(pkt_data(sdu), pkt_data(sdu) + pkt_len(sdu));
    l->integrity.push_back(*msg_integrity);
    l->from_pdu.push_back(l->sent.erase(sdu) == 1);
    pkt_free(sdu);
  }
};

struct security_config {
  nr_pdcp_entity_type_t type;
  int nea;
  int nia;
};

class nr_pdcp_rx_in_order : public testing::TestWithParam<security_config> {};

TEST_P(nr_pdcp_rx_in_order, delivered_at_once)
{
  const security_config cfg = GetParam();
  pdcp_link l(cfg.type, cfg.nea, cfg.nia);
  std::vector<bytes_t> pdus = l.make_pdus(20);
  for (int c = 0; c < 20; c++) {
    l.send(pdus[c]);
    ASSERT_EQ(l.sdus.size(), (size_t)c + 1) << "COUNT " << c << " not delivered at once";
    EXPECT_EQ(l.sdus[c], sdu_of(c));
    EXPECT_TRUE(l.from_pdu[c]) << "COUNT " << c << " delivered from a copy";
    const nr_pdcp_integrity_data_t &mi = l.integrity[c];
    if (cfg.type == NR_PDCP_SRB || cfg.nia != 0) {
      EXPECT_EQ(mi.count, (uint32_t)c);
      EXPECT_EQ(mi.header_size, 2);
      EXPECT_EQ(memcmp(mi.header, pdus[c].data(), 2), 0);
    }
    /* the MAC-I is stored as received (ciphered if ciphering is on): RRC only
     * checks messages received before ciphering is active */
    if (cfg.nia != 0 && cfg.nea == 0) {
      EXPECT_EQ(memcmp(mi.mac, pdus[c].data() + pdus[c].size() - 4, 4), 0);
      EXPECT_TRUE(l.rx->check_integrity(l.rx, l.sdus[c].data(), l.sdus[c].size(), &mi));
    }
  }
  EXPECT_EQ(l.stats().txsdu_pkts, 20u);
  EXPECT_EQ(l.stats().rxpdu_dd_pkts, 0u);
}

INSTANTIATE_TEST_SUITE_P(security,
                         nr_pdcp_rx_in_order,
                         testing::Values(security_config{NR_PDCP_DRB_AM, 0, 0},
                                         security_config{NR_PDCP_DRB_AM, 2, 0},
                                         security_config{NR_PDCP_DRB_AM, 0, 2},
                                         security_config{NR_PDCP_DRB_AM, 2, 2},
                                         security_config{NR_PDCP_DRB_UM, 1, 1},
                                         security_config{NR_PDCP_SRB, 0, 0},
                                         security_config{NR_PDCP_SRB, 0, 2},
                                         security_config{NR_PDCP_SRB, 2, 2}));

TEST(nr_pdcp_rx, integrity_failure)
{
  pdcp_link l(NR_PDCP_SRB, 2, 2);
  std::vector<bytes_t> pdus = l.make_pdus(3);
  l.send(pdus[0]);
  pdus[1][3] ^= 1;
  l.send(pdus[1]);
  EXPECT_EQ(l.sdus, sdus_of({0}));
  EXPECT_EQ(l.stats().rxpdu_dd_pkts, 1u);
  /* COUNT 1 is missing now: COUNT 2 waits for it */
  l.send(pdus[2]);
  EXPECT_EQ(l.sdus, sdus_of({0}));
  l.advance(t_reordering + 1);
  EXPECT_EQ(l.sdus, sdus_of({0, 2}));
}

static uint64_t drb_packets_in_use()
{
  pktbuf_pool_t *pool = nr_l2_pool(false);
  uint64_t n = 0;
  for (int c = 0; c < pktbuf_pool_classes(pool); c++) {
    pktbuf_stats_t st;
    pktbuf_pool_stats(pool, c, &st);
    n += st.in_use;
  }
  return n;
}

/* an SDU held for reordering stays in the packet it arrived in, unless the
 * packet was borrowed */
TEST(nr_pdcp_rx, held_without_copy)
{
  uint64_t in_use = drb_packets_in_use();
  for (bool borrowed : {false, true}) {
    pdcp_link l(NR_PDCP_DRB_AM, 2, 2);
    l.borrowed = borrowed;
    std::vector<bytes_t> pdus = l.make_pdus(4);
    l.send(pdus[1]);
    l.send(pdus[3]);
    l.send(pdus[2]);
    EXPECT_TRUE(l.sdus.empty());
    l.send(pdus[0]);
    EXPECT_EQ(l.sdus, sdus_of({0, 1, 2, 3}));
    EXPECT_EQ(l.from_pdu, std::vector<bool>({true, !borrowed, !borrowed, !borrowed}));
    /* held SDUs are freed with the entity */
    l.send(pdus[3]);
    std::vector<bytes_t> more = l.make_pdus(6);
    l.send(more[5]);
  }
  EXPECT_EQ(drb_packets_in_use(), in_use);
}

/* past the first SN wrap (HFN 0 -> 1), with a gap across it */
class nr_pdcp_rx_count_wrap : public testing::TestWithParam<int> {};

TEST_P(nr_pdcp_rx_count_wrap, gap_across_wrap)
{
  const int sn_size = GetParam();
  const int wrap = 1 << sn_size;
  pdcp_link l(NR_PDCP_DRB_AM, 2, 2, sn_size);
  bytes_t held;
  for (int c = 0; c < wrap + 3; c++) {
    bytes_t pdu = l.make_pdu(c);
    if (c == wrap - 1) {
      held = pdu;
      continue;
    }
    l.clear();
    l.send(pdu);
    if (c == wrap) {
      EXPECT_TRUE(l.sdus.empty()) << "COUNT " << c << " delivered before COUNT " << wrap - 1;
      l.send(held);
      ASSERT_EQ(l.sdus, sdus_of({wrap - 1, wrap}));
      continue;
    }
    ASSERT_EQ(l.sdus.size(), 1u) << "COUNT " << c << " not delivered at once";
    ASSERT_EQ(l.sdus[0], sdu_of(c));
    ASSERT_TRUE(l.from_pdu[0]) << "COUNT " << c << " delivered from a copy";
  }
  EXPECT_EQ(l.stats().txsdu_pkts, (uint32_t)wrap + 3);
  EXPECT_EQ(l.stats().rxpdu_dd_pkts, 0u);
}

INSTANTIATE_TEST_SUITE_P(sn_size, nr_pdcp_rx_count_wrap, testing::Values(12, 18));

/* Reordering without security: each SDU carries its COUNT and PDUs are built
 * by hand, so tens of thousands of them are cheap. */
class reorder_link {
 public:
  nr_pdcp_entity_t *e;
  int sn_size;
  std::vector<uint32_t> out;

  reorder_link(int sn_size) : sn_size(sn_size)
  {
    nr_pdcp_entity_security_keys_and_algos_t sec = {};
    nr_pdpc_max_count_reached_data_t mcr = {};
    e = new_nr_pdcp_entity(NR_PDCP_DRB_AM, 0, 1, 1, false, false, deliver_sdu, this, NULL, mcr, UINT32_MAX, sn_size, t_reordering, -1, &sec);
    e->set_time(e, 1);
  }

  ~reorder_link()
  {
    e->delete_entity(e);
  }

  /* TS 38.323 6.2.2.2 (12-bit SN) and 6.2.2.3 (18-bit SN) data PDU headers */
  void send(uint32_t count)
  {
    unsigned char pdu[3 + 64] = {0};
    uint32_t sn = count & ((1 << sn_size) - 1);
    int hdr;
    if (sn_size == 12) {
      pdu[0] = 0x80 | (sn >> 8);
      pdu[1] = sn & 0xff;
      hdr = 2;
    } else {
      pdu[0] = 0x80 | (sn >> 16);
      pdu[1] = (sn >> 8) & 0xff;
      pdu[2] = sn & 0xff;
      hdr = 3;
    }
    memcpy(pdu + hdr, &count, sizeof(count));
    pkt_t *p = pkt_copy_in(nr_l2_pool(false), 0, pdu, hdr + 64);
    ASSERT_NE(p, nullptr);
    e->recv_pdu(e, p);
  }

 private:
  static void deliver_sdu(void *data, nr_pdcp_entity_t *entity, pkt_t *sdu, const nr_pdcp_integrity_data_t *msg_integrity)
  {
    UNUSED(entity);
    UNUSED(msg_integrity);
    uint32_t count;
    memcpy(&count, pkt_data(sdu), sizeof(count));
    ((reorder_link *)data)->out.push_back(count);
    pkt_free(sdu);
  }
};

/* [0, n) without the counts in skip */
static std::vector<uint32_t> counts_without(int n, const std::vector<uint32_t> &skip)
{
  std::vector<uint32_t> v;
  for (int c = 0; c < n; c++)
    if (std::find(skip.begin(), skip.end(), (uint32_t)c) == skip.end())
      v.push_back(c);
  return v;
}

/* blocks of 16 shuffled, one duplicate per block, one COUNT lost for good */
class nr_pdcp_rx_shuffled : public testing::TestWithParam<int> {};

TEST_P(nr_pdcp_rx_shuffled, delivered_in_order_once)
{
  const int n = 50000;
  const uint32_t lost = 1000;
  reorder_link l(GetParam());
  std::mt19937 rng(1);
  uint64_t t = 1;
  for (int b = 0; b < n; b += 16) {
    std::vector<int> idx(16);
    std::iota(idx.begin(), idx.end(), b);
    std::shuffle(idx.begin(), idx.end(), rng);
    for (int c : idx)
      if (c != (int)lost)
        l.send(c);
    l.send(b + rng() % 16);
    /* 1 ms per block: t-Reordering expires 1600 COUNTs after the loss, inside
     * the 12-bit SN window (2048) */
    l.e->set_time(l.e, ++t);
  }
  /* expire t-Reordering for the lost COUNT */
  l.e->set_time(l.e, t + 2 * t_reordering);
  EXPECT_EQ(l.out, counts_without(n, {lost}));
}

/* 12-bit SN wraps the HFN several times */
INSTANTIATE_TEST_SUITE_P(sn_size, nr_pdcp_rx_shuffled, testing::Values(12, 18));

/* two gaps; the later one is filled first, in reverse, so every filler is
 * inserted in the middle of rx_list */
TEST(nr_pdcp_rx, gap_in_middle)
{
  const int n = 200;
  reorder_link l(18);
  for (int c = 0; c < n; c++)
    if (c != 10 && (c < 100 || c >= 120))
      l.send(c);
  for (int c = 119; c >= 100; c--)
    l.send(c);
  EXPECT_EQ(l.out, counts_without(10, {}));
  l.send(10);
  EXPECT_EQ(l.out, counts_without(n, {}));
}

/* every SDU waits in rx_list until COUNT 0 arrives last */
TEST(nr_pdcp_rx, gap_at_head)
{
  /* held SDUs are bounded by the packet pool, not by the window */
  const int n = 4000;
  reorder_link l(18);
  auto t0 = std::chrono::steady_clock::now();
  for (int c = 1; c < n; c++)
    l.send(c);
  l.send(0);
  double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
  printf("gap at head: %d PDUs, %.3f us/PDU (informational)\n", n, us / n);
  EXPECT_EQ(l.out, counts_without(n, {}));
}

int main(int argc, char **argv)
{
  logInit();
  set_glog(OAILOG_DISABLE);
  testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
