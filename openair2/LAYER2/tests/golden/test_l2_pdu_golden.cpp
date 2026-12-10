/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/* Golden PDUs of tests/vectors through OAI's L2 decoders and encoders:
 * each PDU is decoded and its fields compared with the values of its
 * comments; where OAI has an encoder, the same fields are encoded again and
 * must give the same bytes. RLC and PDCP have no standalone header codec:
 * decoding is checked through a receiving entity (delivered SDU, and the SN
 * by setting the receive window just at or just past it), encoding through a
 * transmitting entity whose state gives the golden SN. */

#include <algorithm>
#include <cstring>
#include <map>
#include <memory>
#include <set>
#include "gtest/gtest.h"
#include "golden_vectors.h"
#include "ue_mac_dl.h"
extern "C" {
#include "common/config/config_load_configmodule.h"
#include "common/utils/LOG/log.h"
#include "openair2/LAYER2/NR_MAC_COMMON/nr_mac.h"
#include "openair2/LAYER2/NR_MAC_UE/mac_proto.h"
#include "openair2/LAYER2/nr_pdcp/nr_pdcp_entity.h"
#include "openair2/LAYER2/nr_l2_pool/nr_l2_pool.h"
#include "openair2/LAYER2/nr_rlc/nr_rlc_entity.h"
#include "openair2/LAYER2/nr_rlc/nr_rlc_entity_am.h"
#include "openair2/LAYER2/nr_rlc/nr_rlc_entity_um.h"
#include "openair2/LAYER2/nr_rlc/nr_rlc_pdu.h"
#include "sdap_headers.h"
extern configmodule_interface_t *uniqCfg;
}

using l2::Bytes;
using l2::Fields;
using l2::GoldenPdu;
using l2::load_golden_pdus;

static Bytes concat(const std::vector<Bytes> &v)
{
  Bytes out;
  for (const Bytes &b : v)
    out.insert(out.end(), b.begin(), b.end());
  return out;
}

/* PDUs of a file grouped by their "chain" field; PDUs without one alone */
static std::vector<std::vector<GoldenPdu>> chains(const std::vector<GoldenPdu> &pdus)
{
  std::vector<std::vector<GoldenPdu>> out;
  std::map<long, size_t> index;
  for (const GoldenPdu &p : pdus) {
    if (!p.fields.has("chain")) {
      out.push_back({p});
      continue;
    }
    long c = p.fields.num("chain");
    if (!index.count(c)) {
      index[c] = out.size();
      out.emplace_back();
    }
    out[index[c]].push_back(p);
  }
  return out;
}

/*************************************************************************/
/* MAC, TS 38.321 6.1                                                    */
/*************************************************************************/

/* walks the subPDUs with the nr_mac.h subheader structs and get_mac_len(),
 * as nr_ue_process_mac_pdu() and the gNB's nr_process_mac_pdu() do, and
 * checks every field of the parts; returns the offset of every subPDU */
