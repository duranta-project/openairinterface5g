/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "gtest/gtest.h"
extern "C" {
#include "common/platform_types.h"
#include "openair2/LAYER2/nr_rlc/nr_rlc_entity_am.h"
#include "openair2/LAYER2/nr_rlc/nr_rlc_entity.h"
#include "common/utils/LOG/log.h"
#include "common/config/config_load_configmodule.h"
extern configmodule_interface_t *uniqCfg;
}
#include <iostream>
#include <vector>

int sdu_delivered_count = 0;
int sdu_acked_count = 0;
void deliver_sdu(void *deliver_sdu_data, nr_rlc_entity_t *entity, char *buf, int size)
{
  UNUSED(deliver_sdu_data);
  UNUSED(entity);
  sdu_delivered_count++;
  char payload[300];
  ASSERT_LE(size, sizeof(payload));
  snprintf(payload, size, "%s", buf);
  std::cout << "Delivered sdu: " << payload << std::endl;
}

void sdu_successful_delivery(void *sdu_successful_delivery_data, nr_rlc_entity_t *entity, int sdu_id)
{
  UNUSED(sdu_successful_delivery_data);
  UNUSED(entity);
  sdu_acked_count++;
  std::cout << "SDU " << sdu_id << " acked" << std::endl;
}

void max_retx_reached(void *max_retx_reached_data, nr_rlc_entity_t *entity)
{
  UNUSED(max_retx_reached_data);
  UNUSED(entity);
}

TEST(nr_rlc_am_entity, test_init)
{
  nr_rlc_entity_t *entity = new_nr_rlc_entity_am(100,
                                                 100,
                                                 deliver_sdu,
                                                 NULL,
                                                 sdu_successful_delivery,
                                                 NULL,
                                                 max_retx_reached,
                                                 NULL,
                                                 45,
                                                 35,
                                                 0,
                                                 -1,
                                                 -1,
                                                 8,
                                                 12);
  char buf[30];
  EXPECT_EQ(entity->generate_pdu(entity, buf, sizeof(buf)), 0) << "No PDCP SDU provided to RLC, expected no RLC PDUS";

  entity->delete_entity(entity);
}

TEST(nr_rlc_am_entity, test_segmentation_reassembly)
{
  nr_rlc_entity_t *tx_entity = new_nr_rlc_entity_am(100,
                                                    100,
                                                    deliver_sdu,
                                                    NULL,
                                                    sdu_successful_delivery,
                                                    NULL,
                                                    max_retx_reached,
                                                    NULL,
                                                    45,
                                                    35,
                                                    0,
                                                    -1,
                                                    -1,
                                                    8,
                                                    12);

  nr_rlc_entity_t *rx_entity = new_nr_rlc_entity_am(100,
                                                    100,
                                                    deliver_sdu,
                                                    NULL,
                                                    sdu_successful_delivery,
                                                    NULL,
                                                    max_retx_reached,
                                                    NULL,
                                                    45,
                                                    35,
                                                    0,
                                                    -1,
                                                    -1,
                                                    8,
                                                    12);
  char buf[30] = {0};
  snprintf(buf, sizeof(buf), "%s", "Message");
  EXPECT_EQ(tx_entity->generate_pdu(tx_entity, buf, sizeof(buf)), 0) << "No PDCP SDU provided to RLC, expected no RLC PDUS";

  // Higher layer IF -> deliver PDCP SDU
  tx_entity->recv_sdu(tx_entity, buf, sizeof(buf), 0);
  sdu_delivered_count = 0;
  for (auto i = 0; i < 10; i++) {
    if (sdu_delivered_count == 1) {
      break;
    }
    int size = tx_entity->generate_pdu(tx_entity, buf, 10);
    EXPECT_GT(size, 0);
    rx_entity->recv_pdu(rx_entity, buf, size);
  }
  EXPECT_EQ(sdu_delivered_count, 1);
  sdu_acked_count = 0;
  int size = rx_entity->generate_pdu(rx_entity, buf, 30);
  tx_entity->recv_pdu(tx_entity, buf, size);
  EXPECT_EQ(sdu_acked_count, 1);

  tx_entity->delete_entity(tx_entity);
  rx_entity->delete_entity(rx_entity);
}

