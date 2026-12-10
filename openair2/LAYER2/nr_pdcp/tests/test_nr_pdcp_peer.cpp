/* SPDX-License-Identifier: LicenseRef-CSSL-1.0 */

/* A transmitting and a receiving PDCP entity of the same type, connected by an
 * impaired l2::Link and driven by an l2::Clock. Characterizes the entity as it
 * is today: delivery under loss/duplication/reordering, counters, COUNT wrap,
 * re-establishment and suspend (TS 38.323 5.1.2, 5.1.4), integrity, max COUNT
 * signalling and the SDAP header.
 *
 * Every call into the entity goes through rx_pdu(), tx_sdu() and
 * deliver_sdu_shim(), so a change of the entity buffer API touches only them. */

#include "gtest/gtest.h"
extern "C" {
#include "openair2/LAYER2/nr_pdcp/nr_pdcp_entity.h"
#include "openair2/LAYER2/nr_l2_pool/nr_l2_pool.h"
#include "common/utils/LOG/log.h"
}
#include <cstring>
#include <set>
#include <string>
#include <vector>
#include "l2_clock.h"
#include "l2_hex.h"
#include "l2_link.h"
#include "l2_rng.h"

static const int t_reordering = 100;

/* ---- entity API adapter ---- */

/* recv_pdu takes a packet and works in place: the entity gets a copy */
static void rx_pdu(nr_pdcp_entity_t *e, const l2::Bytes &pdu)
{
  pkt_t *p = pkt_copy_in(nr_l2_pool(e->type == NR_PDCP_SRB), 0, pdu.data(), pdu.size());
  ASSERT_NE(p, nullptr);
  e->recv_pdu(e, p);
}

/* empty when the entity refuses the SDU */
static l2::Bytes tx_sdu(nr_pdcp_entity_t *e, const l2::Bytes &sdu)
{
  pkt_t *p = pkt_copy_in(nr_l2_pool(e->type == NR_PDCP_SRB), PKTBUF_HEADROOM, sdu.data(), sdu.size());
  p = e->process_sdu(e, p, 0);
  if (p == nullptr)
    return {};
  l2::Bytes pdu(pkt_data(p), pkt_data(p) + pkt_len(p));
  pkt_free(p);
  return pdu;
}

struct delivered_t {
  std::vector<l2::Bytes> sdus;
  std::vector<nr_pdcp_integrity_data_t> integrity;
};

static void deliver_sdu_shim(void *data, nr_pdcp_entity_t *e, pkt_t *sdu, const nr_pdcp_integrity_data_t *msg_integrity)
{
  UNUSED(e);
  delivered_t *d = (delivered_t *)data;
  d->sdus.emplace_back(pkt_data(sdu), pkt_data(sdu) + pkt_len(sdu));
  d->integrity.push_back(*msg_integrity);
  pkt_free(sdu);
}

/* max_count_reached has no user pointer */
static std::vector<nr_pdpc_max_count_reached_data_t> max_count_calls;

static void max_count_shim(nr_pdpc_max_count_reached_data_t data)
{
  max_count_calls.push_back(data);
}

static nr_pdcp_statistics_t stats_of(nr_pdcp_entity_t *e)
{
  nr_pdcp_statistics_t st;
  e->get_stats(e, &st);
  return st;
}

/* ---- SDUs ---- */

/* SDU number i: index in the first 4 bytes, size and content depend on i */
static l2::Bytes sdu_of(uint32_t i, size_t max_extra = 300)
{
  l2::Bytes sdu(4 + (i * 37) % (max_extra + 1));
  memcpy(sdu.data(), &i, 4);
  for (size_t k = 4; k < sdu.size(); k++)
    sdu[k] = i * 7 + k;
  return sdu;
}

static uint32_t index_of(const l2::Bytes &sdu)
{
  uint32_t i;
  memcpy(&i, sdu.data(), 4);
  return i;
}

static std::vector<uint32_t> indexes_of(const std::vector<l2::Bytes> &sdus)
{
  std::vector<uint32_t> v;
  for (const auto &s : sdus)
    v.push_back(index_of(s));
  return v;
}

static std::vector<uint32_t> range(uint32_t from, uint32_t to)
{
  std::vector<uint32_t> v;
  for (uint32_t i = from; i < to; i++)
    v.push_back(i);
  return v;
}

/* ---- peer ---- */

static nr_pdcp_entity_security_keys_and_algos_t security(int nea, int nia, uint8_t key_base = 0)
{
  nr_pdcp_entity_security_keys_and_algos_t sec = {};
  sec.ciphering_algorithm = nea;
  sec.integrity_algorithm = nia;
  for (int i = 0; i < NR_K_KEY_SIZE; i++) {
    sec.ciphering_key[i] = key_base + 0x10 + i;
    sec.integrity_key[i] = key_base + 0x80 + i;
  }
  return sec;
}

