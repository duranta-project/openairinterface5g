/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/* Heap allocations and packet copies per SDU on the UE user plane, PDCP over
 * RLC AM with ciphering, after a warm-up: DL from the received MAC PDU to the
 * PDCP SDU, UL from the SDAP packet to the RLC PDU in the MAC buffer.
 * A pool packet taken on the path is a copy: the path itself never fills a
 * new packet otherwise. */

#include <gtest/gtest.h>
#include <cstring>
#include <vector>
extern "C" {
#include "openair2/LAYER2/nr_pdcp/nr_pdcp_entity.h"
#include "openair2/LAYER2/nr_rlc/nr_rlc_entity.h"
#include "openair2/LAYER2/nr_l2_pool/nr_l2_pool.h"
#include "common/utils/LOG/log.h"
#include "l2_alloc.h"
}

namespace {

uint64_t pool_allocs()
{
  pktbuf_pool_t *pool = nr_l2_pool(false);
  uint64_t n = 0;
  for (int c = 0; c < pktbuf_pool_classes(pool); c++) {
    pktbuf_stats_t st;
    pktbuf_pool_stats(pool, c, &st);
    n += st.alloc;
  }
  return n;
}

struct Budget {
  uint64_t mallocs = 0;
  uint64_t copies = 0;
};

/* runs f, adding its heap allocations and pool packets to b */
template <typename F>
void measure(Budget &b, F f)
{
  uint64_t p0 = pool_allocs();
  l2_alloc_reset();
  f();
  b.mallocs += l2_alloc_count();
  b.copies += pool_allocs() - p0;
}

struct Side {
  nr_pdcp_entity_t *pdcp;
  nr_rlc_entity_t *rlc;
  std::vector<std::vector<uint8_t>> delivered;
};

void pdcp_deliver(void *data, nr_pdcp_entity_t *, pkt_t *sdu, const nr_pdcp_integrity_data_t *)
{
  ((Side *)data)->delivered.emplace_back(pkt_data(sdu), pkt_data(sdu) + pkt_len(sdu));
  pkt_free(sdu);
}

void rlc_deliver(void *data, nr_rlc_entity_t *, pkt_t *sdu)
{
  Side *s = (Side *)data;
  s->pdcp->recv_pdu(s->pdcp, sdu);
}

void rlc_acked(void *, nr_rlc_entity_t *, int) {}
void rlc_max_retx(void *, nr_rlc_entity_t *) {}

void make_side(Side &s, bool gnb)
{
  nr_pdcp_entity_security_keys_and_algos_t sec = {};
  sec.ciphering_algorithm = 2;
  for (int i = 0; i < NR_K_KEY_SIZE; i++)
    sec.ciphering_key[i] = 0x10 + i;
  nr_pdpc_max_count_reached_data_t mcr = {};
  s.pdcp = new_nr_pdcp_entity(NR_PDCP_DRB_AM, gnb, 1, 1, false, false, pdcp_deliver, &s, NULL, mcr, UINT32_MAX, 18, 100, -1, &sec);
  s.rlc = new_nr_rlc_entity_am(1000000, 1000000, rlc_deliver, &s, rlc_acked, NULL, rlc_max_retx, NULL, 45, 35, 0, 8, 3000, 8, 18);
}

/* moves the PDUs tx has for a grant to rx, as one MAC TB would */
void transfer(Side &tx, Budget &tx_budget, Side &rx, Budget &rx_budget, int grant)
{
  std::vector<std::vector<uint8_t>> tb;
  measure(tx_budget, [&] {
    std::vector<uint8_t> buf(grant);
    int left = grant;
    while (left > 8) {
      int n = tx.rlc->generate_pdu(tx.rlc, (char *)buf.data(), left);
      if (n <= 0)
        break;
      tb.emplace_back(buf.begin(), buf.begin() + n);
      left -= n;
    }
  });
  measure(rx_budget, [&] {
    for (auto &pdu : tb) {
      pkt_t p = pkt_borrow(pdu.data(), pdu.size());
      rx.rlc->recv_pdu(rx.rlc, &p);
    }
  });
}

class l2_budget : public ::testing::Test {
 protected:
  Side gnb, ue;
  Budget gnb_tx, ue_rx, ue_tx, gnb_rx;
  uint64_t now = 1;
  int id = 0;

  void SetUp() override
  {
    make_side(gnb, true);
    make_side(ue, false);
  }
  void TearDown() override
  {
    for (Side *s : {&gnb, &ue}) {
      s->rlc->delete_entity(s->rlc);
      s->pdcp->delete_entity(s->pdcp);
    }
  }

  /* one ms: count SDUs of size bytes each way, both MAC TBs, STATUS PDUs */
  void tick(int count, int size, bool measured)
  {
    Budget unused;
    for (int i = 0; i < count; i++) {
      std::vector<uint8_t> payload(size, (uint8_t)id);
      for (Side *s : {&gnb, &ue}) {
        /* the TUN read or GTP stand-in: not part of the path */
        pkt_t *sdu = pkt_copy_in(nr_l2_pool(false), PKTBUF_HEADROOM, payload.data(), payload.size());
        ASSERT_NE(sdu, nullptr);
        measure(s == &ue && measured ? ue_tx : unused, [&] {
          pkt_t *pdu = s->pdcp->process_sdu(s->pdcp, sdu, id);
          ASSERT_NE(pdu, nullptr);
          s->rlc->recv_sdu(s->rlc, pdu, id);
        });
      }
      id++;
    }
    for (Side *s : {&gnb, &ue}) {
      s->pdcp->set_time(s->pdcp, now);
      s->rlc->set_time(s->rlc, now);
    }
    transfer(gnb, unused, ue, measured ? ue_rx : unused, 20000);
    transfer(ue, measured ? ue_tx : unused, gnb, unused, 20000);
    now++;
  }
};

TEST_F(l2_budget, ue_user_plane)
{
  const int size = 1400;
  for (int t = 0; t < 200; t++)
    tick(4, size, false);
  size_t ue_before = ue.delivered.size();
  size_t gnb_before = gnb.delivered.size();
  const int ticks = 500;
  for (int t = 0; t < ticks; t++)
    tick(4, size, true);
  ASSERT_EQ(ue.delivered.size() - ue_before, (size_t)ticks * 4);
  ASSERT_EQ(gnb.delivered.size() - gnb_before, (size_t)ticks * 4);
  const double sdus = ticks * 4;
  printf("per SDU: DL rx mallocs %.2f copies %.2f, UL tx mallocs %.2f copies %.2f\n",
         ue_rx.mallocs / sdus, ue_rx.copies / sdus, ue_tx.mallocs / sdus, ue_tx.copies / sdus);
  EXPECT_EQ(ue_rx.mallocs, (uint64_t)sdus) << "DL: the RLC reception entry of each PDU";
  EXPECT_EQ(ue_tx.mallocs, 2 * (uint64_t)sdus) << "UL: the RLC SDU and its segment";
  EXPECT_EQ(ue_rx.copies, 0u) << "DL: a whole SDU goes from the MAC PDU to PDCP and is deciphered in place";
  EXPECT_EQ(ue_tx.copies, 0u) << "UL: the SDAP packet becomes the PDCP PDU and is queued by RLC";
}

} // namespace

int main(int argc, char **argv)
{
  logInit();
  testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