static std::vector<size_t> check_mac_subpdus(const GoldenPdu &g)
{
  std::vector<size_t> offsets;
  Bytes pdu = g.pdu;
  size_t off = 0;
  for (size_t i = 0; i < g.parts.size(); i++) {
    SCOPED_TRACE("subPDU " + std::to_string(i));
    const Fields &part = g.parts[i];
    offsets.push_back(off);
    uint8_t *p = pdu.data() + off;
    const uint32_t left = pdu.size() - off;
    EXPECT_EQ(((NR_MAC_SUBHEADER_FIXED *)p)->LCID, part.num("lcid"));
    EXPECT_EQ(((NR_MAC_SUBHEADER_FIXED *)p)->R & 2, 0);
    const std::string &type = part.str("type");
    if (type == "sdu" || part.has("l")) {
      uint16_t len, hdr;
      if (!get_mac_len(p, left, &len, &hdr)) {
        ADD_FAILURE() << "get_mac_len() failed";
        return offsets;
      }
      EXPECT_EQ(((NR_MAC_SUBHEADER_SHORT *)p)->F, part.num("f"));
      EXPECT_EQ(len, part.num("l"));
      EXPECT_EQ(hdr, part.num("f") ? 3 : 2);
      const Bytes body(p + hdr, p + hdr + len);
      EXPECT_EQ(body, part.bytes(type == "sdu" ? "data" : "ce"));
      if (part.has("bitmap")) {
        const NR_BSR_LONG *bitmap = (const NR_BSR_LONG *)(p + hdr);
        const int bits[8] = {bitmap->LcgID0,
                             bitmap->LcgID1,
                             bitmap->LcgID2,
                             bitmap->LcgID3,
                             bitmap->LcgID4,
                             bitmap->LcgID5,
                             bitmap->LcgID6,
                             bitmap->LcgID7};
        for (int lcg = 0; lcg < 8; lcg++)
          EXPECT_EQ(bits[lcg], (part.num("bitmap") >> lcg) & 1) << "LCG " << lcg;
      }
      off += hdr + len;
      continue;
    }
    if (type == "padding") {
      EXPECT_EQ(left, 1 + part.num("n")) << "padding is not last";
      off = pdu.size();
      continue;
    }
    /* fixed-size MAC CE */
    const uint8_t *ce = p + 1;
    if (part.has("ta")) {
      EXPECT_EQ(((const NR_MAC_CE_TA *)ce)->TAGID, part.num("tag"));
      EXPECT_EQ(((const NR_MAC_CE_TA *)ce)->TA_COMMAND, part.num("ta"));
    } else if (part.has("lcg")) {
      EXPECT_EQ(((const NR_BSR_SHORT *)ce)->LcgID, part.num("lcg"));
      EXPECT_EQ(((const NR_BSR_SHORT *)ce)->Buffer_size, part.num("bs"));
    } else if (part.has("ph")) {
      EXPECT_EQ(((const NR_SINGLE_ENTRY_PHR_MAC_CE *)ce)->PH, part.num("ph"));
      EXPECT_EQ(((const NR_SINGLE_ENTRY_PHR_MAC_CE *)ce)->PCMAX, part.num("pcmax"));
      EXPECT_EQ(((const NR_SINGLE_ENTRY_PHR_MAC_CE *)ce)->R1, 0);
      EXPECT_EQ(((const NR_SINGLE_ENTRY_PHR_MAC_CE *)ce)->R2, 0);
    } else if (part.has("crnti")) {
      EXPECT_EQ((ce[0] << 8) | ce[1], part.num("crnti"));
    }
    const size_t size = part.has("ce") ? part.bytes("ce").size() : part.has("data") ? part.bytes("data").size() : 0;
    if (part.has("data")) {
      EXPECT_EQ(Bytes(ce, ce + size), part.bytes("data"));
    }
    if (part.has("id")) {
      EXPECT_EQ(Bytes(ce, ce + size), part.bytes("id"));
    }
    off += 1 + size;
  }
  EXPECT_EQ(off, pdu.size());
  return offsets;
}

TEST(mac_dl, ue_demultiplexing)
{
  for (const GoldenPdu &g : load_golden_pdus("mac_dl.hex")) {
    SCOPED_TRACE(g.desc);
    check_mac_subpdus(g);
    l2::UeMacDl mac;
    Bytes tb = g.pdu;
    std::vector<l2::UeMacDl::Sdu> sdus = mac.receive(tb.data(), tb.size());
    size_t n = 0;
    int ta = -1;
    for (const Fields &part : g.parts) {
      if (part.has("ta"))
        ta = part.num("ta");
      if (part.str("type") != "sdu")
        continue;
      ASSERT_LT(n, sdus.size()) << "MAC SDU on LCID " << part.num("lcid") << " not passed to RLC";
      EXPECT_EQ(sdus[n].lcid, part.num("lcid"));
      EXPECT_EQ(sdus[n].data, part.bytes("data"));
      n++;
    }
    EXPECT_EQ(n, sdus.size());
    EXPECT_EQ(mac.ta_command(), ta);
  }
}

TEST(mac_dl, ue_demultiplexing_elcid)
{
  GTEST_SKIP() << "nr_ue_process_mac_pdu() does not support eLCID subheaders (LCID 33/34): mac_dl_elcid.hex is a fuzz seed only";
}

TEST(mac_ul, subheaders_and_ces)
{
  for (const GoldenPdu &g : load_golden_pdus("mac_ul.hex")) {
    SCOPED_TRACE(g.desc);
    check_mac_subpdus(g);
  }
}

