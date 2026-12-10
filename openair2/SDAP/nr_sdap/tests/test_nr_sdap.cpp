/* SPDX-License-Identifier: LicenseRef-CSSL-1.0 */

/* SDAP (TS 37.324) as the softmodems use it today: header layout, QoS flow to
 * DRB mapping, reflective mapping, the UE TUN read path (TUN replaced by a
 * SOCK_SEQPACKET socketpair) and delivery to the TUN, the gNB DL marking and
 * UL delivery to GTP-U. PDCP and GTP-U are stubs recording what SDAP hands
 * them. */

#include <arpa/inet.h>
#include <cerrno>
#include <sys/socket.h>
#include <unistd.h>
#include <vector>
#include "gtest/gtest.h"
#include "l2_hex.h"
#include "sdap_test_shim.h"
extern "C" {
#include "common/utils/LOG/log.h"
#include "common/utils/pktbuf/pktbuf.h"
}

using l2::Bytes;

struct pdcp_sdu {
  uint64_t ue_id;
  int drb_id;
  Bytes data;
};

struct gtp_sdu {
  uint64_t ue_id;
  int pdusession_id;
  int qfi;
  Bytes data;
};

static std::vector<pdcp_sdu> to_pdcp;
static std::vector<gtp_sdu> to_gtp;
bool test_pdcp_accept = true;

extern "C" void test_on_pdcp(uint64_t ue_id, int drb_id, const uint8_t *buf, int size)
{
  to_pdcp.push_back({ue_id, drb_id, Bytes(buf, buf + size)});
}

extern "C" void test_on_gtp(uint64_t ue_id, int pdusession_id, int qfi, const uint8_t *buf, int size)
{
  to_gtp.push_back({ue_id, pdusession_id, qfi, Bytes(buf, buf + size)});
}

/* IPv4 header (no checksum) to dst followed by len payload bytes */
static Bytes ipv4_packet(uint32_t dst, int len = 32)
{
  Bytes p(20 + len);
  p[0] = 0x45;
  p[2] = p.size() >> 8;
  p[3] = p.size() & 0xff;
  p[8] = 64;
  p[9] = 17;
  uint32_t src = htonl(0x0a000001);
  uint32_t dst_be = htonl(dst);
  memcpy(&p[12], &src, 4);
  memcpy(&p[16], &dst_be, 4);
  for (int i = 0; i < len; i++)
    p[20 + i] = i * 7 + 3;
  return p;
}

static Bytes prepend(uint8_t hdr, const Bytes &sdu)
{
  Bytes pdu{hdr};
  pdu.insert(pdu.end(), sdu.begin(), sdu.end());
  return pdu;
}

static const uint32_t remote = 0x0a000009; /* 10.0.0.9 */

/* TS 37.324 6.2.2.2 DL header: RDI | RQI | QFI(6) */
TEST(sdap_header, dl_encode)
{
  EXPECT_EQ(shim_dl_hdr(0x2a, true, false), 0x6a);
  EXPECT_EQ(shim_dl_hdr(5, false, true), 0x85);
  EXPECT_EQ(shim_dl_hdr(63, true, true), 0xff);
  EXPECT_EQ(shim_dl_hdr(0, false, false), 0x00);
}

TEST(sdap_header, dl_decode)
{
  uint8_t qfi;
  bool rqi, rdi;
  shim_parse_dl_hdr(0xc7, &qfi, &rqi, &rdi);
  EXPECT_EQ(qfi, 7);
  EXPECT_TRUE(rqi);
  EXPECT_TRUE(rdi);
  shim_parse_dl_hdr(0x3f, &qfi, &rqi, &rdi);
  EXPECT_EQ(qfi, 63);
  EXPECT_FALSE(rqi);
  EXPECT_FALSE(rdi);
}

