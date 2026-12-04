/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/* PDCP receive side (TS 38.323 5.2.2): PDUs are made by a transmitting
 * entity and fed, possibly reordered, lost or duplicated, to a receiving
 * entity. Checks delivery order, content, MAC-I/COUNT passed up and drops. */

#include "gtest/gtest.h"
extern "C" {
#include "openair2/LAYER2/nr_pdcp/nr_pdcp_entity.h"
#include "common/utils/LOG/log.h"
}
#include <cstring>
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

static void deliver_pdu(void *data, ue_id_t ue_id, int rb_id, char *buf, int size, int sdu_id)
{
  UNUSED(data);
  UNUSED(ue_id);
  UNUSED(rb_id);
  UNUSED(buf);
  UNUSED(size);
  UNUSED(sdu_id);
}

/* a transmitting entity, a receiving entity and what the receiving one delivered */
class pdcp_link {
 public:
  nr_pdcp_entity_t *tx;
  nr_pdcp_entity_t *rx;
  std::vector<bytes_t> sdus;
  std::vector<nr_pdcp_integrity_data_t> integrity;
  /* SDU delivered from the PDU given to recv_pdu, not from a copy */
  std::vector<bool> from_pdu;

  pdcp_link(nr_pdcp_entity_type_t type, int nea, int nia, int sn_size = 12)
  {
    nr_pdcp_entity_security_keys_and_algos_t sec = {};
    sec.ciphering_algorithm = nea;
    sec.integrity_algorithm = nia;
    for (int i = 0; i < NR_K_KEY_SIZE; i++) {
      sec.ciphering_key[i] = 0x10 + i;
      sec.integrity_key[i] = 0x80 + i;
    }
    tx = new_nr_pdcp_entity(type, 1, 1, 0, false, false, NULL, NULL, deliver_pdu, NULL, sn_size, t_reordering, -1, &sec);
    rx = new_nr_pdcp_entity(type, 0, 1, 0, false, false, deliver_sdu, this, deliver_pdu, NULL, sn_size, t_reordering, -1, &sec);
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
    bytes_t pdu(sdu.size() + 16);
    int size = tx->process_sdu(tx, (char *)sdu.data(), sdu.size(), count, (char *)pdu.data(), pdu.size());
    EXPECT_GT(size, (int)sdu.size());
    pdu.resize(size);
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
    rx_pdu = &pdu;
    rx->recv_pdu(rx, (char *)pdu.data(), pdu.size());
    rx_pdu = NULL;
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
  const bytes_t *rx_pdu = NULL;

  static void deliver_sdu(void *data, nr_pdcp_entity_t *entity, char *buf, int size, const nr_pdcp_integrity_data_t *msg_integrity)
  {
    UNUSED(entity);
    pdcp_link *l = (pdcp_link *)data;
    l->sdus.emplace_back((uint8_t *)buf, (uint8_t *)buf + size);
    l->integrity.push_back(*msg_integrity);
    /* NULL when delivered on t-Reordering expiry */
    const bytes_t *pdu = l->rx_pdu;
    l->from_pdu.push_back(pdu && (uint8_t *)buf >= pdu->data() && (uint8_t *)buf + size <= pdu->data() + pdu->size());
  }
};

struct security_config {
  nr_pdcp_entity_type_t type;
  int nea;
  int nia;
};

class nr_pdcp_rx_entity_in_order : public testing::TestWithParam<security_config> {};

TEST_P(nr_pdcp_rx_entity_in_order, delivered_at_once)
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
                         nr_pdcp_rx_entity_in_order,
                         testing::Values(security_config{NR_PDCP_DRB_AM, 0, 0},
                                         security_config{NR_PDCP_DRB_AM, 2, 0},
                                         security_config{NR_PDCP_DRB_AM, 0, 2},
                                         security_config{NR_PDCP_DRB_AM, 2, 2},
                                         security_config{NR_PDCP_DRB_UM, 1, 1},
                                         security_config{NR_PDCP_SRB, 0, 0},
                                         security_config{NR_PDCP_SRB, 0, 2},
                                         security_config{NR_PDCP_SRB, 2, 2}));

TEST(nr_pdcp_rx_entity, gap_filled)
{
  pdcp_link l(NR_PDCP_DRB_AM, 2, 2);
  std::vector<bytes_t> pdus = l.make_pdus(5);
  l.send(pdus[0]);
  l.send(pdus[2]);
  l.send(pdus[3]);
  EXPECT_EQ(l.sdus, sdus_of({0}));
  l.send(pdus[1]);
  EXPECT_EQ(l.sdus, sdus_of({0, 1, 2, 3}));
  l.send(pdus[4]);
  EXPECT_EQ(l.sdus, sdus_of({0, 1, 2, 3, 4}));
  /* t-Reordering was stopped when the gap was filled: no late delivery */
  l.advance(2 * t_reordering);
  EXPECT_EQ(l.sdus, sdus_of({0, 1, 2, 3, 4}));
}

TEST(nr_pdcp_rx_entity, duplicate_dropped)
{
  pdcp_link l(NR_PDCP_DRB_AM, 2, 2);
  std::vector<bytes_t> pdus = l.make_pdus(3);
  for (int c : {0, 0, 2, 2, 1, 1})
    l.send(pdus[c]);
  EXPECT_EQ(l.sdus, sdus_of({0, 1, 2}));
  EXPECT_EQ(l.stats().rxpdu_dd_pkts, 3u);
}

TEST(nr_pdcp_rx_entity, reordering_timeout)
{
  pdcp_link l(NR_PDCP_DRB_UM, 2, 0);
  std::vector<bytes_t> pdus = l.make_pdus(6);
  l.send(pdus[0]);
  l.send(pdus[2]);
  l.send(pdus[3]);
  l.advance(t_reordering);
  EXPECT_EQ(l.sdus, sdus_of({0}));
  l.advance(1);
  /* 1 is given up: 2 and 3 go up */
  EXPECT_EQ(l.sdus, sdus_of({0, 2, 3}));
  /* late 1 is dropped, the next in-order PDUs go up at once */
  l.send(pdus[1]);
  l.send(pdus[4]);
  l.send(pdus[5]);
  EXPECT_EQ(l.sdus, sdus_of({0, 2, 3, 4, 5}));
}

TEST(nr_pdcp_rx_entity, integrity_failure)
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

/* past the first SN wrap (HFN 0 -> 1), with a gap across it */
class nr_pdcp_rx_entity_count_wrap : public testing::TestWithParam<int> {};

TEST_P(nr_pdcp_rx_entity_count_wrap, gap_across_wrap)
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

INSTANTIATE_TEST_SUITE_P(sn_size, nr_pdcp_rx_entity_count_wrap, testing::Values(12, 18));

int main(int argc, char **argv)
{
  logInit();
  set_glog(OAILOG_DISABLE);
  testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