TEST(nr_rlc_am_entity, test_ack_out_of_order)
{
  nr_rlc_entity_t *tx_entity = new_nr_rlc_entity_am(100,
                                                    100,
                                                    deliver_sdu,
                                                    NULL,
                                                    sdu_successful_delivery,
                                                    NULL,
                                                    max_retx_reached,
                                                    NULL,
                                                    5,
                                                    35,
                                                    0,
                                                    4,
                                                    -1,
                                                    8,
                                                    12);

  nr_rlc_entity_t *rx_entity = new_nr_rlc_entity_am(100,
                                                    100,
                                                    deliver_sdu,
                                                    NULL,
                                                    sdu_successful_delivery,
                                                    NULL,
                                                    max_retx_reached,
                                                    NULL,
                                                    5,
                                                    35,
                                                    0,
                                                    4,
                                                    -1,
                                                    8,
                                                    12);

  char buf[30] = {0};
  EXPECT_EQ(tx_entity->generate_pdu(tx_entity, buf, sizeof(buf)), 0) << "No PDCP SDU provided to RLC, expected no RLC PDUS";
  // Higher layer IF -> deliver PDCP SDU
  // Generate 4 PDCP SDUS
  snprintf(buf, sizeof(buf), "%s", "Message 1");
  tx_entity->recv_sdu(tx_entity, buf, sizeof(buf), 0);
  snprintf(buf, sizeof(buf), "%s", "Message 2");
  tx_entity->recv_sdu(tx_entity, buf, sizeof(buf), 1);
  snprintf(buf, sizeof(buf), "%s", "Message 3");
  tx_entity->recv_sdu(tx_entity, buf, sizeof(buf), 2);

  sdu_delivered_count = 0;
  sdu_acked_count = 0;
  char pdu_buf[40];
  uint64_t time = 0;
  for (auto i = 0; i < 3; i++) {
    int size = tx_entity->generate_pdu(tx_entity, pdu_buf, sizeof(pdu_buf));
    EXPECT_GT(size, 0);
    // Do not deliver PDU 2 to RX entity
    if (i != 1) {
      rx_entity->recv_pdu(rx_entity, pdu_buf, size);
    }
    tx_entity->set_time(tx_entity, time);
    rx_entity->set_time(rx_entity, time);
    EXPECT_EQ(((nr_rlc_entity_am_t *)tx_entity)->t_current, time);
    EXPECT_EQ(((nr_rlc_entity_am_t *)rx_entity)->t_current, time);
    time++;
  }
  EXPECT_EQ(sdu_delivered_count, 2) << "Expected 2 out of 3 SDUs delivered";

  int size = rx_entity->generate_pdu(rx_entity, pdu_buf, sizeof(pdu_buf));
  EXPECT_GT(size, 0);
  tx_entity->recv_pdu(tx_entity, pdu_buf, size);

  // Triggers t-poll-retransmit and retransmission of the lost PDU
  for (auto i = 0; i < 5; i++) {
    tx_entity->set_time(tx_entity, time);
    rx_entity->set_time(rx_entity, time);
    EXPECT_EQ(((nr_rlc_entity_am_t *)tx_entity)->t_current, time);
    EXPECT_EQ(((nr_rlc_entity_am_t *)rx_entity)->t_current, time);
    size = tx_entity->generate_pdu(tx_entity, pdu_buf, sizeof(pdu_buf));
    if (size != 0)
      rx_entity->recv_pdu(rx_entity, pdu_buf, size);
    size = rx_entity->generate_pdu(rx_entity, pdu_buf, sizeof(pdu_buf));
    if (size != 0)
      tx_entity->recv_pdu(tx_entity, pdu_buf, size);
    time++;
  }
  EXPECT_EQ(sdu_acked_count, 3);
  EXPECT_EQ(sdu_delivered_count, 3);

  tx_entity->delete_entity(tx_entity);
  rx_entity->delete_entity(rx_entity);
}