/* TS 37.324 6.2.2.3 UL header: D/C | R | QFI(6) */
TEST(sdap_header, ul_encode)
{
  EXPECT_EQ(shim_ul_hdr(9, true), 0x89);
  EXPECT_EQ(shim_ul_hdr(63, true), 0xbf);
  EXPECT_EQ(shim_ul_hdr(1, false), 0x01);
}

TEST(sdap_header, ul_decode)
{
  uint8_t qfi;
  bool r, dc;
  shim_parse_ul_hdr(0xc5, &qfi, &r, &dc);
  EXPECT_EQ(qfi, 5);
  EXPECT_TRUE(r);
  EXPECT_TRUE(dc);
  shim_parse_ul_hdr(0x11, &qfi, &r, &dc);
  EXPECT_EQ(qfi, 17);
  EXPECT_FALSE(r);
  EXPECT_FALSE(dc);
}

/* TS 37.324 6.2.3 end-marker: UL header with D/C = 0 (control), R = 0 */
TEST(sdap_header, end_marker)
{
  EXPECT_EQ(shim_ctrl_pdu(17), 0x11);
  EXPECT_EQ(shim_ctrl_pdu(63), 0x3f);
}

/* one PDU session, ue_id 1, PDU session 1:
 * DRB 1: default, UL and DL headers, QFI 1
 * DRB 2: UL and DL headers, QFI 5
 * DRB 3: DL header only, QFI 2
 * DRB 4: no header, QFI 8 */
class sdap_ue : public testing::Test {
 protected:
  static constexpr uint64_t ue = 1;
  static constexpr int psi = 1;
  int tun = -1; /* SDAP side, in place of the TUN fd */
  int ip = -1; /* IP stack side */
  std::vector<pdcp_sdu> config_end_markers;

  void SetUp() override
  {
    to_pdcp.clear();
    to_gtp.clear();
    test_pdcp_accept = true;
    add(1, true, true, true, {1});
    add(2, true, true, false, {5});
    add(3, false, true, false, {2});
    add(4, false, false, false, {8});
    config_end_markers = to_pdcp;
    to_pdcp.clear();
    int sv[2];
    ASSERT_EQ(socketpair(AF_UNIX, SOCK_SEQPACKET, 0, sv), 0);
    tun = sv[0];
    ip = sv[1];
  }

  void TearDown() override
  {
    shim_delete_ue(ue);
    close(tun);
    if (ip >= 0)
      close(ip);
  }

  void add(int drb, bool hdr_ul, bool hdr_dl, bool default_drb, std::vector<uint8_t> qfis, int session = psi)
  {
    shim_drb_t d = {drb, hdr_ul, hdr_dl, default_drb, qfis.data(), (int)qfis.size()};
    shim_add_drb(false, ue, session, &d);
  }

  /* IP stack sends pkt, one pass of the TUN reader */
  bool send_ul(const Bytes &pkt)
  {
    EXPECT_EQ(write(ip, pkt.data(), pkt.size()), (ssize_t)pkt.size());
    return shim_tun_read_ul(ue, psi);
  }

  /* SDUs the SDAP entity wrote to the TUN */
  std::vector<Bytes> received()
  {
    std::vector<Bytes> out;
    uint8_t buf[20000];
    ssize_t n;
    while ((n = recv(ip, buf, sizeof(buf), MSG_DONTWAIT)) >= 0)
      out.emplace_back(buf, buf + n);
    EXPECT_EQ(errno, EAGAIN);
    return out;
  }
};

/* TS 37.324 5.3.1: a QoS flow added to a DRB with no stored rule while a
 * default DRB exists gets an end-marker on the default DRB */
TEST_F(sdap_ue, config_sends_end_markers_on_default_drb)
{
  ASSERT_EQ(config_end_markers.size(), 3u);
  const uint8_t qfis[] = {5, 2, 8};
  for (int i = 0; i < 3; i++) {
    EXPECT_EQ(config_end_markers[i].ue_id, ue);
    EXPECT_EQ(config_end_markers[i].drb_id, 1);
    EXPECT_EQ(config_end_markers[i].data, Bytes({shim_ctrl_pdu(qfis[i])}));
  }
  EXPECT_EQ(shim_rule_drb(ue, psi, 1), 1);
  EXPECT_EQ(shim_rule_drb(ue, psi, 5), 2);
  EXPECT_EQ(shim_rule_drb(ue, psi, 2), 3);
  EXPECT_EQ(shim_rule_drb(ue, psi, 8), 4);
}