struct peer_config {
  nr_pdcp_entity_type_t type = NR_PDCP_DRB_AM;
  int nea = 0;
  int nia = 0;
  int sn_size = SHORT_SN_SIZE;
  bool sdap = false;
  uint32_t max_count = UINT32_MAX;
};

/* gNB transmitting entity -> link -> UE receiving entity. Each ms the link
 * delivers what is due, then the receiving entity sees the new time. The clock
 * starts at 1: t_reordering_start == 0 means "not running". */
class peer {
 public:
  l2::Rng rng;
  l2::Clock clock{1};
  l2::Link link;
  nr_pdcp_entity_t *tx;
  nr_pdcp_entity_t *rx;
  delivered_t out;
  /* SN of each PDU given to the receiving entity, from its header */
  std::vector<uint32_t> arrived_sn;

  peer(const peer_config &cfg, l2::Link::Config link_cfg = {}) : link(rng, clock, link_cfg), cfg(cfg)
  {
    nr_pdcp_entity_security_keys_and_algos_t sec = security(cfg.nea, cfg.nia);
    nr_pdpc_max_count_reached_data_t tx_mcr = {1, 0, 1};
    nr_pdpc_max_count_reached_data_t rx_mcr = {2, 0, 1};
    tx = new_nr_pdcp_entity(cfg.type,
                            1,
                            1,
                            0,
                            cfg.sdap,
                            cfg.sdap,
                            NULL,
                            NULL,
                            max_count_shim,
                            tx_mcr,
                            cfg.max_count,
                            cfg.sn_size,
                            t_reordering,
                            -1,
                            &sec);
    rx = new_nr_pdcp_entity(cfg.type,
                            0,
                            1,
                            0,
                            cfg.sdap,
                            cfg.sdap,
                            deliver_sdu_shim,
                            &out,
                            max_count_shim,
                            rx_mcr,
                            cfg.max_count,
                            cfg.sn_size,
                            t_reordering,
                            -1,
                            &sec);
    rx->set_time(rx, clock.now());
    clock.on_tick([this](uint64_t now) {
      link.deliver_due(now, [this](const l2::Bytes &pdu) { receive(pdu); });
      rx->set_time(rx, now);
    });
    max_count_calls.clear();
  }

  ~peer()
  {
    tx->delete_entity(tx);
    rx->delete_entity(rx);
  }

  l2::Bytes make_pdu(uint32_t i)
  {
    return tx_sdu(tx, sdu_of(i));
  }

  /* SDU i through the link */
  void send(uint32_t i)
  {
    link.send(make_pdu(i));
  }

  /* straight to the receiving entity */
  void receive(const l2::Bytes &pdu)
  {
    uint32_t sn = cfg.sn_size == SHORT_SN_SIZE ? ((pdu[0] & 0xf) << 8) | pdu[1] : ((pdu[0] & 0x3) << 16) | (pdu[1] << 8) | pdu[2];
    arrived_sn.push_back(sn);
    rx_pdu(rx, pdu);
  }

  void run(uint64_t ms)
  {
    clock.advance(ms);
  }

  std::vector<uint32_t> delivered()
  {
    return indexes_of(out.sdus);
  }

  /* both entities to the same keys and algorithms */
  void reestablish(const nr_pdcp_entity_security_keys_and_algos_t &sec)
  {
    tx->reestablish_entity(tx, &sec);
    rx->reestablish_entity(rx, &sec);
  }

 private:
  peer_config cfg;
};

/* ---- peer delivery, clean link ---- */

struct type_security {
  nr_pdcp_entity_type_t type;
  int nea;
  int nia;
};

static std::string type_security_name(const testing::TestParamInfo<type_security> &info)
{
  const char *t = info.param.type == NR_PDCP_DRB_AM ? "drb_am" : info.param.type == NR_PDCP_DRB_UM ? "drb_um" : "srb";
  return std::string(t) + "_nea" + std::to_string(info.param.nea) + "_nia" + std::to_string(info.param.nia);
}

static const auto all_types_security_off_on = testing::Values(type_security{NR_PDCP_DRB_AM, 0, 0},
                                                              type_security{NR_PDCP_DRB_AM, 2, 2},
                                                              type_security{NR_PDCP_DRB_UM, 0, 0},
                                                              type_security{NR_PDCP_DRB_UM, 2, 2},
                                                              type_security{NR_PDCP_SRB, 0, 0},
                                                              type_security{NR_PDCP_SRB, 2, 2});

class nr_pdcp_peer_clean : public testing::TestWithParam<type_security> {};

