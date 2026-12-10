/* SPDX-License-Identifier: LicenseRef-CSSL-1.0 */

/* Two RLC entities (UE side, gNB side) connected by two impaired l2::Links,
 * the MAC simulated by a grant per direction and per millisecond. These tests
 * characterize the current behaviour of the AM, UM and TM entities. Where it
 * differs from TS 38.322, the test checks today's behaviour and says so in a
 * comment. */

#include <gtest/gtest.h>
#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <vector>
#include "l2_clock.h"
#include "l2_hex.h"
#include "l2_link.h"
#include "l2_rng.h"
extern "C" {
#include "openair2/LAYER2/nr_rlc/nr_rlc_entity.h"
#include "common/utils/LOG/log.h"
#include "common/config/config_load_configmodule.h"
extern configmodule_interface_t *uniqCfg;
}

namespace {

using l2::Bytes;

/* an entity and what it reported through its callbacks */
struct Entity {
  nr_rlc_entity_t *e = nullptr;
  nr_rlc_mode_t mode = NR_RLC_AM;
  std::vector<Bytes> delivered;
  std::vector<int> acked;
  int max_retx_reached = 0;

  Entity() = default;
  Entity(const Entity &) = delete;
  Entity &operator=(const Entity &) = delete;
  ~Entity()
  {
    if (e)
      e->delete_entity(e);
  }
};

/* Adapter: every SDU/PDU exchanged with an entity goes through these few
 * functions, so a change of the entity data API only touches them. */

void deliver_shim(void *data, nr_rlc_entity_t *, pkt_t *sdu)
{
  char *buf = (char *)pkt_data(sdu);
  int size = pkt_len(sdu);
  static_cast<Entity *>(data)->delivered.emplace_back(buf, buf + size);
  pkt_free(sdu);
}

void acked_shim(void *data, nr_rlc_entity_t *, int sdu_id)
{
  static_cast<Entity *>(data)->acked.push_back(sdu_id);
}

void max_retx_shim(void *data, nr_rlc_entity_t *)
{
  static_cast<Entity *>(data)->max_retx_reached++;
}

void tx_sdu(Entity &e, const Bytes &sdu, int id)
{
  Bytes copy = sdu;
  { pkt_t tx_ = pkt_borrow(reinterpret_cast<char *>(copy.data()), copy.size()); e.e->recv_sdu(e.e, &tx_, id); }
}

void rx_pdu(Entity &e, const Bytes &pdu)
{
  Bytes copy = pdu;
  { pkt_t rx_ = pkt_borrow(reinterpret_cast<char *>(copy.data()), copy.size()); e.e->recv_pdu(e.e, &rx_); }
}

Bytes make_pdu(Entity &e, int grant)
{
  Bytes buf(grant);
  int n = e.e->generate_pdu(e.e, reinterpret_cast<char *>(buf.data()), grant);
  buf.resize(n);
  return buf;
}

/* control calls, no data */

void set_time(Entity &e, uint64_t now)
{
  e.e->set_time(e.e, now);
}

nr_rlc_entity_buffer_status_t buffer_status(Entity &e, int maxsize)
{
  return e.e->buffer_status(e.e, maxsize);
}

int available_tx_space(Entity &e)
{
  return e.e->available_tx_space(e.e);
}

nr_rlc_statistics_t stats(Entity &e)
{
  return e.e->stats;
}

void reestablish(Entity &e)
{
  e.e->reestablishment(e.e);
}

l2::Link::Config impaired(double loss, double dup, double reorder, uint64_t reorder_max_ms, uint64_t delay_ms)
{
  l2::Link::Config c;
  c.loss = loss;
  c.dup = dup;
  c.reorder = reorder;
  c.reorder_max_ms = reorder_max_ms;
  c.delay_ms = delay_ms;
  return c;
}

struct AmConfig {
  int t_poll_retransmit = 45;
  int t_reassembly = 35;
  int t_status_prohibit = 0;
  int poll_pdu = -1;
  int poll_byte = -1;
  int max_retx = 8;
  int sn_bits = 12;
  int maxsize = 1000000;
};

std::unique_ptr<Entity> new_am(const AmConfig &c)
{
  auto e = std::make_unique<Entity>();
  e->mode = NR_RLC_AM;
  e->e = new_nr_rlc_entity_am(c.maxsize,
                              c.maxsize,
                              deliver_shim,
                              e.get(),
                              acked_shim,
                              e.get(),
                              max_retx_shim,
                              e.get(),
                              c.t_poll_retransmit,
                              c.t_reassembly,
                              c.t_status_prohibit,
                              c.poll_pdu,
                              c.poll_byte,
                              c.max_retx,
                              c.sn_bits);
  return e;
}

std::unique_ptr<Entity> new_um(int sn_bits, int t_reassembly, int maxsize = 10000000)
{
  auto e = std::make_unique<Entity>();
  e->mode = NR_RLC_UM;
  e->e = new_nr_rlc_entity_um(maxsize, maxsize, deliver_shim, e.get(), t_reassembly, sn_bits);
  return e;
}

std::unique_ptr<Entity> new_tm(int maxsize = 1000000)
{
  auto e = std::make_unique<Entity>();
  e->mode = NR_RLC_TM;
  e->e = new_nr_rlc_entity_tm(maxsize, deliver_shim, e.get());
  return e;
}

/* AMD PDU header fields (TS 38.322 6.2.2.4) */
bool am_is_control(const Bytes &pdu)
{
  return !(pdu[0] & 0x80);
}
bool am_poll(const Bytes &pdu)
{
  return pdu[0] & 0x40;
}
int am_si(const Bytes &pdu)
{
  return (pdu[0] >> 4) & 3;
}
int am_sn(const Bytes &pdu, int sn_bits)
{
  if (sn_bits == 12)
    return (pdu[0] & 0x0f) << 8 | pdu[1];
  return (pdu[0] & 0x03) << 16 | pdu[1] << 8 | pdu[2];
}

/* random SDU of the given size; from 4 bytes on, the first 4 carry the id so
 * that SDUs differ (shorter SDUs may be equal, so SDUs are compared as
 * multisets) */
Bytes make_sdu(l2::Rng &rng, int id, int size)
{
  Bytes sdu(size);
  for (auto &b : sdu)
    b = rng.next();
  for (int i = 0; i < 4 && size >= 4; i++)
    sdu[i] = id >> (8 * (3 - i));
  return sdu;
}

/* sizes 1..9000: half of them small, so that both short and long SDUs are frequent */
int sdu_size(l2::Rng &rng, int max = 9000)
{
  return rng.chance(0.5) ? 1 + rng.below(max) : 1 + rng.below(200);
}

/* SDUs waiting to be given to an entity, as PDCP would when there is room */
struct Source {
  std::vector<Bytes> sdus;
  int first_id = 0;
  size_t next = 0;

