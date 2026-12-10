/* SPDX-License-Identifier: LicenseRef-CSSL-1.0 */

/* Seeded randomized invariant tests of PDCP over RLC. A bearer is a UE side
 * and a gNB side, each a PDCP entity on top of an RLC entity: PDCP PDUs go to
 * RLC recv_sdu, SDUs delivered by RLC go to PDCP recv_pdu. The MAC is
 * simulated as one transport block per millisecond and per direction, of a
 * random grant size, over an impaired l2::Link (loss, duplication,
 * reordering of whole transport blocks).
 *
 * Invariants:
 * - AM with a t-Reordering longer than any RLC recovery: every SDU delivered
 *   exactly once, byte-identical, in order, within a tick bound;
 * - UM, or AM with a short t-Reordering: the delivered SDUs are a subsequence
 *   of the sent ones (in order, no duplicates), byte-identical;
 * - after both sides are deleted, the packets in use in the pool are back to
 *   their number before the test and no pool exhaustion was counted.
 *
 * Every run draws its link, grants and SDUs from one seed. The default seeds
 * are fixed (a hash of the test name, see l2::test_seed()); L2_SEED replays a
 * seed and L2_STACK_ITERATIONS sets the number of seeds per test (seed,
 * seed + 1, ...). L2_STACK_LOG=<level> turns the OAI log on. */

#include <gtest/gtest.h>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <sstream>
#include <string>
#include <vector>
#include "l2_clock.h"
#include "l2_hex.h"
#include "l2_link.h"
#include "l2_rng.h"
extern "C" {
#include "openair2/LAYER2/nr_rlc/nr_rlc_entity.h"
#include "openair2/LAYER2/nr_pdcp/nr_pdcp_entity.h"
#include "openair2/LAYER2/nr_l2_pool/nr_l2_pool.h"
#include "common/utils/LOG/log.h"
#include "common/config/config_load_configmodule.h"
extern configmodule_interface_t *uniqCfg;
}