TEST_P(nr_pdcp_peer_clean, delivers_in_order_with_exact_counters)
{
  const type_security p = GetParam();
  peer_config cfg;
  cfg.type = p.type;
  cfg.nea = p.nea;
  cfg.nia = p.nia;
  peer l(cfg, {.delay_ms = 2});
  const int n = 200;
  const bool has_mac = p.type == NR_PDCP_SRB || p.nia != 0;
  uint32_t sdu_bytes = 0;
  uint32_t pdu_bytes = 0;
  for (int i = 0; i < n; i++) {
    l2::Bytes sdu = sdu_of(i);
    l2::Bytes pdu = l.make_pdu(i);
    ASSERT_EQ(pdu.size(), 2 + sdu.size() + (has_mac ? 4 : 0));
    /* D/C bit set on DRBs only (TS 38.323 6.2.2.1, 6.2.2.2) */
    EXPECT_EQ(pdu[0] & 0x80, p.type == NR_PDCP_SRB ? 0 : 0x80);
    EXPECT_EQ(((pdu[0] & 0xf) << 8) | pdu[1], i);
    const bool payload_clear = memcmp(pdu.data() + 2, sdu.data(), sdu.size()) == 0;
    EXPECT_EQ(payload_clear, p.nea == 0);
    sdu_bytes += sdu.size();
    pdu_bytes += pdu.size();
    l.link.send(pdu);
    l.run(1);
  }
  l.run(2);
  EXPECT_EQ(l.delivered(), range(0, n));
  for (int i = 0; i < n; i++)
    ASSERT_EQ(l.out.sdus[i], sdu_of(i));

  nr_pdcp_statistics_t tx = stats_of(l.tx);
  EXPECT_EQ(tx.rxsdu_pkts, (uint32_t)n);
  EXPECT_EQ(tx.rxsdu_bytes, sdu_bytes);
  EXPECT_EQ(tx.txpdu_pkts, (uint32_t)n);
  EXPECT_EQ(tx.txpdu_bytes, pdu_bytes);
  EXPECT_EQ(tx.txpdu_sn, (uint32_t)n - 1);
  EXPECT_EQ(tx.rxpdu_pkts, 0u);

  nr_pdcp_statistics_t rx = stats_of(l.rx);
  EXPECT_EQ(rx.rxpdu_pkts, (uint32_t)n);
  EXPECT_EQ(rx.rxpdu_bytes, pdu_bytes);
  EXPECT_EQ(rx.rxpdu_sn, (uint32_t)n - 1);
  EXPECT_EQ(rx.txsdu_pkts, (uint32_t)n);
  EXPECT_EQ(rx.txsdu_bytes, sdu_bytes);
  EXPECT_EQ(rx.rxpdu_dd_pkts, 0u);
  EXPECT_EQ(rx.rxpdu_dd_bytes, 0u);
  /* today: not maintained */
  EXPECT_EQ(rx.rxpdu_oo_pkts, 0u);
  EXPECT_EQ(rx.rxpdu_ro_count, 0u);
  EXPECT_EQ(rx.rxsdu_pkts, 0u);

  nr_pdcp_count_t ul = l.tx->get_pdcp_count_ul(l.tx);
  nr_pdcp_count_t dl = l.rx->get_pdcp_count_dl(l.rx);
  EXPECT_EQ(ul.hfn, 0u);
  EXPECT_EQ(ul.sn, (uint32_t)n);
  EXPECT_EQ(dl.hfn, 0u);
  EXPECT_EQ(dl.sn, (uint32_t)n);
}

INSTANTIATE_TEST_SUITE_P(type, nr_pdcp_peer_clean, all_types_security_off_on, type_security_name);

/* ---- impaired link ---- */

class nr_pdcp_peer_impaired : public testing::TestWithParam<type_security> {};

/* extra delay (<= 20 ms) shorter than t-Reordering: everything in order, no loss */
TEST_P(nr_pdcp_peer_impaired, reorder_only_delivers_all_in_order)
{
  const type_security p = GetParam();
  peer_config cfg;
  cfg.type = p.type;
  cfg.nea = p.nea;
  cfg.nia = p.nia;
  peer l(cfg, {.reorder = 0.5, .reorder_max_ms = 20, .delay_ms = 1});
  const int n = 2000;
  for (int i = 0; i < n; i++) {
    l.send(i);
    l.run(1);
  }
  l.run(25);
  ASSERT_EQ(l.link.in_flight(), 0u);
  EXPECT_EQ(l.delivered(), range(0, n));
  nr_pdcp_statistics_t rx = stats_of(l.rx);
  EXPECT_EQ(rx.rxpdu_pkts, (uint32_t)n);
  EXPECT_EQ(rx.txsdu_pkts, (uint32_t)n);
  EXPECT_EQ(rx.rxpdu_dd_pkts, 0u);
}