TEST_F(sdap_ue, ul_default_qfi_gets_ul_header)
{
  shim_tun_bind(ue, psi, tun, 1);
  Bytes pkt = ipv4_packet(remote);
  EXPECT_TRUE(send_ul(pkt));
  ASSERT_EQ(to_pdcp.size(), 1u);
  EXPECT_EQ(to_pdcp[0].ue_id, ue);
  EXPECT_EQ(to_pdcp[0].drb_id, 1);
  EXPECT_EQ(to_pdcp[0].data, prepend(0x81, pkt));
}

/* the TUN read lands in a pool packet and the header is pushed into its
 * headroom: no copy before PDCP */
TEST_F(sdap_ue, ul_header_pushed_in_place)
{
  shim_tun_bind(ue, psi, tun, 1);
  test_pdcp_headroom = -1;
  EXPECT_TRUE(send_ul(ipv4_packet(remote)));
  ASSERT_EQ(to_pdcp.size(), 1u);
  EXPECT_FALSE(test_pdcp_borrowed);
  EXPECT_EQ(test_pdcp_headroom, PKTBUF_HEADROOM - 1);
}

TEST_F(sdap_ue, ul_mapped_qfi_selects_drb)
{
  shim_tun_bind(ue, psi, tun, 5);
  Bytes pkt = ipv4_packet(remote);
  EXPECT_TRUE(send_ul(pkt));
  ASSERT_EQ(to_pdcp.size(), 1u);
  EXPECT_EQ(to_pdcp[0].drb_id, 2);
  EXPECT_EQ(to_pdcp[0].data, prepend(0x85, pkt));
}

/* TS 37.324 5.2.1: no stored rule for the QoS flow -> default DRB, header keeps the flow's QFI */
TEST_F(sdap_ue, ul_unmapped_qfi_goes_to_default_drb)
{
  EXPECT_EQ(shim_rule_drb(ue, psi, 9), 0);
  EXPECT_EQ(shim_map_drb(ue, psi, 9), 1);
  shim_tun_bind(ue, psi, tun, 9);
  Bytes pkt = ipv4_packet(remote);
  EXPECT_TRUE(send_ul(pkt));
  ASSERT_EQ(to_pdcp.size(), 1u);
  EXPECT_EQ(to_pdcp[0].drb_id, 1);
  EXPECT_EQ(to_pdcp[0].data, prepend(0x89, pkt));
}

TEST_F(sdap_ue, ul_without_ul_header_passes_bytes_unchanged)
{
  for (int qfi : {2, 8}) {
    to_pdcp.clear();
    shim_tun_bind(ue, psi, tun, qfi);
    Bytes pkt = ipv4_packet(remote, qfi * 10);
    EXPECT_TRUE(send_ul(pkt));
    ASSERT_EQ(to_pdcp.size(), 1u);
    EXPECT_EQ(to_pdcp[0].drb_id, qfi == 2 ? 3 : 4);
    EXPECT_EQ(to_pdcp[0].data, pkt);
  }
}

TEST_F(sdap_ue, ul_no_rule_no_default_drb_drops)
{
  add(5, true, true, false, {3}, 2);
  shim_tun_bind(ue, 2, tun, 4);
  EXPECT_EQ(shim_map_drb(ue, 2, 4), -1);
  Bytes pkt = ipv4_packet(remote);
  EXPECT_EQ(write(ip, pkt.data(), pkt.size()), (ssize_t)pkt.size());
  EXPECT_TRUE(shim_tun_read_ul(ue, 2));
  EXPECT_TRUE(to_pdcp.empty());
}