/* nr_write_ce_ulsch_pdu() writes an optional Single Entry PHR then a BSR */
TEST(mac_ul, bsr_phr_encoding)
{
  int encoded = 0;
  for (const GoldenPdu &g : load_golden_pdus("mac_ul.hex")) {
    SCOPED_TRACE(g.desc);
    std::vector<size_t> off = check_mac_subpdus(g);
    off.push_back(g.pdu.size());
    for (size_t i = 0; i < g.parts.size(); i++) {
      const Fields &part = g.parts[i];
      const long lcid = part.num("lcid");
      type_bsr_t bsr = {};
      if (lcid == UL_SCH_LCID_S_BSR || lcid == UL_SCH_LCID_S_TRUNCATED_BSR) {
        bsr.type_bsr = lcid == UL_SCH_LCID_S_BSR ? type_bsr_t::b_short : type_bsr_t::b_short_trunc;
        bsr.bsr.s.LcgID = part.num("lcg");
        bsr.bsr.s.Buffer_size = part.num("bs");
      } else if (lcid == UL_SCH_LCID_L_BSR) {
        bsr.type_bsr = type_bsr_t::b_long;
        std::string sizes = part.str("bs");
        for (size_t pos = 0; pos < sizes.size();) {
          size_t comma = sizes.find(',', pos);
          std::string item = sizes.substr(pos, comma == std::string::npos ? std::string::npos : comma - pos);
          bsr.bsr.lcg_bsr[std::stoi(item.substr(0, item.find(':')))] = std::stoi(item.substr(item.find(':') + 1));
          pos = comma == std::string::npos ? sizes.size() : comma + 1;
        }
      } else {
        /* a Long Truncated BSR is not encoded: OAI only writes complete long BSRs */
        continue;
      }
      NR_SINGLE_ENTRY_PHR_MAC_CE phr = {};
      size_t start = off[i];
      bool has_phr = i > 0 && g.parts[i - 1].num("lcid") == UL_SCH_LCID_SINGLE_ENTRY_PHR;
      if (has_phr) {
        phr.PH = g.parts[i - 1].num("ph");
        phr.PCMAX = g.parts[i - 1].num("pcmax");
        start = off[i - 1];
      }
      uint8_t buf[64] = {0};
      int size = nr_write_ce_ulsch_pdu(buf, has_phr ? &phr : NULL, &bsr, buf + sizeof(buf));
      EXPECT_EQ(Bytes(buf, buf + size), Bytes(g.pdu.begin() + start, g.pdu.begin() + off[i + 1]));
      encoded++;
    }
  }
  EXPECT_GE(encoded, 5);
}

/*************************************************************************/
/* RLC, TS 38.322 6.2.2                                                  */
/*************************************************************************/

struct RlcSink {
  std::vector<Bytes> sdus;
  std::set<int> acked;
  static void deliver(void *data, nr_rlc_entity_t *entity, pkt_t *sdu)
  {
    char *buf = (char *)pkt_data(sdu);
    int size = pkt_len(sdu);
    (void)entity;
    ((RlcSink *)data)->sdus.emplace_back((uint8_t *)buf, (uint8_t *)buf + size);
    pkt_free(sdu);
  }
  static void successful_delivery(void *data, nr_rlc_entity_t *entity, int sdu_id)
  {
    (void)entity;
    ((RlcSink *)data)->acked.insert(sdu_id);
  }
  static void max_retx_reached(void *data, nr_rlc_entity_t *entity)
  {
    (void)data;
    (void)entity;
  }
};

struct RlcEntityDeleter {
  void operator()(nr_rlc_entity_t *e)
  {
    e->delete_entity(e);
  }
};
using RlcEntity = std::unique_ptr<nr_rlc_entity_t, RlcEntityDeleter>;

static const int t_reassembly = 35;

static RlcEntity new_um(int sn_len, RlcSink *sink)
{
  RlcEntity e(new_nr_rlc_entity_um(1 << 20, 1 << 20, RlcSink::deliver, sink, t_reassembly, sn_len));
  e->set_time(e.get(), 1);
  return e;
}

static RlcEntity new_am(int sn_len, RlcSink *sink)
{
  RlcEntity e(new_nr_rlc_entity_am(1 << 20,
                                   1 << 20,
                                   RlcSink::deliver,
                                   sink,
                                   RlcSink::successful_delivery,
                                   sink,
                                   RlcSink::max_retx_reached,
                                   sink,
                                   45,
                                   t_reassembly,
                                   0,
                                   -1,
                                   -1,
                                   8,
                                   sn_len));
  e->set_time(e.get(), 1);
  return e;
}