  void feed(Entity &e)
  {
    while (next < sdus.size() && available_tx_space(e) >= (int)sdus[next].size()) {
      tx_sdu(e, sdus[next], first_id + next);
      next++;
    }
  }
  bool all_given() const
  {
    return next == sdus.size();
  }
};

using Counts = std::map<Bytes, int>;
Counts count(const std::vector<Bytes> &v)
{
  Counts c;
  for (auto &b : v)
    c[b]++;
  return c;
}

/* A UE entity and a gNB entity; ul carries UE -> gNB transport blocks, dl the
 * other way. Each millisecond: set_time, deliver due TBs, then the MAC fills a
 * TB of the drawn grant size per direction with as many PDUs as fit. A TB is
 * lost, duplicated or delayed as a whole by the Link. */
struct Pair {
  l2::Clock clock{1000};
  l2::Rng rng;
  std::unique_ptr<Entity> ue;
  std::unique_ptr<Entity> gnb;
  l2::Link::Config ul_cfg;
  l2::Link::Config dl_cfg;
  std::unique_ptr<l2::Link> ul;
  std::unique_ptr<l2::Link> dl;
  std::function<int()> ul_grant = [] { return 0; };
  std::function<int()> dl_grant = [] { return 0; };
  /* called on every PDU made, before it is sent; uplink is true for UE -> gNB */
  std::function<void(const Bytes &, bool uplink)> tap;
  bool ul_enabled = true;
  bool dl_enabled = true;
  int status_size_mismatches = 0;

  Pair(std::unique_ptr<Entity> u, std::unique_ptr<Entity> g, l2::Link::Config ulc, l2::Link::Config dlc)
      : ue(std::move(u)), gnb(std::move(g)), ul_cfg(ulc), dl_cfg(dlc)
  {
    new_links();
    clock.on_tick([this](uint64_t now) {
      set_time(*ue, now);
      set_time(*gnb, now);
    });
    set_time(*ue, clock.now());
    set_time(*gnb, clock.now());
  }

  /* a fresh pair of links: what was in flight is dropped */
  void new_links()
  {
    ul = std::make_unique<l2::Link>(rng, clock, ul_cfg);
    dl = std::make_unique<l2::Link>(rng, clock, dl_cfg);
  }

  static std::vector<Bytes> split(const Bytes &tb)
  {
    std::vector<Bytes> pdus;
    for (size_t i = 0; i + 2 <= tb.size();) {
      size_t len = tb[i] << 8 | tb[i + 1];
      pdus.emplace_back(tb.begin() + i + 2, tb.begin() + i + 2 + len);
      i += 2 + len;
    }
    return pdus;
  }

  void mac(Entity &e, int grant, l2::Link &link, bool uplink)
  {
    Bytes tb;
    int left = grant;
    while (left > 0) {
      nr_rlc_entity_buffer_status_t bs = buffer_status(e, left);
      Bytes pdu = make_pdu(e, left);
      if (pdu.empty())
        break;
      if (e.mode == NR_RLC_AM && am_is_control(pdu) && (int)pdu.size() != bs.status_size)
        status_size_mismatches++;
      if (tap)
        tap(pdu, uplink);
      tb.push_back(pdu.size() >> 8);
      tb.push_back(pdu.size() & 0xff);
      tb.insert(tb.end(), pdu.begin(), pdu.end());
      left -= pdu.size();
    }
    if (!tb.empty())
      link.send(std::move(tb));
  }