TEST(nr_rlc_am_entity, test_receiver_reassembly_timer)
{
  // Disable periodic polling and keep an SDU queued to isolate receiver-timer feedback.
  auto create_entity = []() {
    return new_nr_rlc_entity_am(100,
                                100,
                                deliver_sdu,
                                NULL,
                                sdu_successful_delivery,
                                NULL,
                                max_retx_reached,
                                NULL,
                                45,
                                35,
                                0,
                                -1,
                                -1,
                                8,
                                12);
  };
  nr_rlc_entity_t *tx_entity = create_entity();
  nr_rlc_entity_t *rx_entity = create_entity();
  tx_entity->set_time(tx_entity, 1);
  rx_entity->set_time(rx_entity, 1);
  sdu_delivered_count = 0;
  sdu_acked_count = 0;

  char message[] = "Message";
  for (int i = 0; i < 4; i++)
    tx_entity->recv_sdu(tx_entity, message, sizeof(message), i);

  char pdu_buf[40];
  for (int i = 0; i < 3; i++) {
    int size = tx_entity->generate_pdu(tx_entity, pdu_buf, sizeof(pdu_buf));
    EXPECT_GT(size, 0);
    if (size > 0 && i != 1)
      rx_entity->recv_pdu(rx_entity, pdu_buf, size);
  }
  EXPECT_EQ(sdu_delivered_count, 2);
  EXPECT_EQ(rx_entity->generate_pdu(rx_entity, pdu_buf, sizeof(pdu_buf)), 0);

  rx_entity->set_time(rx_entity, 35);
  EXPECT_EQ(rx_entity->generate_pdu(rx_entity, pdu_buf, sizeof(pdu_buf)), 0);
  rx_entity->set_time(rx_entity, 40);
  int size = rx_entity->generate_pdu(rx_entity, pdu_buf, sizeof(pdu_buf));
  EXPECT_GT(size, 0);
  if (size > 0) {
    tx_entity->recv_pdu(tx_entity, pdu_buf, size);
    size = tx_entity->generate_pdu(tx_entity, pdu_buf, sizeof(pdu_buf));
    EXPECT_GT(size, 0);
    if (size > 0)
      rx_entity->recv_pdu(rx_entity, pdu_buf, size);
  }
  EXPECT_EQ(tx_entity->stats.txpdu_retx_pkts, 1u);
  EXPECT_EQ(sdu_delivered_count, 3);

  tx_entity->delete_entity(tx_entity);
  rx_entity->delete_entity(rx_entity);
}

TEST(nr_rlc_am_entity, test_status_size_cache)
{
  nr_rlc_entity_t *entity = new_nr_rlc_entity_am(100,
                                                 100,
                                                 deliver_sdu,
                                                 NULL,
                                                 sdu_successful_delivery,
                                                 NULL,
                                                 max_retx_reached,
                                                 NULL,
                                                 5,
                                                 35,
                                                 10,
                                                 -1,
                                                 -1,
                                                 8,
                                                 12);
  // Complete SDUs with 12-bit SNs. SN 1 requests STATUS while SN 0 is missing.
  char polled_sn1[] = {static_cast<char>(0xc0), 1, 'B', '\0'};
  char sn0[] = {static_cast<char>(0x80), 0, 'A', '\0'};
  char status[16];

  entity->set_time(entity, 1);
  entity->recv_pdu(entity, polled_sn1, sizeof(polled_sn1));
  EXPECT_EQ(entity->buffer_status(entity, sizeof(status)).status_size, 3);

  // Reassembly expiry makes the missing SN reportable.
  entity->set_time(entity, 37);
  EXPECT_EQ(entity->buffer_status(entity, sizeof(status)).status_size, 5);
  EXPECT_EQ(entity->buffer_status(entity, sizeof(status)).status_size, 5);
  EXPECT_EQ(entity->buffer_status(entity, 4).status_size, 3);
  EXPECT_EQ(entity->buffer_status(entity, 2).status_size, 0);
  EXPECT_EQ(entity->buffer_status(entity, sizeof(status)).status_size, 5);

  // The NACK size depends on the configured SN width.
  int sn_field_length = 18;
  nr_rlc_entity_am_reconfigure(entity, 5, 35, 10, -1, -1, 8, &sn_field_length);
  EXPECT_EQ(entity->buffer_status(entity, sizeof(status)).status_size, 6);
  sn_field_length = 12;
  nr_rlc_entity_am_reconfigure(entity, 5, 35, 10, -1, -1, 8, &sn_field_length);
  EXPECT_EQ(entity->buffer_status(entity, sizeof(status)).status_size, 5);

  // Filling the gap invalidates the cached NACK size.
  entity->recv_pdu(entity, sn0, sizeof(sn0));
  EXPECT_EQ(entity->buffer_status(entity, sizeof(status)).status_size, 3);
  EXPECT_EQ(entity->generate_pdu(entity, status, sizeof(status)), 3);

  entity->recv_pdu(entity, polled_sn1, sizeof(polled_sn1));
  EXPECT_EQ(entity->buffer_status(entity, sizeof(status)).status_size, 0);
  entity->set_time(entity, 48);
  EXPECT_EQ(entity->buffer_status(entity, sizeof(status)).status_size, 3);

  entity->reestablishment(entity);
  EXPECT_EQ(entity->buffer_status(entity, sizeof(status)).status_size, 0);
  entity->delete_entity(entity);
}

/* SDUs delivered by the receiving entity */
struct rx_sink {
  std::vector<std::vector<char>> sdus;
};