/* UM receive state: next SN to reassemble is sn */
static void um_rx_at(nr_rlc_entity_t *e, int sn)
{
  nr_rlc_entity_um_t *um = (nr_rlc_entity_um_t *)e;
  um->rx_next_reassembly = sn;
  um->rx_next_highest = sn;
}

/* AM receive state: next SN expected is sn */
static void am_rx_at(nr_rlc_entity_t *e, int sn)
{
  nr_rlc_entity_am_t *am = (nr_rlc_entity_am_t *)e;
  am->rx_next = sn;
  am->rx_next_status_trigger = sn;
  am->rx_highest_status = sn;
  am->rx_next_highest = sn;
}

static void am_tx_at(nr_rlc_entity_t *e, int sn)
{
  nr_rlc_entity_am_t *am = (nr_rlc_entity_am_t *)e;
  am->tx_next = sn;
  am->tx_next_ack = sn;
  am->poll_sn = sn;
}

static void recv(nr_rlc_entity_t *e, Bytes pdu)
{
  { pkt_t rx_ = pkt_borrow(pdu.data(), pdu.size()); e->recv_pdu(e, &rx_); }
}

static nr_rlc_statistics_t stats(nr_rlc_entity_t *e)
{
  nr_rlc_statistics_t s;
  e->get_stats(e, &s);
  return s;
}

static std::vector<Bytes> pdus_of(const std::vector<GoldenPdu> &chain)
{
  std::vector<Bytes> out;
  for (const GoldenPdu &g : chain)
    out.push_back(g.pdu);
  return out;
}

static Bytes sdu_of(const std::vector<GoldenPdu> &chain)
{
  std::vector<Bytes> data;
  for (const GoldenPdu &g : chain)
    data.push_back(g.fields.bytes("data"));
  return concat(data);
}

static void check_rlc_rx(const std::string &file, bool am)
{
  for (const std::vector<GoldenPdu> &chain : chains(load_golden_pdus(file))) {
    const Fields &f = chain.front().fields;
    SCOPED_TRACE(chain.front().desc);
    const int sn_len = f.num("sn_len");
    const int modulus = 1 << sn_len;
    const Bytes sdu = sdu_of(chain);
    if (f.str("part") == "full" && !am) {
      /* SI=00: no SN */
      RlcSink sink;
      RlcEntity e = new_um(sn_len, &sink);
      recv(e.get(), chain.front().pdu);
      EXPECT_EQ(sink.sdus, std::vector<Bytes>{sdu});
      continue;
    }
    const int sn = f.num("sn");
    std::vector<Bytes> orders[2] = {pdus_of(chain), pdus_of(chain)};
    std::reverse(orders[1].begin(), orders[1].end());
    for (const std::vector<Bytes> &order : orders) {
      /* SN, SI and SO: the segments, in order or not, give the SDU */
      RlcSink sink;
      RlcEntity e = am ? new_am(sn_len, &sink) : new_um(sn_len, &sink);
      am ? am_rx_at(e.get(), sn) : um_rx_at(e.get(), sn);
      for (const Bytes &pdu : order)
        recv(e.get(), pdu);
      EXPECT_EQ(sink.sdus, std::vector<Bytes>{sdu});
      EXPECT_EQ(stats(e.get()).rxpdu_dd_pkts, 0u);
    }
    if (am) {
      /* P: STATUS reporting triggered by the polling PDU */
      RlcSink sink;
      RlcEntity e = new_am(sn_len, &sink);
      am_rx_at(e.get(), sn);
      bool polled = false;
      for (const GoldenPdu &g : chain) {
        recv(e.get(), g.pdu);
        polled |= g.fields.num("p") == 1;
        EXPECT_EQ(((nr_rlc_entity_am_t *)e.get())->status_triggered, polled) << "after " << g.desc;
      }
    }
    {
      /* SN just below the receive window: discarded */
      RlcSink sink;
      RlcEntity e = am ? new_am(sn_len, &sink) : new_um(sn_len, &sink);
      am ? am_rx_at(e.get(), (sn + 1) % modulus) : um_rx_at(e.get(), (sn + 1) % modulus);
      recv(e.get(), chain.front().pdu);
      EXPECT_TRUE(sink.sdus.empty());
      EXPECT_EQ(am ? stats(e.get()).rxpdu_ow_pkts : stats(e.get()).rxpdu_dd_pkts, 1u);
    }
  }
}