TEST_F(sdap_ue, ul_packet_filter_selects_qfi)
{
  shim_tun_bind(ue, psi, tun, 1);
  shim_qos_rule_ipv4_remote(ue, psi, 1, 5, htonl(remote));
  Bytes matching = ipv4_packet(remote);
  Bytes other = ipv4_packet(remote + 1);
  EXPECT_TRUE(send_ul(matching));
  EXPECT_TRUE(send_ul(other));
  ASSERT_EQ(to_pdcp.size(), 2u);
  EXPECT_EQ(to_pdcp[0].drb_id, 2);
  EXPECT_EQ(to_pdcp[0].data, prepend(0x85, matching));
  EXPECT_EQ(to_pdcp[1].drb_id, 1);
  EXPECT_EQ(to_pdcp[1].data, prepend(0x81, other));
}

TEST_F(sdap_ue, ul_reader_keeps_reading_when_pdcp_refuses)
{
  shim_tun_bind(ue, psi, tun, 1);
  test_pdcp_accept = false;
  EXPECT_TRUE(send_ul(ipv4_packet(remote)));
  EXPECT_EQ(to_pdcp.size(), 1u);
}

TEST_F(sdap_ue, ul_reader_stops_on_eof)
{
  shim_tun_bind(ue, psi, tun, 1);
  close(ip);
  ip = -1;
  EXPECT_FALSE(shim_tun_read_ul(ue, psi));
  EXPECT_TRUE(to_pdcp.empty());
}

/* today: with a header the SDU is limited to 8999 bytes (SDAP_MAX_PDU - 1),
 * without a header there is no limit in SDAP */
TEST_F(sdap_ue, ul_sdu_size_limit)
{
  shim_tun_bind(ue, psi, tun, 1);
  Bytes largest = ipv4_packet(remote, 8999 - 20);
  Bytes too_large = ipv4_packet(remote, 9000 - 20);
  EXPECT_TRUE(send_ul(largest));
  EXPECT_TRUE(send_ul(too_large));
  ASSERT_EQ(to_pdcp.size(), 1u);
  EXPECT_EQ(to_pdcp[0].data, prepend(0x81, largest));

  to_pdcp.clear();
  shim_tun_bind(ue, psi, tun, 8);
  EXPECT_TRUE(send_ul(too_large));
  ASSERT_EQ(to_pdcp.size(), 1u);
  EXPECT_EQ(to_pdcp[0].data, too_large);
}

TEST_F(sdap_ue, dl_with_header_delivers_sdu)
{
  shim_tun_bind(ue, psi, tun, 1);
  Bytes pkt = ipv4_packet(remote, 100);
  Bytes pdu = prepend(shim_dl_hdr(1, false, false), pkt);
  shim_data_ind(false, ue, psi, 1, pdu.data(), pdu.size());
  shim_data_ind(false, ue, psi, 3, pdu.data(), pdu.size());
  EXPECT_EQ(received(), std::vector<Bytes>({pkt, pkt}));
  EXPECT_TRUE(to_pdcp.empty());
}

/* with the writer thread the TUN gets the same bytes in the same order;
 * stopping the writer writes what it holds first */
TEST_F(sdap_ue, dl_writer_thread_keeps_order)
{
  shim_tun_bind(ue, psi, tun, 1);
  shim_tun_writer(ue, psi, true);
  std::vector<Bytes> sent;
  for (int i = 0; i < 200; i++) {
    Bytes pkt = ipv4_packet(remote, 20 + i);
    sent.push_back(pkt);
    Bytes pdu = prepend(shim_dl_hdr(1, false, false), pkt);
    shim_data_ind(false, ue, psi, 1, pdu.data(), pdu.size());
  }
  shim_tun_writer(ue, psi, false);
  EXPECT_EQ(received(), sent);
}