/* PDUs lost for good: t-Reordering expiry delivers what arrived, in COUNT
 * order, once. Extra delay + link delay < t-Reordering, so no PDU arrives
 * after t-Reordering gave up on it: every distinct PDU that arrived is
 * delivered. */
TEST_P(nr_pdcp_peer_impaired, loss_dup_reorder_delivers_what_arrived_once)
{
  const type_security p = GetParam();
  peer_config cfg;
  cfg.type = p.type;
  cfg.nea = p.nea;
  cfg.nia = p.nia;
  peer l(cfg, {.loss = 0.05, .dup = 0.05, .reorder = 0.3, .reorder_max_ms = 20, .delay_ms = 1});
  const int n = 3000; /* < 4096: SN identifies the SDU */
  for (int i = 0; i < n; i++) {
    l.send(i);
    l.run(1);
  }
  l.run(25 + 2 * (t_reordering + 1));
  ASSERT_EQ(l.link.in_flight(), 0u);
  ASSERT_GT(l.link.counters().lost, 0u);
  ASSERT_GT(l.link.counters().duplicated, 0u);

  std::set<uint32_t> arrived(l.arrived_sn.begin(), l.arrived_sn.end());
  EXPECT_EQ(l.delivered(), std::vector<uint32_t>(arrived.begin(), arrived.end()));
  for (const auto &sdu : l.out.sdus)
    ASSERT_EQ(sdu, sdu_of(index_of(sdu)));

  nr_pdcp_statistics_t rx = stats_of(l.rx);
  EXPECT_EQ(rx.rxpdu_pkts, l.link.counters().delivered);
  EXPECT_EQ(rx.txsdu_pkts, arrived.size());
  /* every PDU is delivered or discarded as duplicate */
  EXPECT_EQ(rx.rxpdu_dd_pkts, l.link.counters().delivered - arrived.size());
}

INSTANTIATE_TEST_SUITE_P(type, nr_pdcp_peer_impaired, all_types_security_off_on, type_security_name);

/* hand-made schedule, exact counters at each step */
TEST(nr_pdcp_peer, loss_dup_counters_step_by_step)
{
  peer l(peer_config{});
  std::vector<l2::Bytes> pdus;
  for (int i = 0; i < 10; i++)
    pdus.push_back(l.make_pdu(i));
  /* 3 and 7 missing, 5 and 9 twice */
  for (int i : {0, 1, 2, 4, 5, 5, 6, 8, 9, 9})
    l.receive(pdus[i]);
  EXPECT_EQ(l.delivered(), std::vector<uint32_t>({0, 1, 2}));
  nr_pdcp_statistics_t rx = stats_of(l.rx);
  EXPECT_EQ(rx.rxpdu_pkts, 10u);
  EXPECT_EQ(rx.rxpdu_dd_pkts, 2u);
  EXPECT_EQ(rx.rxpdu_dd_bytes, (uint32_t)(pdus[5].size() + pdus[9].size()));
  EXPECT_EQ(rx.txsdu_pkts, 3u);
  EXPECT_EQ(rx.rxpdu_sn, 9u);

  /* t-Reordering started when 4 arrived (RX_REORD = 5): expiry delivers 4,
   * then 5 and 6, stops at 7 and restarts with RX_REORD = 10 (TS 38.323 5.2.2.2) */
  l.run(t_reordering);
  EXPECT_EQ(l.delivered().size(), 3u);
  l.run(1);
  EXPECT_EQ(l.delivered(), std::vector<uint32_t>({0, 1, 2, 4, 5, 6}));
  l.run(t_reordering);
  EXPECT_EQ(l.delivered().size(), 6u);
  l.run(1);
  EXPECT_EQ(l.delivered(), std::vector<uint32_t>({0, 1, 2, 4, 5, 6, 8, 9}));

  /* late 3: COUNT < RX_DELIV, discarded */
  l.receive(pdus[3]);
  rx = stats_of(l.rx);
  EXPECT_EQ(rx.rxpdu_pkts, 11u);
  EXPECT_EQ(rx.rxpdu_dd_pkts, 3u);
  EXPECT_EQ(rx.txsdu_pkts, 8u);
  EXPECT_EQ(rx.rxpdu_sn, 3u);
  nr_pdcp_count_t dl = l.rx->get_pdcp_count_dl(l.rx);
  EXPECT_EQ(dl.sn, 10u);
}