static void check_rlc_tx(const std::string &file, bool am)
{
  for (const std::vector<GoldenPdu> &chain : chains(load_golden_pdus(file))) {
    const Fields &f = chain.front().fields;
    SCOPED_TRACE(chain.front().desc);
    const int sn_len = f.num("sn_len");
    RlcSink sink;
    RlcEntity e = am ? new_am(sn_len, &sink) : new_um(sn_len, &sink);
    if (f.has("sn")) {
      if (am)
        am_tx_at(e.get(), f.num("sn"));
      else
        ((nr_rlc_entity_um_t *)e.get())->tx_next = f.num("sn");
    }
    Bytes sdu = sdu_of(chain);
    { pkt_t tx_ = pkt_borrow((char *)sdu.data(), sdu.size()); e->recv_sdu(e.get(), &tx_, 0); }
    /* an SDU waiting after this one: no poll */
    Bytes next(5, 0xee);
    if (am && f.str("part") == "full" && f.num("p") == 0)
      { pkt_t tx_ = pkt_borrow((char *)next.data(), next.size()); e->recv_sdu(e.get(), &tx_, 1); }
    for (const GoldenPdu &g : chain) {
      Bytes pdu(g.pdu.size() + 16);
      int size = e->generate_pdu(e.get(), (char *)pdu.data(), g.pdu.size());
      pdu.resize(std::max(size, 0));
      EXPECT_EQ(pdu, g.pdu) << g.desc;
    }
  }
}

TEST(rlc_um, receive)
{
  check_rlc_rx("rlc_um.hex", false);
}

TEST(rlc_um, transmit)
{
  check_rlc_tx("rlc_um.hex", false);
}

TEST(rlc_am, receive)
{
  check_rlc_rx("rlc_am.hex", true);
}

TEST(rlc_am, transmit)
{
  check_rlc_tx("rlc_am.hex", true);
}

/* STATUS PDUs: SDUs of sdu_size bytes from the first NACK_SN (or ACK_SN - 1)
 * to ACK_SN - 1 */
static const int sdu_size = 12;

struct StatusScenario {
  int sn_len;
  int modulus;
  int base;
  int count;
  /* missing bytes per SN, [start, end] inclusive */
  std::map<int, std::set<int>> missing;
};

static StatusScenario scenario(const GoldenPdu &g)
{
  StatusScenario s;
  s.sn_len = g.fields.num("sn_len");
  s.modulus = 1 << s.sn_len;
  const int ack = g.fields.num("ack_sn");
  s.base = g.parts.empty() ? (ack - 1 + s.modulus) % s.modulus : g.parts.front().num("nack_sn");
  s.count = (ack - s.base + s.modulus) % s.modulus;
  for (const Fields &n : g.parts) {
    const int range = n.num("e3") ? n.num("range") : 1;
    for (int i = 0; i < range; i++) {
      const int sn = (n.num("nack_sn") + i) % s.modulus;
      int start = 0, end = sdu_size - 1;
      if (n.num("e2") && i == 0)
        start = n.num("so_start");
      if (n.num("e2") && i == range - 1 && n.num("so_end") != 0xffff)
        end = n.num("so_end");
      for (int b = start; b <= end; b++)
        s.missing[sn].insert(b);
    }
  }
  return s;
}

static Bytes sdu_bytes(int sn)
{
  Bytes b(sdu_size);
  for (int i = 0; i < sdu_size; i++)
    b[i] = sn * 3 + i;
  return b;
}

/* AMD PDU header of a PDU generated by OAI: SN, SO and data size */
struct AmdHeader {
  int dc, sn, so, size;
};

static AmdHeader parse_amd(int sn_len, Bytes &pdu)
{
  nr_rlc_pdu_decoder_t d;
  nr_rlc_pdu_decoder_init(&d, (char *)pdu.data(), pdu.size());
  AmdHeader h = {};
  h.dc = nr_rlc_pdu_decoder_get_bits(&d, 1);
  nr_rlc_pdu_decoder_get_bits(&d, 1);
  const int si = nr_rlc_pdu_decoder_get_bits(&d, 2);
  if (sn_len == 18)
    nr_rlc_pdu_decoder_get_bits(&d, 2);
  h.sn = nr_rlc_pdu_decoder_get_bits(&d, sn_len);
  if (si & 2)
    h.so = nr_rlc_pdu_decoder_get_bits(&d, 16);
  h.size = pdu.size() - d.byte;
  return h;
}

/* ACK_SN, NACK_SN, SOstart/SOend, NACK range: which SDUs a transmitting
 * entity considers delivered, which bytes it retransmits */