TEST_F(sdap_ue, dl_without_header_delivers_pdu_unchanged)
{
  shim_tun_bind(ue, psi, tun, 1);
  Bytes pkt = ipv4_packet(remote, 100);
  shim_data_ind(false, ue, psi, 4, pkt.data(), pkt.size());
  EXPECT_EQ(received(), std::vector<Bytes>({pkt}));
}

TEST_F(sdap_ue, dl_without_tun_or_on_unknown_drb_drops)
{
  Bytes pdu = prepend(0x01, ipv4_packet(remote));
  shim_data_ind(false, ue, psi, 1, pdu.data(), pdu.size());
  shim_tun_bind(ue, psi, tun, 1);
  shim_data_ind(false, ue, psi, 7, pdu.data(), pdu.size());
  EXPECT_TRUE(received().empty());
}

/* TS 37.324 5.3.2: stored rule QFI 1 -> DRB 1 (UL header) differs from DRB 2
 * of the DL PDU: end-marker for QFI 1 on DRB 1, then QFI 1 -> DRB 2 */
TEST_F(sdap_ue, dl_rdi_replaces_stored_rule)
{
  shim_tun_bind(ue, psi, tun, 1);
  Bytes pkt = ipv4_packet(remote);
  Bytes pdu = prepend(shim_dl_hdr(1, false, true), pkt);
  shim_data_ind(false, ue, psi, 2, pdu.data(), pdu.size());
  EXPECT_EQ(received(), std::vector<Bytes>({pkt}));
  ASSERT_EQ(to_pdcp.size(), 1u);
  EXPECT_EQ(to_pdcp[0].drb_id, 1);
  EXPECT_EQ(to_pdcp[0].data, Bytes({shim_ctrl_pdu(1)}));
  EXPECT_EQ(shim_rule_drb(ue, psi, 1), 2);

  to_pdcp.clear();
  EXPECT_TRUE(send_ul(pkt));
  ASSERT_EQ(to_pdcp.size(), 1u);
  EXPECT_EQ(to_pdcp[0].drb_id, 2);
  EXPECT_EQ(to_pdcp[0].data, prepend(0x81, pkt));
}

TEST_F(sdap_ue, dl_rdi_same_mapping_keeps_rule)
{
  shim_tun_bind(ue, psi, tun, 1);
  Bytes pdu = prepend(shim_dl_hdr(5, false, true), ipv4_packet(remote));
  shim_data_ind(false, ue, psi, 2, pdu.data(), pdu.size());
  EXPECT_TRUE(to_pdcp.empty());
  EXPECT_EQ(shim_rule_drb(ue, psi, 5), 2);
}

/* today: a new QoS flow with a default DRB gets two end-markers on the default
 * DRB; 37.324 5.3.2 says one: the second condition needs a stored rule */
TEST_F(sdap_ue, dl_rdi_new_flow_with_default_drb)
{
  shim_tun_bind(ue, psi, tun, 1);
  Bytes pdu = prepend(shim_dl_hdr(7, false, true), ipv4_packet(remote));
  shim_data_ind(false, ue, psi, 2, pdu.data(), pdu.size());
  ASSERT_EQ(to_pdcp.size(), 2u);
  for (const auto &sdu : to_pdcp) {
    EXPECT_EQ(sdu.drb_id, 1);
    EXPECT_EQ(sdu.data, Bytes({shim_ctrl_pdu(7)}));
  }
  EXPECT_EQ(shim_rule_drb(ue, psi, 7), 2);
  EXPECT_EQ(shim_map_drb(ue, psi, 7), 2);
}

/* today: end-marker on DRB 3 of the stored rule, which has no UL header;
 * 37.324 5.3.2 sends it only if that DRB has a UL SDAP header */