/* too short to hold header + MAC-I + 1 byte: counted as discarded */
TEST(nr_pdcp_peer, short_pdu_discarded)
{
  peer_config cfg;
  cfg.type = NR_PDCP_SRB;
  peer l(cfg);
  l.receive(l2::from_hex("00 00 00 00 00 00"));
  EXPECT_TRUE(l.out.sdus.empty());
  nr_pdcp_statistics_t rx = stats_of(l.rx);
  EXPECT_EQ(rx.rxpdu_pkts, 1u);
  EXPECT_EQ(rx.rxpdu_dd_pkts, 1u);
  EXPECT_EQ(rx.rxpdu_dd_bytes, 6u);
}

/* today: a DRB PDU with D/C = 0 is processed as a data PDU (D/C forced to 1);
 * 38.323 6.3.7 says D/C = 0 is a control PDU (status report, ROHC feedback) */
TEST(nr_pdcp_peer, drb_control_pdu_taken_as_data)
{
  peer l(peer_config{});
  l2::Bytes pdu = l.make_pdu(0);
  pdu[0] &= 0x7f;
  l.receive(pdu);
  EXPECT_EQ(l.delivered(), std::vector<uint32_t>({0}));
}

/* ---- COUNT wrap ---- */

/* 12-bit SN over three HFN wraps with NEA2+NIA2 (a wrong HFN fails integrity),
 * random reordering and duplicates, and 16 PDUs sent in reverse across each
 * wrap */
TEST(nr_pdcp_peer, count_wrap_long_run)
{
  peer_config cfg;
  cfg.nea = 2;
  cfg.nia = 2;
  peer l(cfg, {.dup = 0.02, .reorder = 0.3, .reorder_max_ms = 10, .delay_ms = 1});
  const uint32_t n = 3 * 4096 + 100;
  for (uint32_t i = 0; i < n;) {
    if ((i + 8) % 4096 == 0) {
      std::vector<l2::Bytes> block;
      for (int k = 0; k < 16; k++)
        block.push_back(tx_sdu(l.tx, sdu_of(i + k, 16)));
      for (int k = 15; k >= 0; k--)
        l.link.send(block[k]);
      i += 16;
    } else {
      l.link.send(tx_sdu(l.tx, sdu_of(i, 16)));
      i++;
    }
    l.run(1);
  }
  l.run(15);
  ASSERT_EQ(l.link.in_flight(), 0u);
  EXPECT_EQ(l.delivered(), range(0, n));
  nr_pdcp_statistics_t rx = stats_of(l.rx);
  EXPECT_EQ(rx.txsdu_pkts, n);
  EXPECT_EQ(rx.rxpdu_pkts, l.link.counters().delivered);
  EXPECT_EQ(rx.rxpdu_dd_pkts, l.link.counters().duplicated);
  nr_pdcp_count_t ul = l.tx->get_pdcp_count_ul(l.tx);
  nr_pdcp_count_t dl = l.rx->get_pdcp_count_dl(l.rx);
  EXPECT_EQ(ul.hfn, n >> 12);
  EXPECT_EQ(ul.sn, n & 4095);
  EXPECT_EQ(dl.hfn, n >> 12);
  EXPECT_EQ(dl.sn, n & 4095);
}

/* ---- re-establishment (TS 38.323 5.1.2) ---- */

/* 0..4 delivered, 6..9 waiting for 5 */
static std::vector<l2::Bytes> leave_gap_at_5(peer &l)
{
  std::vector<l2::Bytes> pdus;
  for (int i = 0; i < 10; i++)
    pdus.push_back(l.make_pdu(i));
  for (int i = 0; i < 10; i++)
    if (i != 5)
      l.receive(pdus[i]);
  EXPECT_EQ(l.delivered(), range(0, 5));
  return pdus;
}

/* AM DRB: TX_NEXT, RX_NEXT, RX_DELIV, stored SDUs and t-Reordering are kept;
 * new keys apply to the next PDUs */
TEST(nr_pdcp_peer_reestablish, drb_am_keeps_state)
{
  peer_config cfg;
  cfg.nea = 2;
  cfg.nia = 2;
  peer l(cfg);
  std::vector<l2::Bytes> pdus = leave_gap_at_5(l);
  l.reestablish(security(2, 2, 0x40));
  EXPECT_EQ(l.delivered(), range(0, 5));
  /* today: TX does not retransmit SDUs unconfirmed by lower layers (it keeps no
   * copy); 38.323 5.1.2 says AM DRB retransmits them from the first one not
   * confirmed, in ascending COUNT order */
  l2::Bytes next = l.make_pdu(10);
  EXPECT_EQ(((next[0] & 0xf) << 8) | next[1], 10);
  l.receive(next);
  EXPECT_EQ(l.delivered(), range(0, 5));
  /* 5 made with the old keys: deciphered with the new ones, integrity fails */
  l.receive(pdus[5]);
  EXPECT_EQ(stats_of(l.rx).rxpdu_dd_pkts, 1u);
  /* t-Reordering, started before re-establishment, still runs */
  l.run(t_reordering + 1);
  EXPECT_EQ(l.delivered(), std::vector<uint32_t>({0, 1, 2, 3, 4, 6, 7, 8, 9, 10}));
  EXPECT_EQ(stats_of(l.rx).rxpdu_dd_pkts, 1u);
}