namespace {

using l2::Bytes;

/* ---- configuration ---- */

struct BearerConfig {
  bool am = true;
  int rlc_sn_bits = 12; /* AM: 12 or 18, UM: 6 or 12 */
  int pdcp_sn_bits = SHORT_SN_SIZE;
  int nea = 0;
  int nia = 0;
  int t_reordering = -1; /* ms, -1: infinity */
  /* every SDU delivered exactly once, in order; else only an in-order
   * subsequence of the sent SDUs */
  bool all_delivered = true;
  l2::Link::Config link;
  int grant_min = 20;
  int grant_max = 2000;
  int sdus = 150; /* per direction */
  int max_sdu = 9000;
  /* SDUs given to PDCP and not yet delivered by the receiving PDCP, at most;
   * bounds the packets both sides hold so that the shared pool is not
   * exhausted (see am_pdcp_without_packet_loses_acked_sdu) */
  uint32_t max_in_flight = 32;
};

struct StackCase {
  const char *name;
  BearerConfig cfg;
};

std::ostream &operator<<(std::ostream &os, const StackCase &c)
{
  return os << c.name;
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

/* number of seeds per test: L2_STACK_ITERATIONS, else 1 with L2_SEED set, else 6 */
int iterations()
{
  const char *env = getenv("L2_STACK_ITERATIONS");
  if (env && *env)
    return std::max(1, atoi(env));
  const char *seed = getenv("L2_SEED");
  return seed && *seed ? 1 : 6;
}

/* ---- pool accounting ---- */

struct PoolUse {
  uint64_t in_use = 0;
  uint64_t exhausted = 0;
};

PoolUse pool_use(pktbuf_pool_t *pool)
{
  PoolUse u;
  for (int c = 0; c < pktbuf_pool_classes(pool); c++) {
    pktbuf_stats_t st;
    pktbuf_pool_stats(pool, c, &st);
    u.in_use += st.in_use;
    u.exhausted += st.exhausted;
  }
  return u;
}

pktbuf_pool_t *drb_pool()
{
  return nr_l2_pool(false);
}

/* ---- SDUs ---- */

/* the first bytes (up to 4) carry the index so that neighbouring SDUs differ,
 * the rest is random */
Bytes make_sdu(l2::Rng &rng, uint32_t index, int size)
{
  Bytes sdu(size);
  for (auto &b : sdu)
    b = rng.next();
  for (int i = 0; i < 4 && i < size; i++)
    sdu[i] = index >> (8 * i);
  return sdu;
}

/* 1..max: half of them up to 200 bytes, so that both short and long SDUs are frequent */
int sdu_size(l2::Rng &rng, int max)
{
  return rng.chance(0.5) ? 1 + rng.below(max) : 1 + rng.below(std::min(max, 200));
}

/* got is sent with SDUs left out: in order, none twice */
testing::AssertionResult in_order_subset(const std::vector<Bytes> &sent, const std::vector<Bytes> &got)
{
  size_t j = 0;
  for (size_t i = 0; i < got.size(); i++) {
    while (j < sent.size() && sent[j] != got[i])
      j++;
    if (j == sent.size())
      return testing::AssertionFailure() << "delivered SDU " << i << " of " << got.size() << " (" << got[i].size()
                                         << " bytes) is not a sent SDU following the previous delivered one";
    j++;
  }
  return testing::AssertionSuccess();
}

/* ---- one side of a bearer: PDCP over RLC ---- */

struct Side {
  nr_pdcp_entity_t *pdcp = nullptr;
  nr_rlc_entity_t *rlc = nullptr;
  /* SDUs to send, the next one to give to PDCP */
  std::vector<Bytes> sdus;
  size_t next = 0;
  /* what this side's PDCP delivered */
  std::vector<Bytes> delivered;
  std::vector<int> acked;
  int max_retx_reached = 0;
  int alloc_failures = 0;
};

/* RLC delivers its SDUs (PDCP PDUs) to PDCP, ownership passed on */
void rlc_deliver(void *data, nr_rlc_entity_t *, pkt_t *sdu)
{
  Side *s = static_cast<Side *>(data);
  s->pdcp->recv_pdu(s->pdcp, sdu);
}

void rlc_acked(void *data, nr_rlc_entity_t *, int sdu_id)
{
  static_cast<Side *>(data)->acked.push_back(sdu_id);
}

void rlc_max_retx(void *data, nr_rlc_entity_t *)
{
  static_cast<Side *>(data)->max_retx_reached++;
}

/* the SDU may be borrowed: copied before it is freed */
void pdcp_deliver(void *data, nr_pdcp_entity_t *, pkt_t *sdu, const nr_pdcp_integrity_data_t *)
{
  static_cast<Side *>(data)->delivered.emplace_back(pkt_data(sdu), pkt_data(sdu) + pkt_len(sdu));
  pkt_free(sdu);
}

nr_pdcp_entity_security_keys_and_algos_t security(int nea, int nia)
{
  nr_pdcp_entity_security_keys_and_algos_t sec = {};
  sec.ciphering_algorithm = nea;
  sec.integrity_algorithm = nia;
  for (int i = 0; i < NR_K_KEY_SIZE; i++) {
    sec.ciphering_key[i] = 0x10 + i;
    sec.integrity_key[i] = 0x80 + i;
  }
  return sec;
}

const int rlc_maxsize = 200000;

void create(Side &s, const BearerConfig &c, bool is_gnb, int rb_id)
{
  nr_pdcp_entity_security_keys_and_algos_t sec = security(c.nea, c.nia);
  s.pdcp = new_nr_pdcp_entity(c.am ? NR_PDCP_DRB_AM : NR_PDCP_DRB_UM,
                              is_gnb,
                              rb_id,
                              0,
                              false,
                              false,
                              pdcp_deliver,
                              &s,
                              NULL,
                              {},
                              UINT32_MAX,
                              c.pdcp_sn_bits,
                              c.t_reordering,
                              -1,
                              &sec);
  if (c.am) {
    /* t-Reassembly longer than sending a 9000-byte SDU with the smallest
     * grants: see am_nack_of_unsent_tail_moves_tx_next_ack in
     * test_nr_rlc_peer.cpp for the stall a shorter one causes */
    s.rlc = new_nr_rlc_entity_am(rlc_maxsize,
                                 rlc_maxsize,
                                 rlc_deliver,
                                 &s,
                                 rlc_acked,
                                 &s,
                                 rlc_max_retx,
                                 &s,
                                 45,
                                 100,
                                 10,
                                 16,
                                 4000,
                                 32,
                                 c.rlc_sn_bits);
  } else {
    s.rlc = new_nr_rlc_entity_um(rlc_maxsize, rlc_maxsize, rlc_deliver, &s, 50, c.rlc_sn_bits);
  }
}

/* ---- a bearer: UE side, gNB side, uplink and downlink links ---- */

class Bearer {
 public:
  BearerConfig cfg;
  Side ue;
  Side gnb;
  l2::Link ul;
  l2::Link dl;

  Bearer(const BearerConfig &c, l2::Clock &clock, l2::Rng &link_rng, uint64_t traffic_seed, int rb_id)
      : cfg(c), ul(link_rng, clock, c.link), dl(link_rng, clock, c.link), traffic(traffic_seed)
  {
    create(ue, c, false, rb_id);
    create(gnb, c, true, rb_id);
    for (int i = 0; i < c.sdus; i++) {
      ue.sdus.push_back(make_sdu(traffic, i, sdu_size(traffic, c.max_sdu)));
      gnb.sdus.push_back(make_sdu(traffic, i, sdu_size(traffic, c.max_sdu)));
    }
    set_time(clock.now());
  }

  Bearer(const Bearer &) = delete;
  Bearer &operator=(const Bearer &) = delete;

  ~Bearer()
  {
    for (Side *s : {&ue, &gnb}) {
      s->rlc->delete_entity(s->rlc);
      s->pdcp->delete_entity(s->pdcp);
    }
  }

  void set_time(uint64_t now)
  {
    for (Side *s : {&ue, &gnb}) {
      s->rlc->set_time(s->rlc, now);
      s->pdcp->set_time(s->pdcp, now);
    }
  }

  /* one millisecond of MAC, after the clock moved: transport blocks due are
   * received, upper layers give SDUs, a transport block per direction is made */
  void tick()
  {
    ul.deliver_due([this](const Bytes &tb) { receive(gnb, tb); });
    dl.deliver_due([this](const Bytes &tb) { receive(ue, tb); });
    feed(ue, gnb);
    feed(gnb, ue);
    transmit(ue, ul);
    transmit(gnb, dl);
  }

  /* all SDUs given and acknowledged (AM) or sent (UM), nothing in flight */
  bool sent_all()
  {
    for (Side *s : {&ue, &gnb}) {
      if (s->next < s->sdus.size())
        return false;
      if (cfg.am && s->acked.size() < s->sdus.size())
        return false;
      nr_rlc_entity_buffer_status_t bs = s->rlc->buffer_status(s->rlc, 1000000);
      if (bs.tx_size || bs.retx_size)
        return false;
    }
    return ul.in_flight() == 0 && dl.in_flight() == 0;
  }

  bool delivered_all() const
  {
    return gnb.delivered.size() >= ue.sdus.size() && ue.delivered.size() >= gnb.sdus.size();
  }

  bool done()
  {
    return sent_all() && (!cfg.all_delivered || delivered_all());
  }

  /* the invariants, once done() and drained */
  void check(const std::string &what)
  {
    SCOPED_TRACE(what);
    struct Direction {
      const char *name;
      Side &tx;
      Side &rx;
    };
    for (const Direction &d : {Direction{"uplink", ue, gnb}, Direction{"downlink", gnb, ue}}) {
      SCOPED_TRACE(d.name);
      EXPECT_EQ(d.tx.alloc_failures, 0);
      if (cfg.all_delivered) {
        ASSERT_EQ(d.rx.delivered.size(), d.tx.sdus.size());
        for (size_t i = 0; i < d.tx.sdus.size(); i++)
          ASSERT_EQ(d.rx.delivered[i], d.tx.sdus[i]) << "SDU " << i;
      } else {
        EXPECT_TRUE(in_order_subset(d.tx.sdus, d.rx.delivered));
        EXPECT_GT(d.rx.delivered.size(), 0u);
      }
      if (cfg.am) {
        std::vector<int> acked = d.tx.acked;
        std::sort(acked.begin(), acked.end());
        std::vector<int> ids(d.tx.sdus.size());
        for (size_t i = 0; i < ids.size(); i++)
          ids[i] = i;
        EXPECT_EQ(acked, ids) << "every SDU acknowledged once by RLC";
        EXPECT_EQ(d.tx.max_retx_reached, 0);
      }
      nr_pdcp_statistics_t st;
      d.rx.pdcp->get_stats(d.rx.pdcp, &st);
      EXPECT_EQ(st.txsdu_pkts, d.rx.delivered.size());
    }
  }

 private:
  l2::Rng traffic;

  /* SDUs from tx's upper layer while RLC has room (none while the pool runs
   * low) and at most max_in_flight, and never more than half the receiving
   * PDCP window, so that COUNTs are never ambiguous */
  void feed(Side &tx, Side &rx)
  {
    while (tx.next < tx.sdus.size()) {
      const Bytes &sdu = tx.sdus[tx.next];
      if (tx.rlc->available_tx_space(tx.rlc) < (int)sdu.size() + 3 + 4)
        return;
      if (tx.pdcp->tx_next - rx.pdcp->rx_deliv >= std::min(cfg.max_in_flight, (uint32_t)rx.pdcp->window_size / 2))
        return;
      pkt_t *pdu;
      if (traffic.chance(0.1)) {
        /* borrowed: PDCP copies it */
        Bytes copy = sdu;
        pkt_t b = pkt_borrow(copy.data(), copy.size());
        pdu = tx.pdcp->process_sdu(tx.pdcp, &b, tx.next);
      } else {
        pkt_t *p = pkt_alloc(drb_pool(), PKTBUF_HEADROOM, sdu.size());
        if (p == nullptr) {
          tx.alloc_failures++;
          return;
        }
        memcpy(pkt_data(p), sdu.data(), sdu.size());
        pdu = tx.pdcp->process_sdu(tx.pdcp, p, tx.next);
      }
      if (pdu == nullptr) {
        tx.alloc_failures++;
        return;
      }
      tx.rlc->recv_sdu(tx.rlc, pdu, tx.next);
      tx.next++;
    }
  }

  /* RLC PDUs as many as fit in the grant, each with a 2-byte length */
  void transmit(Side &tx, l2::Link &link)
  {
    if (traffic.chance(0.1))
      return;
    int left = cfg.grant_min + traffic.below(cfg.grant_max - cfg.grant_min + 1);
    Bytes tb;
    Bytes buf;
    while (left > 0) {
      buf.resize(left);
      int n = tx.rlc->generate_pdu(tx.rlc, reinterpret_cast<char *>(buf.data()), left);
      if (n <= 0)
        break;
      tb.push_back(n >> 8);
      tb.push_back(n & 0xff);
      tb.insert(tb.end(), buf.begin(), buf.begin() + n);
      left -= n;
    }
    if (!tb.empty())
      link.send(std::move(tb));
  }

  /* each PDU of the transport block to RLC, borrowed as the MAC does or as a
   * packet of the pool */
  void receive(Side &rx, const Bytes &tb)
  {
    Bytes copy = tb;
    for (size_t i = 0; i + 2 <= copy.size();) {
      uint32_t len = copy[i] << 8 | copy[i + 1];
      uint8_t *pdu = copy.data() + i + 2;
      if (traffic.chance(0.5)) {
        pkt_t b = pkt_borrow(pdu, len);
        rx.rlc->recv_pdu(rx.rlc, &b);
      } else {
        pkt_t *p = pkt_copy_in(drb_pool(), 0, pdu, len);
        if (p == nullptr)
          rx.alloc_failures++;
        else
          rx.rlc->recv_pdu(rx.rlc, p);
      }
      i += 2 + len;
    }
  }
};

/* bearers on one clock, driven interleaved; stops when every bearer is done
 * or after bound ticks, then drains for drain ticks. Returns the ticks run
 * before draining. */
int run(l2::Clock &clock, l2::Rng &rng, std::vector<std::unique_ptr<Bearer>> &bearers, int bound, int drain)
{
  clock.on_tick([&bearers](uint64_t now) {
    for (auto &b : bearers)
      b->set_time(now);
  });
  std::vector<size_t> order(bearers.size());
  for (size_t i = 0; i < order.size(); i++)
    order[i] = i;
  auto step = [&] {
    clock.advance(1);
    /* a random bearer order every millisecond */
    for (size_t i = order.size(); i > 1; i--)
      std::swap(order[i - 1], order[rng.below(i)]);
    for (size_t i : order)
      bearers[i]->tick();
  };
  auto all_done = [&] {
    for (auto &b : bearers)
      if (!b->done())
        return false;
    return true;
  };
  int ticks = 0;
  for (; ticks < bound && !all_done(); ticks++)
    step();
  for (int i = 0; i < drain; i++)
    step();
  return ticks;
}

/* ticks for t-Reordering to flush what waits after the last transport block */
int drain_ticks(const BearerConfig &c)
{
  return 200 + std::max(c.t_reordering, 0) * 2 + (int)c.link.delay_ms + (int)c.link.reorder_max_ms;
}

/* state of a stalled bearer and of the pool */
std::string describe(const Bearer &b)
{
  std::ostringstream os;
  os << "ul given " << b.ue.next << "/" << b.ue.sdus.size() << " delivered " << b.gnb.delivered.size() << " acked "
     << b.ue.acked.size() << ", dl given " << b.gnb.next << "/" << b.gnb.sdus.size() << " delivered " << b.ue.delivered.size()
     << " acked " << b.gnb.acked.size();
  for (const Side *s : {&b.gnb, &b.ue}) {
    nr_pdcp_statistics_t st;
    s->pdcp->get_stats(s->pdcp, &st);
    os << "\n"
       << (s == &b.gnb ? "gNB" : "UE") << ": RLC delivered " << s->rlc->stats.txsdu_pkts << ", PDCP received " << st.rxpdu_pkts
       << " discarded " << st.rxpdu_dd_pkts << " delivered " << st.txsdu_pkts << " RX_DELIV " << s->pdcp->rx_deliv << " RX_NEXT "
       << s->pdcp->rx_next;
  }
  for (int c = 0; c < pktbuf_pool_classes(drb_pool()); c++) {
    pktbuf_stats_t st;
    pktbuf_pool_stats(drb_pool(), c, &st);
    os << "\npool class " << st.size << ": count " << st.count << " in_use " << st.in_use << " in_use_max " << st.in_use_max
       << " exhausted " << st.exhausted;
  }
  return os.str();
}

const int tick_bound = 30000;

/* one bearer, one seed */
void run_one(const BearerConfig &c, uint64_t seed)
{
  const PoolUse before = pool_use(drb_pool());
  {
    l2::Clock clock(1000);
    l2::Rng rng(seed);
    std::vector<std::unique_ptr<Bearer>> bearers;
    bearers.push_back(std::make_unique<Bearer>(c, clock, rng, seed ^ 0x5a5a5a5a5a5aULL, 1));
    Bearer &b = *bearers[0];
    int ticks = run(clock, rng, bearers, tick_bound, drain_ticks(c));
    ASSERT_LT(ticks, tick_bound) << "stalled: " << describe(b);
    b.check("bearer");
    if (c.link.loss > 0) {
      EXPECT_GT(b.ul.counters().lost + b.dl.counters().lost, 0u);
    }
    if (c.link.loss == 0 && c.link.dup == 0 && c.link.reorder == 0) {
      EXPECT_EQ(b.gnb.delivered, b.ue.sdus);
      EXPECT_EQ(b.ue.delivered, b.gnb.sdus);
    }
  }
  const PoolUse after = pool_use(drb_pool());
  EXPECT_EQ(after.in_use, before.in_use) << "packets leaked";
  EXPECT_EQ(after.exhausted, before.exhausted) << "pool exhausted";
}

/* ---- single bearer cases ---- */

class L2Stack : public testing::TestWithParam<StackCase> {};

TEST_P(L2Stack, invariants_hold)
{
  const uint64_t base = l2::test_seed();
  const int n = iterations();
  for (int k = 0; k < n && !HasFailure(); k++) {
    const uint64_t seed = base + k;
    SCOPED_TRACE("seed " + std::to_string(seed) + ": replay with L2_SEED=" + std::to_string(seed));
    run_one(GetParam().cfg, seed);
  }
}

BearerConfig am(int rlc_sn, int pdcp_sn, int nea, int nia, int t_reordering, l2::Link::Config link)
{
  BearerConfig c;
  c.am = true;
  c.rlc_sn_bits = rlc_sn;
  c.pdcp_sn_bits = pdcp_sn;
  c.nea = nea;
  c.nia = nia;
  c.t_reordering = t_reordering;
  c.link = link;
  return c;
}

BearerConfig um(int rlc_sn, int pdcp_sn, int nea, int nia, int t_reordering, l2::Link::Config link)
{
  BearerConfig c = am(rlc_sn, pdcp_sn, nea, nia, t_reordering, link);
  c.am = false;
  c.all_delivered = link.loss == 0;
  return c;
}

BearerConfig with_grants(BearerConfig c, int grant_min, int grant_max, int sdus, int max_sdu = 9000, uint32_t max_in_flight = 32)
{
  c.max_in_flight = max_in_flight;
  c.grant_min = grant_min;
  c.grant_max = grant_max;
  c.sdus = sdus;
  c.max_sdu = max_sdu;
  return c;
}

BearerConfig partial(BearerConfig c)
{
  c.all_delivered = false;
  return c;
}

const l2::Link::Config clean = impaired(0, 0, 0, 0, 2);
const l2::Link::Config lossy = impaired(0.1, 0.05, 0.2, 8, 2);
const l2::Link::Config reorder_dup = impaired(0, 0.1, 0.3, 8, 1);

INSTANTIATE_TEST_SUITE_P(
    l2_stack,
    L2Stack,
    testing::Values(
        StackCase{"am_clean", am(12, SHORT_SN_SIZE, 0, 0, -1, clean)},
        StackCase{"am_rlc12_pdcp12_lossy", am(12, SHORT_SN_SIZE, 0, 0, -1, lossy)},
        StackCase{"am_rlc12_pdcp12_nea2_nia2_lossy", am(12, SHORT_SN_SIZE, 2, 2, 1000, lossy)},
        StackCase{"am_rlc18_pdcp18_nea2_nia2_lossy", am(18, LONG_SN_SIZE, 2, 2, -1, lossy)},
        StackCase{"am_rlc18_pdcp12_nea1_nia1_lossy", am(18, SHORT_SN_SIZE, 1, 1, 1000, lossy)},
        StackCase{"am_rlc12_pdcp18_nea2_lossy", am(12, LONG_SN_SIZE, 2, 0, -1, lossy)},
        /* most SDUs segmented */
        StackCase{"am_small_grants", with_grants(am(12, SHORT_SN_SIZE, 2, 2, -1, lossy), 20, 400, 60)},
        /* several whole SDUs per transport block */
        StackCase{"am_large_grants", with_grants(am(18, LONG_SN_SIZE, 0, 2, -1, lossy), 9100, 20000, 400)},
        /* many small SDUs: the 12-bit RLC SN wraps around, the PDCP window
         * limits the SDUs in flight */
        StackCase{"am_small_sdus_sn_wrap", with_grants(am(12, SHORT_SN_SIZE, 2, 2, -1, lossy), 100, 1500, 5000, 60, 4096)},
        /* t-Reordering shorter than RLC recovery: PDCP gives up on SDUs RLC
         * delivers later */
        StackCase{"am_short_t_reordering", partial(am(12, SHORT_SN_SIZE, 2, 2, 10, lossy))},
        StackCase{"um_clean", um(12, SHORT_SN_SIZE, 0, 0, 20, clean)},
        StackCase{"um_reorder_dup", um(12, SHORT_SN_SIZE, 2, 2, 50, reorder_dup)},
        StackCase{"um_rlc6_pdcp12_lossy", um(6, SHORT_SN_SIZE, 0, 0, 20, lossy)},
        StackCase{"um_rlc12_pdcp18_nea2_nia2_lossy", um(12, LONG_SN_SIZE, 2, 2, 100, lossy)},
        StackCase{"um_rlc6_pdcp18_nea1_nia1_lossy", um(6, LONG_SN_SIZE, 1, 1, 0, lossy)},
        StackCase{"um_small_grants", with_grants(um(12, SHORT_SN_SIZE, 2, 0, 50, lossy), 20, 400, 60)},
        StackCase{"um_small_sdus_sn_wrap", with_grants(um(6, SHORT_SN_SIZE, 0, 2, 30, lossy), 100, 1500, 5000, 60, 4096)}),
    [](const testing::TestParamInfo<StackCase> &info) { return std::string(info.param.name); });

/* ---- several bearers ---- */

/* six bearers (UEs) of mixed configurations sharing the pool, driven
 * interleaved in random order every millisecond */
TEST(L2StackMulti, interleaved_bearers)
{
  const uint64_t base = l2::test_seed();
  const int n = iterations();
  const std::vector<BearerConfig> configs = {
      am(12, SHORT_SN_SIZE, 2, 2, -1, lossy),
      am(18, LONG_SN_SIZE, 0, 0, 1000, lossy),
      with_grants(am(12, SHORT_SN_SIZE, 1, 1, -1, lossy), 20, 400, 40),
      um(12, SHORT_SN_SIZE, 2, 2, 50, lossy),
      um(6, LONG_SN_SIZE, 0, 0, 20, reorder_dup),
      partial(am(12, SHORT_SN_SIZE, 0, 2, 10, lossy)),
  };
  for (int k = 0; k < n && !HasFailure(); k++) {
    const uint64_t seed = base + k;
    SCOPED_TRACE("seed " + std::to_string(seed) + ": replay with L2_SEED=" + std::to_string(seed));
    const PoolUse before = pool_use(drb_pool());
    {
      l2::Clock clock(1000);
      l2::Rng rng(seed);
      std::vector<std::unique_ptr<Bearer>> bearers;
      int drain = 0;
      for (size_t i = 0; i < configs.size(); i++) {
        bearers.push_back(std::make_unique<Bearer>(configs[i], clock, rng, seed * 31 + i, 1 + i % 4));
        drain = std::max(drain, drain_ticks(configs[i]));
      }
      int ticks = run(clock, rng, bearers, tick_bound, drain);
      for (size_t i = 0; i < bearers.size(); i++) {
        ASSERT_LT(ticks, tick_bound) << "stalled: bearer " << i << ": " << describe(*bearers[i]);
        bearers[i]->check("bearer " + std::to_string(i));
      }
    }
    const PoolUse after = pool_use(drb_pool());
    EXPECT_EQ(after.in_use, before.in_use) << "packets leaked";
    EXPECT_EQ(after.exhausted, before.exhausted) << "pool exhausted";
  }
}

/* ---- behaviour found by the randomized tests, pinned ---- */

/* entities driven by hand, no link */
struct ManualSides {
  BearerConfig cfg;
  Side ue;
  Side gnb;

  ManualSides()
  {
    cfg = am(12, SHORT_SN_SIZE, 0, 0, -1, clean);
    create(ue, cfg, false, 1);
    create(gnb, cfg, true, 1);
    time(1);
  }
  ~ManualSides()
  {
    for (Side *s : {&ue, &gnb}) {
      s->rlc->delete_entity(s->rlc);
      s->pdcp->delete_entity(s->pdcp);
    }
  }
  void time(uint64_t now)
  {
    for (Side *s : {&ue, &gnb}) {
      s->rlc->set_time(s->rlc, now);
      s->pdcp->set_time(s->pdcp, now);
    }
  }
  /* SDU through the UE PDCP: the PDCP PDU */
  Bytes pdcp_pdu(const Bytes &sdu)
  {
    pkt_t *p = pkt_copy_in(drb_pool(), PKTBUF_HEADROOM, sdu.data(), sdu.size());
    p = ue.pdcp->process_sdu(ue.pdcp, p, 0);
    Bytes pdu(pkt_data(p), pkt_data(p) + pkt_len(p));
    pkt_free(p);
    return pdu;
  }
  static void rx(Side &s, const Bytes &pdu)
  {
    Bytes copy = pdu;
    pkt_t b = pkt_borrow(copy.data(), copy.size());
    s.rlc->recv_pdu(s.rlc, &b);
  }
  static Bytes tx(Side &s, int grant)
  {
    Bytes buf(grant);
    int n = s.rlc->generate_pdu(s.rlc, reinterpret_cast<char *>(buf.data()), grant);
    buf.resize(std::max(n, 0));
    return buf;
  }
};

/* AMD PDU, 12-bit SN 0 (TS 38.322 6.2.2.4): the bytes [so, so + len) of sdu */
Bytes amd_segment(const Bytes &sdu, int si, bool poll, int so, int len)
{
  Bytes pdu = {(uint8_t)(0x80 | (poll ? 0x40 : 0) | si << 4), 0};
  if (si >= 2) {
    pdu.push_back(so >> 8);
    pdu.push_back(so & 0xff);
  }
  pdu.insert(pdu.end(), sdu.begin() + so, sdu.begin() + so + len);
  return pdu;
}

/* Segments [0, 10) [10, 15) [15, 20) then a retransmission re-segmented as
 * [10, 30), last: all bytes are there, though the last element of the
 * SO-ordered reception list ends at 20. 38.322 5.2.3.2.3: once all byte
 * segments are received, the SDU is reassembled and delivered. */
TEST(L2Stack, am_overlapping_last_segment_delivered)
{
  ManualSides m;
  Bytes sdu(28);
  for (size_t i = 0; i < sdu.size(); i++)
    sdu[i] = 0x40 + i;
  Bytes pdu = m.pdcp_pdu(sdu);
  ASSERT_EQ(pdu.size(), 30u);
  ManualSides::rx(m.gnb, amd_segment(pdu, 1, false, 0, 10));
  ManualSides::rx(m.gnb, amd_segment(pdu, 3, false, 10, 5));
  ManualSides::rx(m.gnb, amd_segment(pdu, 3, false, 15, 5));
  ManualSides::rx(m.gnb, amd_segment(pdu, 2, true, 10, 20));
  m.time(2);
  /* ACK_SN = 1: SN 0 acknowledged */
  EXPECT_EQ(l2::to_hex(ManualSides::tx(m.gnb, 1000)), "000100");
  EXPECT_EQ(m.gnb.rlc->stats.txsdu_pkts, 1u);
  EXPECT_EQ(m.gnb.delivered, std::vector<Bytes>({sdu}));
}

/* An AM PDCP PDU that arrives out of order while the pool has no packet of
 * its size left. Today: RLC acknowledges it, PDCP discards it (recv_pdu,
 * "no packet buffer left") and, with t-Reordering infinite, waits for its
 * COUNT forever: SDU 1 is lost and every later SDU is held. In the
 * randomized runs this happens when the receiving sides hold more packets
 * than the pool keeps free below pktbuf_pool_low(), which only stops the
 * transmitting sides (am_large_grants with no bound on the SDUs in flight). */
TEST(L2StackPinned, am_pdcp_without_packet_loses_acked_sdu)
{
  const PoolUse before = pool_use(drb_pool());
  {
    ManualSides m;
    std::vector<Bytes> sdus;
    for (int i = 0; i < 3; i++) {
      sdus.emplace_back(2000, i);
      pkt_t *p = pkt_copy_in(drb_pool(), PKTBUF_HEADROOM, sdus[i].data(), sdus[i].size());
      m.ue.rlc->recv_sdu(m.ue.rlc, m.ue.pdcp->process_sdu(m.ue.pdcp, p, i), i);
    }
    /* SN 0 lost */
    ASSERT_GT(ManualSides::tx(m.ue, 2100).size(), 2000u);

    /* take every packet of the class a 2002-byte PDU needs */
    const int jumbo = pktbuf_pool_classes(drb_pool()) - 1;
    pktbuf_stats_t st;
    pktbuf_pool_stats(drb_pool(), jumbo, &st);
    ASSERT_GT(st.size, 2002u);
    std::vector<pkt_t *> held;
    for (uint64_t i = st.in_use; i < st.count; i++)
      held.push_back(pkt_alloc(drb_pool(), 0, 2002));
    ASSERT_NE(held.back(), nullptr);

    /* SN 1, borrowed as from the MAC: PDCP must copy it to keep it */
    ManualSides::rx(m.gnb, ManualSides::tx(m.ue, 2100));
    nr_pdcp_statistics_t pst;
    m.gnb.pdcp->get_stats(m.gnb.pdcp, &pst);
    EXPECT_EQ(pst.rxpdu_pkts, 1u);
    EXPECT_EQ(pst.rxpdu_dd_pkts, 1u);
    for (pkt_t *p : held)
      pkt_free(p);

    /* lossless from now on */
    for (uint64_t now = 2; now < 500; now++) {
      m.time(now);
      Bytes status = ManualSides::tx(m.gnb, 1000);
      if (!status.empty())
        ManualSides::rx(m.ue, status);
      Bytes data = ManualSides::tx(m.ue, 2100);
      if (!data.empty())
        ManualSides::rx(m.gnb, data);
    }
    std::vector<int> acked = m.ue.acked;
    std::sort(acked.begin(), acked.end());
    EXPECT_EQ(acked, (std::vector<int>{0, 1, 2}));
    EXPECT_EQ(m.gnb.rlc->stats.txsdu_pkts, 3u);
    /* today: SDU 1 lost, SDU 2 held for good; should be all three */
    EXPECT_EQ(m.gnb.delivered, std::vector<Bytes>{sdus[0]});
    EXPECT_EQ(m.gnb.pdcp->rx_deliv, 1u);
    EXPECT_EQ(m.gnb.pdcp->rx_next, 3u);
  }
  const PoolUse after = pool_use(drb_pool());
  EXPECT_EQ(after.in_use, before.in_use);
  EXPECT_EQ(after.exhausted, before.exhausted + 1);
}

} // namespace

int main(int argc, char **argv)
{
  logInit();
  uniqCfg = load_configmodule(argc, argv, CONFIG_ENABLECMDLINEONLY);
  set_glog(getenv("L2_STACK_LOG") ? atoi(getenv("L2_STACK_LOG")) : OAILOG_DISABLE);
  testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