TEST_F(sdap_ue, dl_rdi_stored_rule_without_ul_header)
{
  shim_tun_bind(ue, psi, tun, 1);
  Bytes pdu = prepend(shim_dl_hdr(2, false, true), ipv4_packet(remote));
  shim_data_ind(false, ue, psi, 2, pdu.data(), pdu.size());
  ASSERT_EQ(to_pdcp.size(), 1u);
  EXPECT_EQ(to_pdcp[0].drb_id, 3);
  EXPECT_EQ(to_pdcp[0].data, Bytes({shim_ctrl_pdu(2)}));
  EXPECT_EQ(shim_rule_drb(ue, psi, 2), 2);
}

/* RQI alone (RDI = 0) does not touch the QoS flow to DRB mapping (5.3.2 is
 * driven by RDI). today: RQI is only logged; 37.324 5.4 says inform NAS of the
 * RQI and QFI */
TEST_F(sdap_ue, dl_rqi_does_not_change_mapping)
{
  shim_tun_bind(ue, psi, tun, 1);
  Bytes pkt = ipv4_packet(remote);
  Bytes pdu = prepend(shim_dl_hdr(7, true, false), pkt);
  shim_data_ind(false, ue, psi, 2, pdu.data(), pdu.size());
  EXPECT_EQ(received(), std::vector<Bytes>({pkt}));
  EXPECT_TRUE(to_pdcp.empty());
  EXPECT_EQ(shim_rule_drb(ue, psi, 7), 0);
  EXPECT_EQ(shim_map_drb(ue, psi, 7), 1);
}

/* gNB, ue_id 2, PDU session 1, same DRB layout as sdap_ue */
class sdap_gnb : public testing::Test {
 protected:
  static constexpr uint64_t ue = 2;
  static constexpr int psi = 1;

  void SetUp() override
  {
    to_pdcp.clear();
    to_gtp.clear();
    test_pdcp_accept = true;
    add(1, true, true, true, {1});
    add(2, true, true, false, {5});
    add(3, false, true, false, {2});
    add(4, false, false, false, {8});
  }

  void TearDown() override
  {
    shim_delete_ue(ue);
  }

  void add(int drb, bool hdr_ul, bool hdr_dl, bool default_drb, std::vector<uint8_t> qfis, int session = psi)
  {
    shim_drb_t d = {drb, hdr_ul, hdr_dl, default_drb, qfis.data(), (int)qfis.size()};
    shim_add_drb(true, ue, session, &d);
  }

  void ind(int drb, const Bytes &pdu)
  {
    shim_data_ind(true, ue, psi, drb, pdu.data(), pdu.size());
  }
};

/* today: RDI is always 0 in the DL header (no reflective mapping requested) */
TEST_F(sdap_gnb, dl_qfi_selects_drb_and_marks_header)
{
  Bytes pkt = ipv4_packet(remote);
  EXPECT_TRUE(shim_data_req(ue, psi, pkt.data(), pkt.size(), 5, true));
  EXPECT_TRUE(shim_data_req(ue, psi, pkt.data(), pkt.size(), 1, false));
  EXPECT_TRUE(shim_data_req(ue, psi, pkt.data(), pkt.size(), 9, false));
  EXPECT_TRUE(shim_data_req(ue, psi, pkt.data(), pkt.size(), 2, false));
  EXPECT_TRUE(shim_data_req(ue, psi, pkt.data(), pkt.size(), 8, true));
  ASSERT_EQ(to_pdcp.size(), 5u);
  EXPECT_EQ(to_pdcp[0].drb_id, 2);
  EXPECT_EQ(to_pdcp[0].data, prepend(0x45, pkt));
  EXPECT_EQ(to_pdcp[1].drb_id, 1);
  EXPECT_EQ(to_pdcp[1].data, prepend(0x01, pkt));
  EXPECT_EQ(to_pdcp[2].drb_id, 1);
  EXPECT_EQ(to_pdcp[2].data, prepend(0x09, pkt));
  EXPECT_EQ(to_pdcp[3].drb_id, 3);
  EXPECT_EQ(to_pdcp[3].data, prepend(0x02, pkt));
  EXPECT_EQ(to_pdcp[4].drb_id, 4);
  EXPECT_EQ(to_pdcp[4].data, pkt);
}