/* UM DRB: stored SDUs delivered in COUNT order, TX_NEXT, RX_NEXT and RX_DELIV
 * back to 0, t-Reordering stopped */
TEST(nr_pdcp_peer_reestablish, drb_um_delivers_stored_and_resets)
{
  peer_config cfg;
  cfg.type = NR_PDCP_DRB_UM;
  cfg.nea = 2;
  cfg.nia = 2;
  peer l(cfg);
  leave_gap_at_5(l);
  l.reestablish(security(2, 2, 0x40));
  EXPECT_EQ(l.delivered(), std::vector<uint32_t>({0, 1, 2, 3, 4, 6, 7, 8, 9}));
  nr_pdcp_count_t dl = l.rx->get_pdcp_count_dl(l.rx);
  EXPECT_EQ(dl.sn, 0u);
  EXPECT_EQ(dl.hfn, 0u);
  l2::Bytes next = l.make_pdu(100);
  EXPECT_EQ(((next[0] & 0xf) << 8) | next[1], 0);
  l.receive(next);
  EXPECT_EQ(l.delivered().back(), 100u);
  /* t-Reordering stopped: nothing more on expiry */
  l.run(t_reordering + 1);
  EXPECT_EQ(l.delivered().size(), 10u);
  nr_pdcp_statistics_t rx = stats_of(l.rx);
  EXPECT_EQ(rx.txsdu_pkts, 10u);
  EXPECT_EQ(rx.rxpdu_dd_pkts, 0u);
}

/* SRB: stored SDUs discarded (counted in rxpdu_dd_pkts), TX_NEXT, RX_NEXT and
 * RX_DELIV back to 0 */
TEST(nr_pdcp_peer_reestablish, srb_discards_stored_and_resets)
{
  peer_config cfg;
  cfg.type = NR_PDCP_SRB;
  cfg.nea = 2;
  cfg.nia = 2;
  peer l(cfg);
  std::vector<l2::Bytes> pdus = leave_gap_at_5(l);
  uint32_t stored_bytes = 0;
  for (int i = 6; i < 10; i++)
    stored_bytes += sdu_of(i).size();
  l.reestablish(security(2, 2, 0x40));
  EXPECT_EQ(l.delivered(), range(0, 5));
  nr_pdcp_statistics_t rx = stats_of(l.rx);
  EXPECT_EQ(rx.rxpdu_dd_pkts, 4u);
  /* SDU bytes, not PDU bytes */
  EXPECT_EQ(rx.rxpdu_dd_bytes, stored_bytes);
  l2::Bytes next = l.make_pdu(100);
  EXPECT_EQ(((next[0] & 0xf) << 8) | next[1], 0);
  l.receive(next);
  EXPECT_EQ(l.delivered().back(), 100u);
  l.run(t_reordering + 1);
  EXPECT_EQ(l.delivered().size(), 6u);
}

/* ---- suspend (TS 38.323 5.1.4) ---- */

/* stored SDUs delivered, TX_NEXT, RX_NEXT, RX_DELIV back to 0. Until
 * re-established the entity drops PDUs and refuses SDUs without counting them. */
TEST(nr_pdcp_peer_suspend, delivers_stored_then_blocks_until_reestablished)
{
  peer_config cfg;
  cfg.nea = 2;
  cfg.nia = 2;
  peer l(cfg);
  std::vector<l2::Bytes> pdus = leave_gap_at_5(l);
  l.tx->suspend_entity(l.tx);
  l.rx->suspend_entity(l.rx);
  EXPECT_EQ(l.delivered(), std::vector<uint32_t>({0, 1, 2, 3, 4, 6, 7, 8, 9}));
  nr_pdcp_count_t ul = l.tx->get_pdcp_count_ul(l.tx);
  nr_pdcp_count_t dl = l.rx->get_pdcp_count_dl(l.rx);
  EXPECT_EQ(ul.sn, 0u);
  EXPECT_EQ(dl.sn, 0u);

  /* today: a suspended entity refuses SDUs and drops PDUs, uncounted; 38.323
   * 5.1.4 only resets state, RRC (38.331 5.3.13) stops the bearer */
  nr_pdcp_statistics_t tx_before = stats_of(l.tx);
  nr_pdcp_statistics_t rx_before = stats_of(l.rx);
  EXPECT_TRUE(tx_sdu(l.tx, sdu_of(50)).empty());
  rx_pdu(l.rx, pdus[5]);
  EXPECT_EQ(l.delivered().size(), 9u);
  nr_pdcp_statistics_t tx_after = stats_of(l.tx);
  nr_pdcp_statistics_t rx_after = stats_of(l.rx);
  EXPECT_EQ(tx_after.rxsdu_pkts, tx_before.rxsdu_pkts);
  EXPECT_EQ(tx_after.txpdu_pkts, tx_before.txpdu_pkts);
  EXPECT_EQ(rx_after.rxpdu_pkts, rx_before.rxpdu_pkts);
  EXPECT_EQ(rx_after.rxpdu_dd_pkts, rx_before.rxpdu_dd_pkts);
  EXPECT_EQ(rx_after.txsdu_pkts, rx_before.txsdu_pkts);

  l.reestablish(security(2, 2));
  l2::Bytes next = l.make_pdu(100);
  EXPECT_EQ(((next[0] & 0xf) << 8) | next[1], 0);
  l.receive(next);
  EXPECT_EQ(l.delivered().back(), 100u);
}