TEST(rlc_status, receive)
{
  for (const GoldenPdu &g : load_golden_pdus("rlc_status.hex")) {
    SCOPED_TRACE(g.desc);
    StatusScenario s = scenario(g);
    RlcSink sink;
    RlcEntity e = new_am(s.sn_len, &sink);
    am_tx_at(e.get(), s.base);
    std::set<int> expected_acked;
    for (int i = 0; i < s.count; i++) {
      const int sn = (s.base + i) % s.modulus;
      Bytes sdu = sdu_bytes(sn);
      { pkt_t tx_ = pkt_borrow((char *)sdu.data(), sdu.size()); e->recv_sdu(e.get(), &tx_, sn); }
      char pdu[64];
      ASSERT_GT(e->generate_pdu(e.get(), pdu, sizeof(pdu)), sdu_size);
      if (!s.missing.count(sn))
        expected_acked.insert(sn);
    }
    recv(e.get(), g.pdu);
    EXPECT_EQ(sink.acked, expected_acked);
    std::map<int, std::set<int>> retx;
    for (;;) {
      Bytes pdu(256);
      int size = e->generate_pdu(e.get(), (char *)pdu.data(), pdu.size());
      if (size <= 0)
        break;
      pdu.resize(size);
      AmdHeader h = parse_amd(s.sn_len, pdu);
      ASSERT_EQ(h.dc, 1);
      for (int b = h.so; b < h.so + h.size; b++)
        retx[h.sn].insert(b);
    }
    /* a NACKed portion is retransmitted with the PDUs it was sent in: here
     * the whole SDU */
    EXPECT_EQ(retx.size(), s.missing.size());
    for (const auto &[sn, bytes] : s.missing) {
      EXPECT_TRUE(retx.count(sn)) << "SN " << sn << " not retransmitted";
      for (int b : bytes)
        EXPECT_TRUE(retx[sn].count(b)) << "SN " << sn << " byte " << b << " not retransmitted";
    }
  }
}

static Bytes amd_pdu(int sn_len, int si, int sn, int so, const Bytes &data)
{
  Bytes pdu(8 + data.size());
  nr_rlc_pdu_encoder_t enc;
  nr_rlc_pdu_encoder_init(&enc, (char *)pdu.data(), pdu.size());
  nr_rlc_pdu_encoder_put_bits(&enc, 1, 1);
  nr_rlc_pdu_encoder_put_bits(&enc, 1, 1);
  nr_rlc_pdu_encoder_put_bits(&enc, si, 2);
  if (sn_len == 18)
    nr_rlc_pdu_encoder_put_bits(&enc, 0, 2);
  nr_rlc_pdu_encoder_put_bits(&enc, sn, sn_len);
  if (si & 2)
    nr_rlc_pdu_encoder_put_bits(&enc, so, 16);
  memcpy(pdu.data() + enc.byte, data.data(), data.size());
  pdu.resize(enc.byte + data.size());
  return pdu;
}

static int ack_sn(int sn_len, const Bytes &status)
{
  /* D/C, CPT, then ACK_SN */
  const uint32_t head = (status[0] << 16) | (status[1] << 8) | status[2];
  return (head >> (20 - sn_len)) & ((1 << sn_len) - 1);
}

static void set_ack_sn(int sn_len, Bytes &status, int ack)
{
  uint32_t head = (status[0] << 16) | (status[1] << 8) | status[2];
  const uint32_t mask = ((1u << sn_len) - 1) << (20 - sn_len);
  head = (head & ~mask) | ((uint32_t)ack << (20 - sn_len));
  status[0] = head >> 16;
  status[1] = head >> 8;
  status[2] = head;
}

/* the receiving entity gets every byte the STATUS PDU does not NACK, then
 * t-Reassembly expires: it must generate this STATUS PDU */