/* no QFI marking (QFI 255): default DRB, header carries a QFI already mapped to it */
TEST_F(sdap_gnb, dl_without_qfi_reuses_default_drb_qfi)
{
  Bytes pkt = ipv4_packet(remote);
  EXPECT_TRUE(shim_data_req(ue, psi, pkt.data(), pkt.size(), 255, false));
  ASSERT_EQ(to_pdcp.size(), 1u);
  EXPECT_EQ(to_pdcp[0].drb_id, 1);
  EXPECT_EQ(to_pdcp[0].data, prepend(0x01, pkt));
}

TEST_F(sdap_gnb, dl_no_rule_no_default_drb_fails)
{
  add(5, true, true, false, {3}, 2);
  Bytes pkt = ipv4_packet(remote);
  EXPECT_FALSE(shim_data_req(ue, 2, pkt.data(), pkt.size(), 4, false));
  EXPECT_FALSE(shim_data_req(ue, 3, pkt.data(), pkt.size(), 3, false));
  EXPECT_TRUE(to_pdcp.empty());
}

TEST_F(sdap_gnb, dl_pdcp_refusal_is_returned)
{
  test_pdcp_accept = false;
  Bytes pkt = ipv4_packet(remote);
  EXPECT_FALSE(shim_data_req(ue, psi, pkt.data(), pkt.size(), 5, false));
  EXPECT_FALSE(shim_data_req(ue, psi, pkt.data(), pkt.size(), 8, false));
}

TEST_F(sdap_gnb, ul_header_to_gtp_with_qfi)
{
  Bytes pkt = ipv4_packet(remote);
  ind(2, prepend(0x85, pkt));
  ind(1, prepend(0x89, pkt)); /* unmapped QFI on the default DRB */
  ASSERT_EQ(to_gtp.size(), 2u);
  EXPECT_EQ(to_gtp[0].ue_id, ue);
  EXPECT_EQ(to_gtp[0].pdusession_id, psi);
  EXPECT_EQ(to_gtp[0].qfi, 5);
  EXPECT_EQ(to_gtp[0].data, pkt);
  EXPECT_EQ(to_gtp[1].qfi, 9);
  EXPECT_EQ(to_gtp[1].data, pkt);
}

TEST_F(sdap_gnb, ul_qfi_on_wrong_drb_dropped)
{
  Bytes pkt = ipv4_packet(remote);
  ind(1, prepend(0x85, pkt)); /* QFI 5 is mapped to DRB 2 */
  ind(2, prepend(0x89, pkt)); /* QFI 9 goes to the default DRB 1 */
  EXPECT_TRUE(to_gtp.empty());
}

/* DRB 3 has a DL header only: UL PDU has no header, no QFI towards GTP-U */
TEST_F(sdap_gnb, ul_without_header_to_gtp_without_qfi)
{
  Bytes pkt = ipv4_packet(remote);
  ind(3, pkt);
  ind(4, pkt);
  ASSERT_EQ(to_gtp.size(), 2u);
  for (const auto &sdu : to_gtp) {
    EXPECT_EQ(sdu.qfi, -1);
    EXPECT_EQ(sdu.data, pkt);
  }
}

/* today: an end-marker control PDU (D/C = 0) is forwarded to GTP-U as an empty
 * SDU; 37.324 6.2.3 end-marker carries no SDU, nothing is delivered upward */
TEST_F(sdap_gnb, ul_end_marker_forwarded_as_empty_sdu)
{
  ind(2, Bytes({shim_ctrl_pdu(5)}));
  ASSERT_EQ(to_gtp.size(), 1u);
  EXPECT_EQ(to_gtp[0].qfi, 5);
  EXPECT_TRUE(to_gtp[0].data.empty());
}

int main(int argc, char **argv)
{
  logInit();
  set_glog(OAILOG_DISABLE);
  shim_init();
  testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