/* ---- integrity ---- */

/* MAC-I mismatch on SRB: dropped, counted, nothing to upper layers */
TEST(nr_pdcp_peer_integrity, srb_failure_dropped_and_counted)
{
  peer_config cfg;
  cfg.type = NR_PDCP_SRB;
  cfg.nea = 2;
  cfg.nia = 2;
  peer l(cfg, {.delay_ms = 1});
  /* receiving entity with another integrity key, same ciphering */
  nr_pdcp_entity_security_keys_and_algos_t other = security(-1, 2, 0x40);
  l.rx->set_security(l.rx, &other);
  uint32_t bytes = 0;
  for (int i = 0; i < 20; i++) {
    l2::Bytes pdu = l.make_pdu(i);
    bytes += pdu.size();
    l.link.send(pdu);
    l.run(1);
  }
  l.run(1);
  /* today: the failure is only logged; 38.323 5.9 says indicate the integrity
   * verification failure to upper layers */
  EXPECT_TRUE(l.out.sdus.empty());
  nr_pdcp_statistics_t rx = stats_of(l.rx);
  EXPECT_EQ(rx.rxpdu_pkts, 20u);
  EXPECT_EQ(rx.rxpdu_dd_pkts, 20u);
  EXPECT_EQ(rx.rxpdu_dd_bytes, bytes);
  EXPECT_EQ(rx.txsdu_pkts, 0u);
  /* dropped before RX_NEXT/RX_DELIV are touched */
  EXPECT_EQ(l.rx->get_pdcp_count_dl(l.rx).sn, 0u);

  /* back to the right key: the next PDU (COUNT 20) waits for 0..19 */
  nr_pdcp_entity_security_keys_and_algos_t same = security(-1, 2);
  l.rx->set_security(l.rx, &same);
  l.receive(l.make_pdu(20));
  EXPECT_TRUE(l.out.sdus.empty());
  l.run(t_reordering + 1);
  EXPECT_EQ(l.delivered(), std::vector<uint32_t>({20}));
}

/* SRB without integrity: 4 byte MAC-I of zeros (38.323 6.3.4), not checked */
TEST(nr_pdcp_peer_integrity, srb_without_integrity_carries_zero_mac)
{
  peer_config cfg;
  cfg.type = NR_PDCP_SRB;
  peer l(cfg);
  l2::Bytes sdu = sdu_of(0);
  l2::Bytes pdu = l.make_pdu(0);
  ASSERT_EQ(pdu.size(), 2 + sdu.size() + 4);
  EXPECT_EQ(l2::to_hex(pdu.data() + pdu.size() - 4, 4), "00000000");
  l.receive(pdu);
  ASSERT_EQ(l.out.sdus.size(), 1u);
  EXPECT_EQ(l.out.sdus[0], sdu);
  /* MAC-I, header and COUNT passed up for RRC */
  EXPECT_EQ(l.out.integrity[0].count, 0u);
  EXPECT_EQ(l.out.integrity[0].header_size, 2);
  EXPECT_EQ(l2::to_hex(l.out.integrity[0].mac, 4), "00000000");

  /* any MAC-I accepted */
  l2::Bytes bad = l.make_pdu(1);
  bad.back() ^= 0xff;
  l.receive(bad);
  EXPECT_EQ(l.delivered(), std::vector<uint32_t>({0, 1}));
  EXPECT_EQ(stats_of(l.rx).rxpdu_dd_pkts, 0u);
}

/* SRB ciphered without integrity: the zero MAC-I is ciphered with the data
 * (38.323 5.8) */