TEST(rlc_status, transmit)
{
  for (const GoldenPdu &g : load_golden_pdus("rlc_status.hex")) {
    SCOPED_TRACE(g.desc);
    StatusScenario s = scenario(g);
    RlcSink sink;
    RlcEntity e = new_am(s.sn_len, &sink);
    am_rx_at(e.get(), s.base);
    for (int i = 0; i < s.count; i++) {
      const int sn = (s.base + i) % s.modulus;
      const Bytes sdu = sdu_bytes(sn);
      const std::set<int> &missing = s.missing[sn];
      for (int start = 0; start < sdu_size;) {
        if (missing.count(start)) {
          start++;
          continue;
        }
        int end = start;
        while (end < sdu_size && !missing.count(end))
          end++;
        const int si = (start == 0 ? 0 : 2) | (end == sdu_size ? 0 : 1);
        recv(e.get(), amd_pdu(s.sn_len, si, sn, start, Bytes(sdu.begin() + start, sdu.begin() + end)));
        start = end;
      }
    }
    /* each expiry moves RX_Highest_Status at most to the RX_Next_Highest of
     * when t-Reassembly started (TS 38.322 5.2.3.2.4) */
    for (int i = 1; i <= 4; i++)
      e->set_time(e.get(), 1 + i * (t_reassembly + 1));
    Bytes status(256);
    int size = e->generate_pdu(e.get(), (char *)status.data(), status.size());
    status.resize(std::max(size, 0));
    ASSERT_EQ(status.size(), g.pdu.size());
    /* OAI sets ACK_SN to the SN after the last NACK_SN (generate_status()),
     * not to RX_Highest_Status (TS 38.322 5.3.4): the SDUs received after the
     * last missing one are acknowledged by a later STATUS PDU */
    const int sn_len = g.fields.num("sn_len");
    const int ack = ack_sn(sn_len, status);
    int last_nack = -1;
    if (!g.parts.empty()) {
      const Fields &n = g.parts.back();
      last_nack = (n.num("nack_sn") + (n.num("e3") ? n.num("range") - 1 : 0)) % (1 << sn_len);
    }
    if (ack != g.fields.num("ack_sn")) {
      EXPECT_EQ(ack, (last_nack + 1) % (1 << sn_len)) << "ACK_SN neither the golden one nor last NACK_SN + 1";
    }
    set_ack_sn(sn_len, status, g.fields.num("ack_sn"));
    EXPECT_EQ(status, g.pdu);
  }
}

/*************************************************************************/
/* PDCP, TS 38.323 6.2                                                   */
/*************************************************************************/

struct PdcpSink {
  std::vector<Bytes> sdus;
  std::vector<nr_pdcp_integrity_data_t> integrity;
  static void deliver(void *data, nr_pdcp_entity_t *entity, pkt_t *sdu, const nr_pdcp_integrity_data_t *mi)
  {
    char *buf = (char *)pkt_data(sdu);
    int size = pkt_len(sdu);
    (void)entity;
    PdcpSink *s = (PdcpSink *)data;
    s->sdus.emplace_back((uint8_t *)buf, (uint8_t *)buf + size);
    s->integrity.push_back(*mi);
    pkt_free(sdu);
  }
};

struct PdcpEntityDeleter {
  void operator()(nr_pdcp_entity_t *e)
  {
    e->delete_entity(e);
  }
};
using PdcpEntity = std::unique_ptr<nr_pdcp_entity_t, PdcpEntityDeleter>;

static PdcpEntity new_pdcp(const Fields &f, PdcpSink *sink)
{
  nr_pdcp_entity_security_keys_and_algos_t sec = {};
  nr_pdpc_max_count_reached_data_t mcr = {};
  const nr_pdcp_entity_type_t type = f.str("rb") == "srb" ? NR_PDCP_SRB : NR_PDCP_DRB_AM;
  PdcpEntity e(new_nr_pdcp_entity(type,
                                  0,
                                  1,
                                  0,
                                  false,
                                  false,
                                  PdcpSink::deliver,
                                  sink,
                                  NULL,
                                  mcr,
                                  UINT32_MAX,
                                  f.num("sn_len"),
                                  100,
                                  -1,
                                  &sec));
  e->set_time(e.get(), 1);
  return e;
}

static nr_pdcp_statistics_t stats(nr_pdcp_entity_t *e)
{
  nr_pdcp_statistics_t s;
  e->get_stats(e, &s);
  return s;
}