  void tick()
  {
    clock.advance(1);
    ul->deliver_due([this](const Bytes &tb) {
      for (auto &pdu : split(tb))
        rx_pdu(*gnb, pdu);
    });
    dl->deliver_due([this](const Bytes &tb) {
      for (auto &pdu : split(tb))
        rx_pdu(*ue, pdu);
    });
    if (ul_enabled)
      mac(*ue, ul_grant(), *ul, true);
    if (dl_enabled)
      mac(*gnb, dl_grant(), *dl, false);
  }
};

/*************************************************************************/
/* AM over a lossy link                                                  */
/*************************************************************************/

struct LossyCase {
  const char *name;
  int sn_bits;
  int grant_min;
  int grant_max;
  double loss;
  double dup;
  double reorder;
  int sdus;
  int max_sdu;
};

std::ostream &operator<<(std::ostream &os, const LossyCase &c)
{
  return os << c.name;
}

class AmLossy : public testing::TestWithParam<LossyCase> {};

/* both directions carry data and STATUS PDUs over impaired links: every SDU
 * is delivered exactly once, byte-identical, and acknowledged exactly once */
TEST_P(AmLossy, every_sdu_delivered_once_and_acked)
{
  const LossyCase &c = GetParam();
  AmConfig cfg;
  cfg.sn_bits = c.sn_bits;
  cfg.t_poll_retransmit = 45;
  /* longer than sending a 9000-byte SDU with the smallest grants: when it
   * expires during the first transmission of an SDU, the TX_Next_Ack bug of
   * am_nack_of_unsent_tail_moves_tx_next_ack stalls the transfer */
  cfg.t_reassembly = 100;
  cfg.t_status_prohibit = 10;
  cfg.poll_pdu = 16;
  cfg.poll_byte = 4000;
  cfg.max_retx = 32;
  cfg.maxsize = 200000;
  l2::Link::Config link = impaired(c.loss, c.dup, c.reorder, 8, 2);
  Pair p(new_am(cfg), new_am(cfg), link, link);
  l2::Rng traffic(p.rng.seed() ^ 0x5a5a5a5a);
  p.ul_grant = [&] { return c.grant_min + (int)traffic.below(c.grant_max - c.grant_min + 1); };
  p.dl_grant = [&] { return c.grant_min + (int)traffic.below(c.grant_max - c.grant_min + 1); };

  Source ul_src, dl_src;
  for (int i = 0; i < c.sdus; i++) {
    ul_src.sdus.push_back(make_sdu(traffic, i, sdu_size(traffic, c.max_sdu)));
    dl_src.sdus.push_back(make_sdu(traffic, i, sdu_size(traffic, c.max_sdu)));
  }

  auto done = [&] {
    return p.gnb->delivered.size() >= ul_src.sdus.size() && p.ue->delivered.size() >= dl_src.sdus.size()
           && p.ue->acked.size() >= ul_src.sdus.size() && p.gnb->acked.size() >= dl_src.sdus.size();
  };
  const int bound = 30000;
  int ticks = 0;
  for (; ticks < bound && !done(); ticks++) {
    ul_src.feed(*p.ue);
    dl_src.feed(*p.gnb);
    p.tick();
  }
  /* let late duplicates and STATUS PDUs arrive */
  for (int i = 0; i < 200; i++)
    p.tick();

  ASSERT_LT(ticks, bound) << "stalled: ul delivered " << p.gnb->delivered.size() << " acked " << p.ue->acked.size()
                          << ", dl delivered " << p.ue->delivered.size() << " acked " << p.gnb->acked.size();
  EXPECT_EQ(count(p.gnb->delivered), count(ul_src.sdus));
  EXPECT_EQ(count(p.ue->delivered), count(dl_src.sdus));

  std::vector<int> ids(c.sdus);
  for (int i = 0; i < c.sdus; i++)
    ids[i] = i;
  for (Entity *e : {p.ue.get(), p.gnb.get()}) {
    std::vector<int> acked = e->acked;
    std::sort(acked.begin(), acked.end());
    EXPECT_EQ(acked, ids);
    EXPECT_EQ(e->max_retx_reached, 0);
    nr_rlc_entity_buffer_status_t bs = buffer_status(*e, 100000);
    EXPECT_EQ(bs.tx_size, 0);
    EXPECT_EQ(bs.retx_size, 0);
    EXPECT_EQ(available_tx_space(*e), cfg.maxsize * 5) << "tx_maxsize is 5 times the configured size";
  }
  EXPECT_EQ(p.status_size_mismatches, 0) << "buffer_status().status_size differs from the STATUS PDU made";
  if (c.loss > 0) {
    EXPECT_GT(p.ul->counters().lost + p.dl->counters().lost, 0u);
    EXPECT_GT(p.ul->counters().duplicated + p.dl->counters().duplicated, 0u);
    EXPECT_GT(stats(*p.ue).txpdu_retx_pkts + stats(*p.gnb).txpdu_retx_pkts, 0u);
    EXPECT_GT(stats(*p.ue).rxpdu_dup_pkts + stats(*p.gnb).rxpdu_dup_pkts, 0u);
  }
  if (c.loss == 0 && c.reorder == 0 && c.dup == 0) {
    EXPECT_EQ(p.gnb->delivered, ul_src.sdus);
    EXPECT_EQ(p.ue->delivered, dl_src.sdus);
  }
  /* NR RLC AM delivers an SDU as soon as it is complete, in any order: in-order
   * delivery is done by PDCP (TS 38.322 5.2.3.2.3), so only the set is checked */
  RecordProperty("ticks", ticks);
}

INSTANTIATE_TEST_SUITE_P(nr_rlc_peer,
                         AmLossy,
                         testing::Values(
                             /* clean link: delivered in order */
                             LossyCase{"sn12_clean", 12, 20, 2000, 0, 0, 0, 150, 9000},
                             /* small grants: most SDUs segmented */
                             LossyCase{"sn12_small_grants", 12, 20, 400, 0.1, 0.05, 0.2, 150, 9000},
                             /* grants larger than any SDU: one PDU per SDU, several per TB */
                             LossyCase{"sn12_large_grants", 12, 9100, 20000, 0.1, 0.05, 0.2, 600, 9000},
                             LossyCase{"sn12_mixed_grants", 12, 20, 12000, 0.15, 0.1, 0.3, 150, 9000},
                             LossyCase{"sn18_small_grants", 18, 20, 400, 0.1, 0.05, 0.2, 150, 9000},
                             LossyCase{"sn18_large_grants", 18, 9100, 20000, 0.1, 0.05, 0.2, 600, 9000},
                             /* 6000 SNs: the 12-bit SN wraps around */
                             LossyCase{"sn12_wrap", 12, 100, 1500, 0.05, 0.05, 0.2, 6000, 60}),
                         [](const testing::TestParamInfo<LossyCase> &info) { return std::string(info.param.name); });

/* the 18-bit SN wraps around (2^18 SDUs per direction would be too slow, so
 * one direction only, with tiny SDUs and big grants). No loss: a lost TB
 * carries 1300 SDUs, recovered one per t-PollRetransmit if it is the last one
 * (see am_t_poll_retransmit_lost_tail) */
TEST(nr_rlc_peer, am_sn18_wrap_around)
{
  AmConfig cfg;
  cfg.sn_bits = 18;
  cfg.t_reassembly = 20;
  cfg.t_status_prohibit = 5;
  cfg.poll_pdu = 256;
  cfg.maxsize = 1000000;
  l2::Link::Config link = impaired(0, 0.01, 0.05, 4, 1);
  Pair p(new_am(cfg), new_am(cfg), link, link);
  p.ul_grant = [] { return 8000; };
  p.dl_grant = [] { return 500; };
  const int n = (1 << 18) + 5000;
  Source src;
  for (int i = 0; i < n; i++)
    src.sdus.push_back(Bytes{(uint8_t)(i >> 16), (uint8_t)(i >> 8), (uint8_t)i});
  int ticks = 0;
  int sn_max_seen = 0;
  bool wrapped = false;
  p.tap = [&](const Bytes &pdu, bool uplink) {
    if (!uplink || am_is_control(pdu))
      return;
    int sn = am_sn(pdu, 18);
    if (sn < 1000 && sn_max_seen > (1 << 18) - 1000)
      wrapped = true;
    sn_max_seen = std::max(sn_max_seen, sn);
  };
  for (; ticks < 5000 && (p.gnb->delivered.size() < (size_t)n || p.ue->acked.size() < (size_t)n); ticks++) {
    src.feed(*p.ue);
    p.tick();
  }
  ASSERT_LT(ticks, 5000) << "delivered " << p.gnb->delivered.size() << " acked " << p.ue->acked.size();
  EXPECT_TRUE(wrapped);
  EXPECT_EQ(count(p.gnb->delivered), count(src.sdus));
  EXPECT_EQ(p.ue->acked.size(), (size_t)n);
}

/*************************************************************************/
/* AM, deterministic scenarios                                           */
/*************************************************************************/

/* data PDUs from tx are given to rx by hand */
struct Manual {
  std::unique_ptr<Entity> tx;
  std::unique_ptr<Entity> rx;
  uint64_t now = 1;
  explicit Manual(const AmConfig &c) : tx(new_am(c)), rx(new_am(c))
  {
    time(1);
  }
  void time(uint64_t t)
  {
    now = t;
    set_time(*tx, t);
    set_time(*rx, t);
  }
};

/* STATUS PDU with NACK_SN, SO ranges, then retransmissions (12-bit SN) */
TEST(nr_rlc_peer, am_status_nack_and_so_ranges)
{
  AmConfig cfg;
  cfg.t_reassembly = 35;
  cfg.t_poll_retransmit = 1000;
  Manual m(cfg);
  l2::Rng rng(1);
  std::vector<Bytes> sdus;
  for (int i = 0; i < 6; i++) {
    sdus.push_back(make_sdu(rng, i, i == 2 ? 300 : 100));
    tx_sdu(*m.tx, sdus[i], i);
  }
  EXPECT_EQ(buffer_status(*m.tx, 1000).tx_size, 5 * 102 + 302);

  /* SN 0 whole, SN 1 lost, SN 2 in three segments with the middle one lost,
   * SN 3 whole, SN 4 lost, SN 5 whole with poll (buffers empty) */
  struct {
    int grant;
    bool lost;
    const char *header;
  } plan[] = {{200, false, "80 00"},
              {200, true, "80 01"},
              {102, false, "90 02"},
              {104, true, "b0 02 00 64"},
              {200, false, "a0 02 00 c8"},
              {200, false, "80 03"},
              {200, true, "80 04"},
              {200, false, "c0 05"}};
  for (auto &s : plan) {
    Bytes pdu = make_pdu(*m.tx, s.grant);
    Bytes header = l2::from_hex(s.header);
    ASSERT_GE(pdu.size(), header.size());
    EXPECT_EQ(l2::to_hex(Bytes(pdu.begin(), pdu.begin() + header.size())), l2::to_hex(header));
    if (!s.lost)
      rx_pdu(*m.rx, pdu);
  }
  EXPECT_EQ(m.rx->delivered, (std::vector<Bytes>{sdus[0], sdus[3], sdus[5]}));

  /* the poll triggers a STATUS right away; RX_Highest_Status is still 1 */
  EXPECT_EQ(buffer_status(*m.rx, 1000).status_size, 3);
  EXPECT_EQ(l2::to_hex(make_pdu(*m.rx, 1000)), l2::to_hex(l2::from_hex("00 01 00")));
  EXPECT_TRUE(make_pdu(*m.rx, 1000).empty());

  /* t-Reassembly started at 1 by the SN 2 segment: expires at 1 + 35 */
  m.time(35);
  EXPECT_TRUE(make_pdu(*m.rx, 1000).empty());
  m.time(36);
  /* ACK_SN is the SN of the next not received SDU not indicated as missing,
   * that is 4 (SN 3 was received) */
  Bytes status = make_pdu(*m.rx, 1000);
  EXPECT_EQ(l2::to_hex(status), l2::to_hex(l2::from_hex("00 04 80  00 18  00 24 0064 00c7")));
  rx_pdu(*m.tx, status);
  EXPECT_EQ(m.tx->acked, (std::vector<int>{0, 3}));
  nr_rlc_entity_buffer_status_t bs = buffer_status(*m.tx, 1000);
  EXPECT_EQ(bs.tx_size, 0);
  EXPECT_EQ(bs.retx_size, 102 + 104);

  /* t-Reassembly restarted at 36 (SN 5 received): expires at 71 */
  m.time(70);
  EXPECT_TRUE(make_pdu(*m.rx, 1000).empty());
  m.time(71);
  /* ACK_SN 6 */
  status = make_pdu(*m.rx, 1000);
  EXPECT_EQ(l2::to_hex(status), l2::to_hex(l2::from_hex("00 06 80  00 18  00 2c 0064 00c7  00 40")));
  rx_pdu(*m.tx, status);
  EXPECT_EQ(m.tx->acked, (std::vector<int>{0, 3, 5}));
  bs = buffer_status(*m.tx, 1000);
  EXPECT_EQ(bs.retx_size, 102 + 104 + 102);

  /* retransmissions, the last one polls */
  std::vector<std::string> headers;
  for (Bytes pdu; !(pdu = make_pdu(*m.tx, 1000)).empty();) {
    headers.push_back(l2::to_hex(Bytes(pdu.begin(), pdu.begin() + (am_si(pdu) >= 2 ? 4 : 2))));
    rx_pdu(*m.rx, pdu);
  }
  EXPECT_EQ(headers, (std::vector<std::string>{"8001", "b0020064", "c004"}));
  EXPECT_EQ(m.rx->delivered, (std::vector<Bytes>{sdus[0], sdus[3], sdus[5], sdus[1], sdus[2], sdus[4]}));
  EXPECT_EQ(stats(*m.tx).txpdu_retx_pkts, 3u);

  /* with t-StatusProhibit 0, the STATUS answering the poll goes out in the
   * ms of the previous one */
  status = make_pdu(*m.rx, 1000);
  EXPECT_EQ(l2::to_hex(status), "000600");
  rx_pdu(*m.tx, status);
  std::vector<int> acked = m.tx->acked;
  std::sort(acked.begin(), acked.end());
  EXPECT_EQ(acked, (std::vector<int>{0, 1, 2, 3, 4, 5}));
  bs = buffer_status(*m.tx, 1000);
  EXPECT_EQ(bs.tx_size + bs.retx_size + bs.status_size, 0);
}

/* NACK range (E3) for consecutive missing SNs, 18-bit SN */
TEST(nr_rlc_peer, am_status_nack_range_sn18)
{
  AmConfig cfg;
  cfg.sn_bits = 18;
  cfg.t_reassembly = 10;
  cfg.t_poll_retransmit = 1000;
  Manual m(cfg);
  l2::Rng rng(2);
  for (int i = 0; i < 6; i++)
    tx_sdu(*m.tx, make_sdu(rng, i, 50), i);
  /* SNs 1, 2, 3 lost */
  for (int i = 0; i < 6; i++) {
    Bytes pdu = make_pdu(*m.tx, 1000);
    EXPECT_EQ(am_sn(pdu, 18), i);
    EXPECT_EQ(pdu.size(), 53u);
    if (i == 0 || i >= 4)
      rx_pdu(*m.rx, pdu);
  }
  EXPECT_EQ(l2::to_hex(make_pdu(*m.rx, 1000)), "000004") << "ACK_SN 1 in an 18-bit STATUS PDU";
  m.time(12);
  /* ACK_SN 6, E1; NACK_SN 1, E3, NACK range 3 */
  EXPECT_EQ(l2::to_hex(make_pdu(*m.rx, 1000)), l2::to_hex(l2::from_hex("00 00 1a  00 00 48 03")));
}

/* A STATUS PDU NACKs the part of an SDU not sent yet (its first transmission
 * is still going on) and acks all its sent segments: TX_Next_Ack stays at the
 * SN of the SDU (38.322 5.2.3.1.1), whose remaining segments are then acked
 * and the SDU reported delivered. */
TEST(nr_rlc_peer, am_nack_of_unsent_tail_keeps_tx_next_ack)
{
  AmConfig cfg;
  cfg.t_reassembly = 5;
  cfg.poll_pdu = 1;
  cfg.t_poll_retransmit = 1000;
  Manual m(cfg);
  l2::Rng rng(14);
  Bytes sdu = make_sdu(rng, 0, 1000);
  tx_sdu(*m.tx, sdu, 0);
  auto status_to_tx = [&] {
    Bytes s = make_pdu(*m.rx, 1000);
    if (!s.empty())
      rx_pdu(*m.tx, s);
    return l2::to_hex(s);
  };
  /* segments of 100 then 98 data bytes, every one polls */
  rx_pdu(*m.rx, make_pdu(*m.tx, 102));
  EXPECT_EQ(status_to_tx(), "000000");
  m.time(2);
  make_pdu(*m.tx, 102); /* so 100..197 lost */
  m.time(3);
  rx_pdu(*m.rx, make_pdu(*m.tx, 102)); /* so 198..295: t-Reassembly starts */
  EXPECT_EQ(status_to_tx(), "000000");
  m.time(9);
  EXPECT_EQ(status_to_tx(), l2::to_hex(l2::from_hex("00 01 80  00 0c 0064 00c5  00 04 0128 ffff")));
  EXPECT_EQ(buffer_status(*m.tx, 1000).retx_size, 4 + 98);
  m.time(10);
  Bytes retx = make_pdu(*m.tx, 102);
  EXPECT_EQ(l2::to_hex(Bytes(retx.begin(), retx.begin() + 4)), "b0000064");
  rx_pdu(*m.rx, retx);
  EXPECT_EQ(status_to_tx(), "");
  m.time(11);
  rx_pdu(*m.rx, make_pdu(*m.tx, 102)); /* so 296..393 */
  /* NACK so 394..end: nothing of SN 0 is left in the wait or retransmit list */
  EXPECT_EQ(status_to_tx(), l2::to_hex(l2::from_hex("00 01 80  00 04 018a ffff")));
  m.time(12);
  rx_pdu(*m.rx, make_pdu(*m.tx, 1000)); /* so 394..999 */
  EXPECT_EQ(m.rx->delivered, std::vector<Bytes>{sdu});
  m.time(13);
  EXPECT_EQ(status_to_tx(), "000100");
  EXPECT_EQ(m.tx->acked, std::vector<int>{0});
  nr_rlc_entity_buffer_status_t bs = buffer_status(*m.tx, 1000);
  EXPECT_EQ(bs.tx_size + bs.retx_size, 0);
  EXPECT_EQ(available_tx_space(*m.tx), cfg.maxsize * 5);
}

/* a segment of an SDU already delivered, reaching past its end (a faulty
 * peer), is discarded as a duplicate: the SN stays delivered and RX_Next moves
 * past it once the SDUs before it are delivered */
TEST(nr_rlc_peer, am_segment_of_delivered_sdu_discarded)
{
  AmConfig cfg;
  auto rx = new_am(cfg);
  set_time(*rx, 1);
  Bytes data(80, 0x5a);
  /* SN 1 whole: delivered at once, SN 0 still missing */
  Bytes sn1 = l2::from_hex("80 01");
  sn1.insert(sn1.end(), data.begin(), data.begin() + 50);
  rx_pdu(*rx, sn1);
  EXPECT_EQ(rx->delivered.size(), 1u);
  /* first segment of SN 1 carrying 80 bytes */
  Bytes late = l2::from_hex("90 01");
  late.insert(late.end(), data.begin(), data.end());
  rx_pdu(*rx, late);
  EXPECT_EQ(stats(*rx).rxpdu_dup_pkts, 1u);
  EXPECT_EQ(rx->delivered.size(), 1u);
  /* SN 0 whole, polled: everything up to SN 1 is received */
  Bytes sn0 = l2::from_hex("c0 00");
  sn0.insert(sn0.end(), data.begin(), data.begin() + 10);
  rx_pdu(*rx, sn0);
  EXPECT_EQ(rx->delivered.size(), 2u);
  EXPECT_EQ(l2::to_hex(make_pdu(*rx, 100)), "000200");
}

/* pollPDU and pollByte (38.322 5.3.3.2) */
TEST(nr_rlc_peer, am_poll_pdu_and_poll_byte)
{
  struct {
    int poll_pdu;
    int poll_byte;
    std::vector<int> polled;
  } cases[] = {
      /* every 4th PDU, and the last one since the buffers are then empty */
      {4, -1, {3, 7, 9}},
      /* once 120 data bytes are sent without poll: every 3rd PDU of 50 bytes */
      {-1, 120, {2, 5, 8, 9}},
      {4, 120, {2, 5, 8, 9}},
      {-1, -1, {9}},
  };
  for (auto &c : cases) {
    AmConfig cfg;
    cfg.poll_pdu = c.poll_pdu;
    cfg.poll_byte = c.poll_byte;
    auto tx = new_am(cfg);
    set_time(*tx, 1);
    l2::Rng rng(3);
    for (int i = 0; i < 10; i++)
      tx_sdu(*tx, make_sdu(rng, i, 50), i);
    std::vector<int> polled;
    for (int i = 0; i < 10; i++)
      if (am_poll(make_pdu(*tx, 1000)))
        polled.push_back(i);
    EXPECT_EQ(polled, c.polled) << "poll_pdu " << c.poll_pdu << " poll_byte " << c.poll_byte;
  }
}

/* t-PollRetransmit (38.322 5.3.3.4): the unacknowledged SDU is sent again with
 * a poll when the timer expires */
TEST(nr_rlc_peer, am_t_poll_retransmit)
{
  AmConfig cfg;
  cfg.t_poll_retransmit = 45;
  Manual m(cfg);
  l2::Rng rng(4);
  Bytes sdu = make_sdu(rng, 7, 100);
  tx_sdu(*m.tx, sdu, 7);
  Bytes first = make_pdu(*m.tx, 1000);
  EXPECT_TRUE(am_poll(first));
  std::vector<uint64_t> sent_at;
  for (uint64_t t = 2; t <= 200; t++) {
    m.time(t);
    Bytes pdu = make_pdu(*m.tx, 1000);
    if (pdu.empty())
      continue;
    EXPECT_EQ(pdu, first) << "same PDU, poll included";
    sent_at.push_back(t);
  }
  /* the timer started at 1 expires at 1 + 45, then every 45 ms */
  EXPECT_EQ(sent_at, (std::vector<uint64_t>{46, 91, 136, 181}));
  EXPECT_EQ(stats(*m.tx).txpdu_retx_pkts, 4u);

  /* the STATUS answering the poll stops the timer */
  rx_pdu(*m.rx, first);
  rx_pdu(*m.tx, make_pdu(*m.rx, 1000));
  EXPECT_EQ(m.tx->acked, std::vector<int>{7});
  for (uint64_t t = 201; t <= 400; t++) {
    m.time(t);
    EXPECT_TRUE(make_pdu(*m.tx, 1000).empty());
  }
}

/* all PDUs lost, the last one carrying the poll: today t-PollRetransmit
 * retransmits the lowest SN not acked, the receiver cannot know about the
 * following ones, so one SDU is recovered per t-PollRetransmit.
 * 38.322 5.3.3.4 allows it, its first choice is the SDU with the highest SN
 * submitted to lower layer, which would let the receiver NACK all the others. */
TEST(nr_rlc_peer, am_t_poll_retransmit_lost_tail)
{
  AmConfig cfg;
  cfg.t_poll_retransmit = 45;
  Manual m(cfg);
  l2::Rng rng(15);
  for (int i = 0; i < 4; i++)
    tx_sdu(*m.tx, make_sdu(rng, i, 100), i);
  for (int i = 0; i < 4; i++)
    make_pdu(*m.tx, 1000); /* lost */
  std::vector<std::pair<uint64_t, int>> retx;
  for (uint64_t t = 2; t <= 300 && m.rx->delivered.size() < 4; t++) {
    m.time(t);
    for (Bytes pdu; !(pdu = make_pdu(*m.tx, 1000)).empty();) {
      EXPECT_TRUE(am_poll(pdu));
      retx.emplace_back(t, am_sn(pdu, 12));
      rx_pdu(*m.rx, pdu);
    }
    for (Bytes pdu; !(pdu = make_pdu(*m.rx, 1000)).empty();)
      rx_pdu(*m.tx, pdu);
  }
  EXPECT_EQ(retx, (std::vector<std::pair<uint64_t, int>>{{46, 0}, {91, 1}, {136, 2}, {181, 3}}));
  EXPECT_EQ(m.tx->acked, (std::vector<int>{0, 1, 2, 3}));
}

/* maxRetxThreshold reached (38.322 5.3.2) through t-PollRetransmit */
TEST(nr_rlc_peer, am_max_retx_by_poll_retransmit)
{
  AmConfig cfg;
  cfg.t_poll_retransmit = 10;
  cfg.max_retx = 2;
  Manual m(cfg);
  l2::Rng rng(5);
  tx_sdu(*m.tx, make_sdu(rng, 0, 100), 0);
  make_pdu(*m.tx, 1000); /* lost */
  std::vector<int> reached_after;
  for (uint64_t t = 2; t <= 100; t++) {
    m.time(t);
    if (!make_pdu(*m.tx, 1000).empty())
      reached_after.push_back(m.tx->max_retx_reached);
  }
  /* RETX_COUNT is 0 on the first retransmission and reaches maxRetxThreshold
   * on the third. today: indicated again on every later retransmission;
   * 38.322 5.3.2 indicates when RETX_COUNT = maxRetxThreshold (once) */
  EXPECT_EQ(reached_after, (std::vector<int>{0, 0, 1, 2, 3, 4, 5, 6, 7}));
}

/* maxRetxThreshold reached through NACKs: each STATUS NACKing the SDU while
 * it is not pending retransmission counts once */
TEST(nr_rlc_peer, am_max_retx_by_nack)
{
  AmConfig cfg;
  cfg.t_poll_retransmit = 1000;
  cfg.t_reassembly = 5;
  cfg.max_retx = 3;
  Manual m(cfg);
  l2::Rng rng(6);
  tx_sdu(*m.tx, make_sdu(rng, 0, 1000), 0);
  tx_sdu(*m.tx, make_sdu(rng, 1, 10), 1);
  int sn0_sent = 0;
  int sn0_sent_when_reached = -1;
  for (uint64_t t = 2; t <= 400 && sn0_sent_when_reached < 0; t++) {
    m.time(t);
    /* a new SDU per ms: its poll makes the receiver send a STATUS (NACK 0
     * once t-Reassembly has expired) */
    tx_sdu(*m.tx, make_sdu(rng, t, 10), t);
    /* SN 0 always lost, sent in two segments */
    for (Bytes pdu; !(pdu = make_pdu(*m.tx, 600)).empty();) {
      if (am_sn(pdu, 12) == 0) {
        sn0_sent += am_si(pdu) != 2; /* count the SDU once, on its first segment */
        continue;
      }
      rx_pdu(*m.rx, pdu);
    }
    for (Bytes pdu; !(pdu = make_pdu(*m.rx, 600)).empty();)
      rx_pdu(*m.tx, pdu);
    if (m.tx->max_retx_reached && sn0_sent_when_reached < 0)
      sn0_sent_when_reached = sn0_sent;
  }
  /* sent once, then retransmitted with RETX_COUNT 0, 1, 2; NACKed again: 3 */
  EXPECT_EQ(sn0_sent_when_reached, 4);
  EXPECT_EQ(m.tx->max_retx_reached, 1);
}

/* the window stalls when TX_Next = TX_Next_Ack + AM_Window_Size; the last new
 * PDU then carries a poll (38.322 5.3.3.2) */
TEST(nr_rlc_peer, am_window_stall)
{
  AmConfig cfg;
  cfg.t_poll_retransmit = 20;
  cfg.t_status_prohibit = 5;
  Pair p(new_am(cfg), new_am(cfg), {}, {});
  p.ul_grant = [] { return 2000; };
  p.dl_grant = [] { return 2000; };
  const int n = 2100;
  Source src;
  l2::Rng rng(7);
  for (int i = 0; i < n; i++)
    src.sdus.push_back(make_sdu(rng, i, 10));
  src.feed(*p.ue);
  ASSERT_TRUE(src.all_given());
  std::set<int> sns;
  bool polled_2047 = false;
  int status_sent = 0;
  p.tap = [&](const Bytes &pdu, bool uplink) {
    if (!uplink) {
      status_sent += am_is_control(pdu);
      return;
    }
    if (am_is_control(pdu))
      return;
    sns.insert(am_sn(pdu, 12));
    if (am_sn(pdu, 12) == 2047 && am_poll(pdu))
      polled_2047 = true;
  };
  /* STATUS PDUs are not sent */
  p.dl_enabled = false;
  for (int i = 0; i < 200; i++)
    p.tick();
  EXPECT_EQ(sns.size(), 2048u);
  EXPECT_EQ(*sns.rbegin(), 2047);
  EXPECT_TRUE(polled_2047);
  EXPECT_EQ(p.gnb->delivered.size(), 2048u);
  EXPECT_TRUE(p.ue->acked.empty());
  EXPECT_GT(buffer_status(*p.ue, 100000).tx_size, 0) << "SDUs are waiting for the window";
  EXPECT_GT(stats(*p.ue).txpdu_retx_pkts, 0u) << "t-PollRetransmit retransmits during the stall";

  p.dl_enabled = true;
  for (int i = 0; i < 200 && p.ue->acked.size() < (size_t)n; i++)
    p.tick();
  EXPECT_GT(status_sent, 0);
  EXPECT_EQ(count(p.gnb->delivered), count(src.sdus));
  EXPECT_EQ(p.ue->acked.size(), (size_t)n);
}

/* t-StatusProhibit (38.322 5.3.4): with a poll in every PDU, a STATUS PDU is
 * sent at most once per t-StatusProhibit */
TEST(nr_rlc_peer, am_t_status_prohibit)
{
  AmConfig cfg;
  cfg.t_status_prohibit = 20;
  cfg.poll_pdu = 1;
  Manual m(cfg);
  l2::Rng rng(8);
  std::vector<uint64_t> status_at;
  for (uint64_t t = 1; t <= 100; t++) {
    m.time(t);
    tx_sdu(*m.tx, make_sdu(rng, t, 20), t);
    Bytes pdu = make_pdu(*m.tx, 1000);
    ASSERT_TRUE(am_poll(pdu));
    rx_pdu(*m.rx, pdu);
    Bytes status = make_pdu(*m.rx, 1000);
    if (status.empty())
      continue;
    EXPECT_TRUE(am_is_control(status));
    status_at.push_back(t);
    rx_pdu(*m.tx, status);
  }
  /* sent again once the 20 ms timer expired */
  EXPECT_EQ(status_at, (std::vector<uint64_t>{1, 21, 41, 61, 81}));
  EXPECT_EQ(m.tx->acked.size(), 81u) << "SDUs sent up to the last STATUS are acked";
}

/* t-Reassembly (38.322 5.2.3.2.4): a gap triggers a STATUS on expiry only */
TEST(nr_rlc_peer, am_t_reassembly)
{
  AmConfig cfg;
  cfg.t_reassembly = 15;
  Manual m(cfg);
  l2::Rng rng(9);
  for (int i = 0; i < 3; i++)
    tx_sdu(*m.tx, make_sdu(rng, i, 30), i);
  make_pdu(*m.tx, 100); /* SN 0 lost */
  m.time(5);
  rx_pdu(*m.rx, make_pdu(*m.tx, 100)); /* SN 1: timer starts at 5 */
  m.time(10);
  rx_pdu(*m.rx, make_pdu(*m.tx, 100)); /* SN 2, polled: STATUS with ACK_SN 0 */
  EXPECT_EQ(l2::to_hex(make_pdu(*m.rx, 100)), "000000");
  std::vector<uint64_t> status_at;
  for (uint64_t t = 11; t <= 60; t++) {
    m.time(t);
    Bytes status = make_pdu(*m.rx, 100);
    if (status.empty())
      continue;
    status_at.push_back(t);
    /* ACK_SN 3, NACK_SN 0 */
    EXPECT_EQ(l2::to_hex(status), l2::to_hex(l2::from_hex("00 03 80 00 00")));
  }
  /* expiry at 5 + 15; the timer is not restarted since nothing is beyond
   * RX_Highest_Status + 1 */
  EXPECT_EQ(status_at, std::vector<uint64_t>{20});
}

/* re-establishment of both entities in the middle of a transfer (38.322 5.1.2):
 * what was not delivered is dropped, the transfer then restarts from SN 0 */
TEST(nr_rlc_peer, am_reestablishment_mid_transfer)
{
  AmConfig cfg;
  cfg.t_reassembly = 20;
  cfg.t_status_prohibit = 10;
  cfg.poll_pdu = 16;
  l2::Link::Config link = impaired(0.1, 0.05, 0.2, 8, 2);
  Pair p(new_am(cfg), new_am(cfg), link, link);
  l2::Rng traffic(p.rng.seed() ^ 0x1234);
  p.ul_grant = [&] { return 20 + (int)traffic.below(1000); };
  p.dl_grant = [&] { return 20 + (int)traffic.below(1000); };
  Source ul_old, dl_old, ul_new, dl_new;
  ul_new.first_id = dl_new.first_id = 1000;
  for (int i = 0; i < 100; i++) {
    ul_old.sdus.push_back(make_sdu(traffic, i, sdu_size(traffic)));
    dl_old.sdus.push_back(make_sdu(traffic, i, sdu_size(traffic)));
    ul_new.sdus.push_back(make_sdu(traffic, 1000 + i, sdu_size(traffic)));
    dl_new.sdus.push_back(make_sdu(traffic, 1000 + i, sdu_size(traffic)));
  }
  for (int i = 0; i < 150; i++) {
    ul_old.feed(*p.ue);
    dl_old.feed(*p.gnb);
    p.tick();
  }
  ASSERT_GT(buffer_status(*p.ue, 100000).tx_size, 0) << "not in the middle of the transfer";
  ASSERT_GT(p.gnb->delivered.size(), 0u);
  ASSERT_LT(p.gnb->delivered.size(), ul_old.sdus.size());

  for (auto &[e, src] : {std::make_pair(p.gnb.get(), &ul_old), std::make_pair(p.ue.get(), &dl_old)}) {
    Counts sent = count(src->sdus);
    for (auto &[sdu, n] : count(e->delivered))
      EXPECT_LE(n, sent[sdu]) << "delivered more often than sent";
  }
  for (Entity *e : {p.ue.get(), p.gnb.get()}) {
    reestablish(*e);
    nr_rlc_entity_buffer_status_t bs = buffer_status(*e, 100000);
    EXPECT_EQ(bs.tx_size + bs.retx_size + bs.status_size, 0);
    EXPECT_EQ(available_tx_space(*e), cfg.maxsize * 5);
    e->delivered.clear();
    e->acked.clear();
  }
  /* HARQ is flushed too: nothing in flight survives */
  p.new_links();

  int ticks = 0;
  for (;
       ticks < 20000
       && (p.gnb->delivered.size() < 100 || p.ue->delivered.size() < 100 || p.ue->acked.size() < 100 || p.gnb->acked.size() < 100);
       ticks++) {
    ul_new.feed(*p.ue);
    dl_new.feed(*p.gnb);
    p.tick();
  }
  ASSERT_LT(ticks, 20000);
  EXPECT_EQ(count(p.gnb->delivered), count(ul_new.sdus));
  EXPECT_EQ(count(p.ue->delivered), count(dl_new.sdus));
  for (Entity *e : {p.ue.get(), p.gnb.get()})
    for (int id : e->acked)
      EXPECT_GE(id, 1000) << "no SDU of before the re-establishment is acked";
}

/* buffer_status() follows what is queued: header + data per SDU or segment */
TEST(nr_rlc_peer, am_buffer_status)
{
  for (int sn_bits : {12, 18}) {
    AmConfig cfg;
    cfg.sn_bits = sn_bits;
    cfg.t_reassembly = 5;
    cfg.t_poll_retransmit = 1000;
    Manual m(cfg);
    int h = sn_bits == 12 ? 2 : 3; /* header without SO */
    l2::Rng rng(10);
    tx_sdu(*m.tx, make_sdu(rng, 0, 100), 0);
    tx_sdu(*m.tx, make_sdu(rng, 1, 200), 1);
    auto bs = buffer_status(*m.tx, 1000);
    EXPECT_EQ(bs.tx_size, h + 100 + h + 200);
    EXPECT_EQ(bs.retx_size, 0);
    EXPECT_EQ(bs.status_size, 0);

    /* first segment of SN 0 with 40 data bytes: 60 left, header with SO */
    Bytes seg = make_pdu(*m.tx, h + 40);
    EXPECT_EQ(seg.size(), (size_t)h + 40);
    EXPECT_EQ(buffer_status(*m.tx, 1000).tx_size, h + 2 + 60 + h + 200);
    /* a grant of exactly tx_size: both PDUs fit, the queue is empty */
    int left = buffer_status(*m.tx, 1000).tx_size;
    Bytes rest = make_pdu(*m.tx, left);
    EXPECT_EQ(rest.size(), (size_t)h + 2 + 60);
    Bytes sn1 = make_pdu(*m.tx, left - rest.size());
    EXPECT_EQ(sn1.size(), (size_t)h + 200);
    EXPECT_EQ(buffer_status(*m.tx, 1000).tx_size, 0);

    /* SN 0 second segment lost: NACK with SO range, retx_size counts it */
    rx_pdu(*m.rx, seg);
    rx_pdu(*m.rx, sn1);
    EXPECT_EQ(buffer_status(*m.rx, 1000).status_size, 3) << "poll on the last PDU";
    rx_pdu(*m.tx, make_pdu(*m.rx, 1000));
    m.time(7);
    bs = buffer_status(*m.rx, 1000);
    Bytes status = make_pdu(*m.rx, 1000);
    EXPECT_EQ(bs.status_size, (int)status.size());
    /* NACK_SN 0 with SO 40..end; ACK_SN 2 */
    EXPECT_EQ(bs.status_size, 3 + h + 4) << "ACK + NACK_SN with SO";
    rx_pdu(*m.tx, status);
    bs = buffer_status(*m.tx, 1000);
    EXPECT_EQ(bs.retx_size, h + 2 + 60);
    EXPECT_EQ(bs.tx_size, 0);
    rx_pdu(*m.rx, make_pdu(*m.tx, 1000));
    EXPECT_EQ(buffer_status(*m.tx, 1000).retx_size, 0);
    EXPECT_EQ(m.rx->delivered.size(), 2u);
  }
}

/*************************************************************************/
/* UM                                                                    */
/*************************************************************************/

class UmPeer : public testing::TestWithParam<int> {};

/* segmentation and reassembly with reordering, the SN wraps around */
TEST_P(UmPeer, segments_reassembled_under_reorder)
{
  int sn_bits = GetParam();
  l2::Link::Config link = impaired(0, 0, 0.3, 8, 1);
  Pair p(new_um(sn_bits, 50), new_um(sn_bits, 50), link, {});
  l2::Rng traffic(p.rng.seed() ^ 0x77);
  p.ul_grant = [&] { return traffic.chance(0.02) ? 3000 : 10 + (int)traffic.below(400); };
  Source src;
  for (int i = 0; i < 400; i++)
    src.sdus.push_back(make_sdu(traffic, i, sdu_size(traffic, 3000)));
  int segmented = 0;
  /* SI = 10: last segment, one per segmented SDU */
  p.tap = [&](const Bytes &pdu, bool) { segmented += (pdu[0] >> 6) == 2; };
  for (int i = 0; i < 5000 && p.gnb->delivered.size() < src.sdus.size(); i++) {
    src.feed(*p.ue);
    p.tick();
  }
  for (int i = 0; i < 100; i++)
    p.tick();
  if (sn_bits == 6) {
    EXPECT_GT(segmented, 2 * 64) << "SN wraps around";
  }
  EXPECT_EQ(count(p.gnb->delivered), count(src.sdus));
  EXPECT_EQ(buffer_status(*p.ue, 100000).tx_size, 0);
}

/* loss: incomplete SDUs are discarded at t-Reassembly expiry, never delivered
 * corrupted or twice; duplicated segments are not delivered twice */
TEST_P(UmPeer, loss_and_duplicates)
{
  int sn_bits = GetParam();
  l2::Link::Config link = impaired(0.1, 0.1, 0.3, 8, 1);
  Pair p(new_um(sn_bits, 20), new_um(sn_bits, 20), link, {});
  l2::Rng traffic(p.rng.seed() ^ 0x99);
  /* every SDU is segmented: a whole SDU PDU has no SN and every copy of it
   * would be delivered (see um_whole_sdu_duplicate) */
  p.ul_grant = [&] { return 10 + (int)traffic.below(150); };
  Source src;
  for (int i = 0; i < 300; i++)
    src.sdus.push_back(make_sdu(traffic, i, 200 + traffic.below(3000)));
  for (int i = 0; i < 20000 && !(src.all_given() && buffer_status(*p.ue, 100000).tx_size == 0); i++) {
    src.feed(*p.ue);
    p.tick();
  }
  for (int i = 0; i < 100; i++)
    p.tick();
  Counts sent = count(src.sdus);
  Counts got = count(p.gnb->delivered);
  for (auto &[sdu, n] : got)
    EXPECT_LE(n, sent[sdu]) << "delivered more often than sent";
  EXPECT_LT(got.size(), sent.size()) << "some SDUs lost";
  EXPECT_GT(got.size(), 0u);
  EXPECT_GT(stats(*p.gnb).rxpdu_dd_pkts, 0u);
}

INSTANTIATE_TEST_SUITE_P(nr_rlc_peer, UmPeer, testing::Values(6, 12), [](const testing::TestParamInfo<int> &info) {
  return "sn" + std::to_string(info.param);
});

/* an SDU discarded before any of it was sent (38.322 5.4) gives its room in
 * the TX buffer back, in AM and in UM */
TEST(nr_rlc_peer, discarded_sdu_frees_tx_space)
{
  AmConfig cfg;
  cfg.maxsize = 1000;
  for (auto &e : {new_am(cfg), new_um(12, 30, 1000)}) {
    const int space = available_tx_space(*e);
    l2::Rng rng(16);
    tx_sdu(*e, make_sdu(rng, 0, 300), 0);
    tx_sdu(*e, make_sdu(rng, 1, 200), 1);
    EXPECT_EQ(available_tx_space(*e), space - 500);
    e->e->discard_sdu(e->e, 1);
    EXPECT_EQ(available_tx_space(*e), space - 300) << "mode " << e->mode;
    EXPECT_EQ(buffer_status(*e, 1000).tx_size, 300 + (e->mode == NR_RLC_AM ? 2 : 1));
  }
}

/* t-Reassembly (38.322 5.2.2.2.4): the segments of an incomplete SDU are
 * dropped on expiry, later SDUs are reassembled */
TEST(nr_rlc_peer, um_t_reassembly_discards)
{
  for (int sn_bits : {6, 12}) {
    auto tx = new_um(sn_bits, 30);
    auto rx = new_um(sn_bits, 30);
    set_time(*tx, 1);
    set_time(*rx, 1);
    l2::Rng rng(11);
    Bytes a = make_sdu(rng, 0, 300);
    Bytes b = make_sdu(rng, 1, 300);
    tx_sdu(*tx, a, 0);
    tx_sdu(*tx, b, 1);
    int h = sn_bits == 12 ? 2 : 1;
    std::vector<Bytes> pdus;
    for (Bytes pdu; !(pdu = make_pdu(*tx, 110)).empty();)
      pdus.push_back(pdu);
    /* 300 bytes: 110 - h, 110 - h - 2, rest */
    ASSERT_EQ(pdus.size(), 6u);
    EXPECT_EQ(pdus[0].size(), 110u);
    EXPECT_EQ(pdus[2].size(), (size_t)h + 2 + 300 - (110 - h) - (110 - h - 2));
    /* SDU a: middle segment lost */
    rx_pdu(*rx, pdus[0]);
    rx_pdu(*rx, pdus[2]);
    EXPECT_TRUE(rx->delivered.empty());
    set_time(*rx, 30);
    EXPECT_EQ(stats(*rx).rxpdu_dd_pkts, 0u);
    /* expiry at 1 + 30 */
    set_time(*rx, 31);
    EXPECT_EQ(stats(*rx).rxpdu_dd_pkts, 2u) << "both received segments of SN 0 dropped";
    /* the lost segment arriving late is out of the reassembly window */
    rx_pdu(*rx, pdus[1]);
    EXPECT_TRUE(rx->delivered.empty());
    EXPECT_EQ(stats(*rx).rxpdu_dd_pkts, 3u);
    for (int i = 3; i < 6; i++)
      rx_pdu(*rx, pdus[i]);
    EXPECT_EQ(rx->delivered, std::vector<Bytes>{b});
  }
}

/* a whole-SDU UMD PDU carries no SN (38.322 6.2.2.3): every copy is delivered */
TEST(nr_rlc_peer, um_whole_sdu_duplicate)
{
  auto tx = new_um(12, 30);
  auto rx = new_um(12, 30);
  Bytes sdu = l2::from_hex("01 02 03");
  tx_sdu(*tx, sdu, 0);
  Bytes pdu = make_pdu(*tx, 100);
  EXPECT_EQ(l2::to_hex(pdu), "00010203");
  rx_pdu(*rx, pdu);
  rx_pdu(*rx, pdu);
  EXPECT_EQ(rx->delivered, (std::vector<Bytes>{sdu, sdu}));
}

TEST(nr_rlc_peer, um_buffer_status)
{
  for (int sn_bits : {6, 12}) {
    auto tx = new_um(sn_bits, 30);
    l2::Rng rng(12);
    tx_sdu(*tx, make_sdu(rng, 0, 100), 0);
    tx_sdu(*tx, make_sdu(rng, 1, 10), 1);
    /* whole SDU: 1-byte header without SN */
    EXPECT_EQ(buffer_status(*tx, 1000).tx_size, 1 + 100 + 1 + 10);
    int h = sn_bits == 12 ? 2 : 1;
    Bytes first = make_pdu(*tx, 50);
    EXPECT_EQ(first.size(), 50u);
    /* remaining segment: SN and SO */
    EXPECT_EQ(buffer_status(*tx, 1000).tx_size, h + 2 + (100 - (50 - h)) + 1 + 10);
    make_pdu(*tx, 1000);
    EXPECT_EQ(buffer_status(*tx, 1000).tx_size, 1 + 10);
    EXPECT_EQ(make_pdu(*tx, 1000).size(), 11u);
    EXPECT_EQ(buffer_status(*tx, 1000).tx_size, 0);
    EXPECT_EQ(available_tx_space(*tx), 10000000);
  }
}

/*************************************************************************/
/* TM                                                                    */
/*************************************************************************/

/* the SDU is the PDU; no segmentation, a too small grant gives nothing */
TEST(nr_rlc_peer, tm_passthrough)
{
  Pair p(new_tm(), new_tm(), impaired(0, 0, 0, 0, 1), {});
  l2::Rng rng(13);
  std::vector<Bytes> sdus;
  for (int size : {10, 20, 30})
    sdus.push_back(make_sdu(rng, size, size));
  for (int i = 0; i < 3; i++)
    tx_sdu(*p.ue, sdus[i], i);
  EXPECT_EQ(buffer_status(*p.ue, 1000).tx_size, 60);
  std::vector<Bytes> pdus;
  p.tap = [&](const Bytes &pdu, bool) { pdus.push_back(pdu); };
  p.ul_grant = [] { return 25; };
  for (int i = 0; i < 5; i++)
    p.tick();
  /* one PDU per TB: what is left of the grant is too small for the next SDU */
  EXPECT_EQ(pdus, (std::vector<Bytes>{sdus[0], sdus[1]}));
  EXPECT_EQ(buffer_status(*p.ue, 1000).tx_size, 30);
  p.ul_grant = [] { return 30; };
  for (int i = 0; i < 5; i++)
    p.tick();
  EXPECT_EQ(pdus, sdus);
  EXPECT_EQ(p.gnb->delivered, sdus);
  EXPECT_EQ(buffer_status(*p.ue, 1000).tx_size, 0);
}

} // namespace

int main(int argc, char **argv)
{
  logInit();
  uniqCfg = load_configmodule(argc, argv, CONFIG_ENABLECMDLINEONLY);
  g_log->log_component[RLC].level = OAILOG_ERR;
  testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