static void record_sdu(void *data, nr_rlc_entity_t *entity, char *buf, int size)
{
  UNUSED(entity);
  ((rx_sink *)data)->sdus.emplace_back(buf, buf + size);
}

static nr_rlc_entity_t *new_rx_entity(rx_sink *sink)
{
  return new_nr_rlc_entity_am(100000,
                              100000,
                              record_sdu,
                              sink,
                              sdu_successful_delivery,
                              NULL,
                              max_retx_reached,
                              NULL,
                              45,
                              35,
                              0,
                              -1,
                              -1,
                              8,
                              12);
}

/* AMD PDU, 12-bit SN (TS 38.322 6.2.2.4); si: 0 whole SDU, 1 first, 2 last, 3 middle segment */
static std::vector<char> amd_pdu(int si, int sn, int so, const std::vector<char> &data)
{
  std::vector<char> pdu = {(char)(0x80 | si << 4 | sn >> 8), (char)(sn & 0xff)};
  if (si >= 2) {
    pdu.push_back(so >> 8);
    pdu.push_back(so & 0xff);
  }
  pdu.insert(pdu.end(), data.begin(), data.end());
  return pdu;
}

static void send(nr_rlc_entity_t *rx, std::vector<char> pdu)
{
  rx->recv_pdu(rx, pdu.data(), pdu.size());
}

static std::vector<char> sdu_of(int n, int size)
{
  std::vector<char> sdu(size);
  for (int i = 0; i < size; i++)
    sdu[i] = n * 7 + i;
  return sdu;
}

TEST(nr_rlc_am_entity, whole_sdus)
{
  rx_sink sink;
  nr_rlc_entity_t *rx = new_rx_entity(&sink);
  /* 2 twice while 1 is missing: the second one is a duplicate within the window */
  for (int sn : {0, 2, 2, 1, 3})
    send(rx, amd_pdu(0, sn, 0, sdu_of(sn, 1500)));
  EXPECT_EQ(sink.sdus, (std::vector<std::vector<char>>{sdu_of(0, 1500), sdu_of(2, 1500), sdu_of(1, 1500), sdu_of(3, 1500)}));
  EXPECT_EQ(rx->stats.rxpdu_dup_pkts, 1u);
  rx->delete_entity(rx);
}

TEST(nr_rlc_am_entity, segments_reassembled)
{
  rx_sink sink;
  nr_rlc_entity_t *rx = new_rx_entity(&sink);
  std::vector<char> sdu = sdu_of(1, 1000);
  auto part = [&](int from, int to) { return std::vector<char>(sdu.begin() + from, sdu.begin() + to); };
  send(rx, amd_pdu(2, 0, 600, part(600, 1000)));
  send(rx, amd_pdu(1, 0, 0, part(0, 300)));
  EXPECT_TRUE(sink.sdus.empty());
  send(rx, amd_pdu(3, 0, 300, part(300, 600)));
  EXPECT_EQ(sink.sdus, std::vector<std::vector<char>>{sdu});
  rx->delete_entity(rx);
}

/* a segment, then the SDU whole (retransmitted with a larger grant) */
TEST(nr_rlc_am_entity, whole_sdu_after_a_segment)
{
  std::vector<char> sdu = sdu_of(1, 1000);
  /* first segment: stays first in the list, the SDU is reassembled;
   * last segment: the whole SDU comes first and is delivered from its PDU */
  for (int si : {1, 2}) {
    rx_sink sink;
    nr_rlc_entity_t *rx = new_rx_entity(&sink);
    int so = si == 1 ? 0 : 600;
    int end = si == 1 ? 300 : 1000;
    send(rx, amd_pdu(si, 0, so, std::vector<char>(sdu.begin() + so, sdu.begin() + end)));
    EXPECT_TRUE(sink.sdus.empty());
    send(rx, amd_pdu(0, 0, 0, sdu));
    EXPECT_EQ(sink.sdus, std::vector<std::vector<char>>{sdu}) << "segment si " << si;
    /* the SN is delivered: what follows goes up at once */
    send(rx, amd_pdu(0, 1, 0, sdu_of(2, 100)));
    EXPECT_EQ(sink.sdus, (std::vector<std::vector<char>>{sdu, sdu_of(2, 100)})) << "segment si " << si;
    rx->delete_entity(rx);
  }
}

int main(int argc, char **argv)
{
  logInit();
  uniqCfg = load_configmodule(argc, argv, CONFIG_ENABLECMDLINEONLY);
  g_log->log_component[RLC].level = OAILOG_TRACE;
  testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