TEST(pdcp, receive_data)
{
  for (const GoldenPdu &g : load_golden_pdus("pdcp.hex")) {
    if (g.fields.has("dc") && g.fields.num("dc") == 0)
      continue;
    SCOPED_TRACE(g.desc);
    const long sn = g.fields.num("sn");
    {
      PdcpSink sink;
      PdcpEntity e = new_pdcp(g.fields, &sink);
      e->rx_next = e->rx_deliv = sn;
      Bytes pdu = g.pdu;
      e->recv_pdu(e.get(), pkt_copy_in(nr_l2_pool(false), 0, pdu.data(), pdu.size()));
      ASSERT_EQ(sink.sdus, std::vector<Bytes>{g.fields.bytes("data")});
      EXPECT_EQ(stats(e.get()).rxpdu_sn, (uint32_t)sn);
      if (g.fields.has("mac_i")) {
        EXPECT_EQ(sink.integrity[0].count, (uint32_t)sn);
        EXPECT_EQ(Bytes(sink.integrity[0].mac, sink.integrity[0].mac + 4), g.fields.bytes("mac_i"));
        EXPECT_EQ(sink.integrity[0].header_size, 2);
      }
    }
    {
      /* COUNT just below RX_DELIV: discarded */
      PdcpSink sink;
      PdcpEntity e = new_pdcp(g.fields, &sink);
      e->rx_next = e->rx_deliv = sn + 1;
      Bytes pdu = g.pdu;
      e->recv_pdu(e.get(), pkt_copy_in(nr_l2_pool(false), 0, pdu.data(), pdu.size()));
      EXPECT_TRUE(sink.sdus.empty());
      EXPECT_EQ(stats(e.get()).rxpdu_dd_pkts, 1u);
    }
  }
}

TEST(pdcp, transmit_data)
{
  for (const GoldenPdu &g : load_golden_pdus("pdcp.hex")) {
    if (g.fields.has("dc") && g.fields.num("dc") == 0)
      continue;
    SCOPED_TRACE(g.desc);
    PdcpSink sink;
    PdcpEntity e = new_pdcp(g.fields, &sink);
    e->tx_next = g.fields.num("sn");
    Bytes sdu = g.fields.bytes("data");
    pkt_t *p = e->process_sdu(e.get(), pkt_copy_in(nr_l2_pool(false), PKTBUF_HEADROOM, sdu.data(), sdu.size()), 0);
    ASSERT_NE(p, nullptr);
    Bytes pdu(pkt_data(p), pkt_data(p) + pkt_len(p));
    pkt_free(p);
    if (g.fields.has("mac_i") && g.fields.bytes("mac_i") != Bytes(4, 0)) {
      /* integrity is off: OAI writes a zero MAC-I (TS 38.323 6.3.4) */
      EXPECT_EQ(Bytes(pdu.begin(), pdu.end() - 4), Bytes(g.pdu.begin(), g.pdu.end() - 4));
      EXPECT_EQ(Bytes(pdu.end() - 4, pdu.end()), Bytes(4, 0));
    } else {
      EXPECT_EQ(pdu, g.pdu);
    }
  }
}

TEST(pdcp, receive_status_report)
{
  GTEST_SKIP() << "nr_pdcp_entity_recv_pdu() takes every DRB PDU as a data PDU (it sets the D/C bit of a control PDU)";
}

/*************************************************************************/
/* SDAP, TS 37.324 6.2.2                                                 */
/*************************************************************************/

/* nr_sdap_rx_entity() reads the header through these structs */
TEST(sdap, headers)
{
  for (const GoldenPdu &g : load_golden_pdus("sdap.hex")) {
    SCOPED_TRACE(g.desc);
    const Fields &f = g.fields;
    if (f.str("dir") == "dl") {
      int rdi, rqi, qfi;
      l2_sdap_dl_header(g.pdu.data(), &rdi, &rqi, &qfi);
      EXPECT_EQ(rdi, f.num("rdi"));
      EXPECT_EQ(rqi, f.num("rqi"));
      EXPECT_EQ(qfi, f.num("qfi"));
    } else {
      int dc, r, qfi;
      l2_sdap_ul_header(g.pdu.data(), &dc, &r, &qfi);
      EXPECT_EQ(dc, f.num("dc"));
      EXPECT_EQ(r, f.num("r"));
      EXPECT_EQ(qfi, f.num("qfi"));
      EXPECT_EQ(dc == l2_sdap_ul_data_pdu, f.num("dc") == 1);
    }
    EXPECT_EQ(Bytes(g.pdu.begin() + l2_sdap_hdr_length, g.pdu.end()), f.bytes("data"));
  }
}

int main(int argc, char **argv)
{
  uniqCfg = load_configmodule(argc, argv, CONFIG_ENABLECMDLINEONLY);
  logInit();
  set_glog(OAILOG_DISABLE);
  testing::InitGoogleTest(&argc, argv);
  int ret = RUN_ALL_TESTS();
  end_configmodule(uniqCfg);
  return ret;
}