TEST(nr_pdcp_peer_integrity, srb_ciphered_zero_mac)
{
  peer_config cfg;
  cfg.type = NR_PDCP_SRB;
  cfg.nea = 2;
  peer l(cfg);
  l2::Bytes pdu = l.make_pdu(0);
  EXPECT_NE(l2::to_hex(pdu.data() + pdu.size() - 4, 4), "00000000");
  l.receive(pdu);
  ASSERT_EQ(l.out.sdus.size(), 1u);
  EXPECT_EQ(l.out.sdus[0], sdu_of(0));
}

/* DRB without integrity: no MAC-I at all */
TEST(nr_pdcp_peer_integrity, drb_without_integrity_has_no_mac)
{
  peer_config cfg;
  cfg.type = NR_PDCP_DRB_UM;
  cfg.nea = 2;
  peer l(cfg);
  l2::Bytes pdu = l.make_pdu(0);
  EXPECT_EQ(pdu.size(), 2 + sdu_of(0).size());
  l.receive(pdu);
  EXPECT_EQ(l.out.sdus, std::vector<l2::Bytes>({sdu_of(0)}));
}

/* ---- max COUNT ---- */

/* fires once per entity when COUNT reaches max_count, PDUs keep flowing; armed
 * again by re-establishment */
TEST(nr_pdcp_peer_max_count, fires_once)
{
  peer_config cfg;
  cfg.nea = 2;
  cfg.nia = 2;
  cfg.max_count = 5;
  peer l(cfg);
  for (int i = 0; i < 5; i++)
    l.receive(l.make_pdu(i));
  EXPECT_TRUE(max_count_calls.empty());
  l.receive(l.make_pdu(5));
  ASSERT_EQ(max_count_calls.size(), 2u);
  EXPECT_EQ(max_count_calls[0].ue_id, 1u); /* transmitting entity */
  EXPECT_EQ(max_count_calls[1].ue_id, 2u); /* receiving entity */
  EXPECT_EQ(max_count_calls[0].rb_id, 1);
  for (int i = 6; i < 20; i++)
    l.receive(l.make_pdu(i));
  EXPECT_EQ(max_count_calls.size(), 2u);
  EXPECT_EQ(l.delivered(), range(0, 20));

  /* AM DRB keeps its COUNTs: the next PDU fires again on both sides */
  l.reestablish(security(2, 2));
  l.receive(l.make_pdu(20));
  EXPECT_EQ(max_count_calls.size(), 4u);
}

TEST(nr_pdcp_peer_max_count, srb_reestablish_rearms_from_count_0)
{
  peer_config cfg;
  cfg.type = NR_PDCP_SRB;
  cfg.max_count = 5;
  peer l(cfg);
  for (int i = 0; i < 10; i++)
    l.receive(l.make_pdu(i));
  EXPECT_EQ(max_count_calls.size(), 2u);
  l.reestablish(security(0, 0));
  for (int i = 0; i < 5; i++)
    l.receive(l.make_pdu(i));
  EXPECT_EQ(max_count_calls.size(), 2u);
  l.receive(l.make_pdu(5));
  EXPECT_EQ(max_count_calls.size(), 4u);
}

/* ---- SDAP header ---- */

/* the SDAP header byte after the PDCP header is neither ciphered nor
 * stripped; integrity covers it (38.323 5.8, 5.9) */
TEST(nr_pdcp_peer_sdap, header_not_ciphered)
{
  peer_config cfg;
  cfg.nea = 2;
  cfg.nia = 2;
  cfg.sdap = true;
  peer l(cfg);
  for (uint8_t h : {0x00, 0x41, 0xbf}) {
    l2::Bytes sdu = sdu_of(h);
    sdu[0] = h;
    l2::Bytes pdu = tx_sdu(l.tx, sdu);
    ASSERT_EQ(pdu.size(), 2 + sdu.size() + 4);
    EXPECT_EQ(pdu[2], h);
    EXPECT_NE(memcmp(pdu.data() + 3, sdu.data() + 1, sdu.size() - 1), 0);
    l.receive(pdu);
    ASSERT_FALSE(l.out.sdus.empty());
    EXPECT_EQ(l.out.sdus.back(), sdu);
  }
  /* a changed SDAP header fails integrity */
  l2::Bytes sdu = sdu_of(3);
  l2::Bytes pdu = tx_sdu(l.tx, sdu);
  pdu[2] ^= 1;
  l.receive(pdu);
  EXPECT_EQ(l.out.sdus.size(), 3u);
  EXPECT_EQ(stats_of(l.rx).rxpdu_dd_pkts, 1u);
}

int main(int argc, char **argv)
{
  logInit();
  set_glog(OAILOG_DISABLE);
  testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
