/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/* Unit tests of the F1-U DU DDDS policy (TS 38.425 clauses 5.4.1.1 and 5.4.2.1) */

#include "gtest/gtest.h"
extern "C" {
#include "openair2/NRUP/nr_up_du_ddds.h"
#include "common/utils/LOG/log.h"
}

static const ue_id_t UE = 0x4601;
static const rb_id_t DRB = 1;

/* the policy takes monotonic wall time in us */
static constexpr uint64_t MS(uint64_t ms)
{
  return ms * 1000;
}

class nr_up_du_ddds_test : public ::testing::Test {
 protected:
  void SetUp() override
  {
    nr_up_du_ddds_add_drb(UE, DRB, 18, true);
  }
  void TearDown() override
  {
    nr_up_du_ddds_release_ue(UE);
  }
  /* send the initial report at t=0 so that later checks start from a reported state */
  void initial(uint32_t dbs = 1000)
  {
    nr_up_du_ddds_report_t r;
    ASSERT_TRUE(nr_up_du_ddds_due(UE, DRB, dbs, true, MS(0), &r));
  }
  void tx(int sn)
  {
    nr_up_du_ddds_sdu_transmitted(UE, DRB, sn);
  }
  void delivered(int sn)
  {
    nr_up_du_ddds_sdu_delivered(UE, DRB, sn);
  }
};

/* TS 38.323 clause 6.2.2: DL PDCP Data PDU header with 12-bit and 18-bit SN */
TEST_F(nr_up_du_ddds_test, pdcp_sn_parsing)
{
  uint32_t sn = 0;
  const uint8_t pdu18[] = {0x82, 0x34, 0x56, 0x00};
  EXPECT_TRUE(nr_up_du_ddds_pdcp_sn(UE, DRB, pdu18, sizeof(pdu18), &sn));
  EXPECT_EQ(sn, 0x23456u);
  const uint8_t control[] = {0x02, 0x34, 0x56};
  EXPECT_FALSE(nr_up_du_ddds_pdcp_sn(UE, DRB, control, sizeof(control), &sn));
  EXPECT_FALSE(nr_up_du_ddds_pdcp_sn(UE, DRB, pdu18, 2, &sn));

  nr_up_du_ddds_add_drb(UE, 2, 12, true);
  const uint8_t pdu12[] = {0x8a, 0xbc, 0x00};
  EXPECT_TRUE(nr_up_du_ddds_pdcp_sn(UE, 2, pdu12, sizeof(pdu12), &sn));
  EXPECT_EQ(sn, 0xabcu);

  nr_up_du_ddds_add_drb(UE, 3, 0, true);
  EXPECT_FALSE(nr_up_du_ddds_pdcp_sn(UE, 3, pdu18, sizeof(pdu18), &sn)) << "unknown SN length";
  EXPECT_FALSE(nr_up_du_ddds_pdcp_sn(UE, 9, pdu18, sizeof(pdu18), &sn)) << "unknown DRB";
}

/* TS 38.425 clause 5.4.2.1: initial report; the SN fields are not provided before any PDU */
TEST_F(nr_up_du_ddds_test, initial_report_without_sn)
{
  nr_up_du_ddds_report_t r;
  ASSERT_TRUE(nr_up_du_ddds_due(UE, DRB, 5000, true, MS(0), &r));
  EXPECT_EQ(r.desired_buffer_size, 5000u);
  EXPECT_FALSE(r.highest_transmitted_present);
  EXPECT_FALSE(r.highest_delivered_present);
}

TEST_F(nr_up_du_ddds_test, first_report_is_sent_without_force)
{
  nr_up_du_ddds_report_t r;
  EXPECT_TRUE(nr_up_du_ddds_due(UE, DRB, 5000, false, MS(0), &r));
  EXPECT_FALSE(nr_up_du_ddds_due(UE, DRB, 5000, false, MS(1), &r));
}

TEST_F(nr_up_du_ddds_test, unknown_drb_is_never_due)
{
  nr_up_du_ddds_report_t r;
  EXPECT_FALSE(nr_up_du_ddds_due(UE, 7, 5000, true, MS(0), &r));
}

/* TS 38.425 clause 5.4.2.1 a): highest SN delivered in sequence, among the PDUs received */
TEST_F(nr_up_du_ddds_test, delivered_in_sequence)
{
  initial();
  tx(1);
  tx(2);
  tx(3);
  delivered(2);
  nr_up_du_ddds_report_t r;
  ASSERT_TRUE(nr_up_du_ddds_due(UE, DRB, 1000, true, MS(1), &r));
  EXPECT_TRUE(r.highest_transmitted_present);
  EXPECT_EQ(r.highest_transmitted_sn, 3u);
  EXPECT_FALSE(r.highest_delivered_present) << "SN 1 is not delivered yet";

  delivered(1);
  ASSERT_TRUE(nr_up_du_ddds_due(UE, DRB, 1000, true, MS(2), &r));
  EXPECT_TRUE(r.highest_delivered_present);
  EXPECT_EQ(r.highest_delivered_sn, 2u);

  delivered(3);
  ASSERT_TRUE(nr_up_du_ddds_due(UE, DRB, 1000, true, MS(3), &r));
  EXPECT_EQ(r.highest_delivered_sn, 3u);
}

/* A PDCP SN that never reached the DU (CU discard) does not block in-sequence delivery */
TEST_F(nr_up_du_ddds_test, sn_gap_does_not_block)
{
  initial();
  tx(5);
  tx(7);
  delivered(7);
  delivered(5);
  nr_up_du_ddds_report_t r;
  ASSERT_TRUE(nr_up_du_ddds_due(UE, DRB, 1000, true, MS(1), &r));
  EXPECT_EQ(r.highest_delivered_sn, 7u);
}

TEST_F(nr_up_du_ddds_test, sn_wraps_12_bit)
{
  nr_up_du_ddds_add_drb(UE, 2, 12, true);
  nr_up_du_ddds_report_t r;
  ASSERT_TRUE(nr_up_du_ddds_due(UE, 2, 1000, true, MS(0), &r));
  nr_up_du_ddds_sdu_transmitted(UE, 2, 4095);
  nr_up_du_ddds_sdu_transmitted(UE, 2, 4096); // RLC SDU id 4096 is PDCP SN 0
  nr_up_du_ddds_sdu_delivered(UE, 2, 4095);
  nr_up_du_ddds_sdu_delivered(UE, 2, 0);
  ASSERT_TRUE(nr_up_du_ddds_due(UE, 2, 1000, true, MS(1), &r));
  EXPECT_EQ(r.highest_transmitted_sn, 0u);
  EXPECT_EQ(r.highest_delivered_sn, 0u);
}

/* RLC UM: only the highest transmitted SN (TS 38.425 clause 5.4.2.1 g)) */
TEST_F(nr_up_du_ddds_test, um_reports_transmitted_only)
{
  nr_up_du_ddds_add_drb(UE, 2, 18, false);
  nr_up_du_ddds_report_t r;
  ASSERT_TRUE(nr_up_du_ddds_due(UE, 2, 1000, true, MS(0), &r));
  nr_up_du_ddds_sdu_transmitted(UE, 2, 10);
  nr_up_du_ddds_sdu_delivered(UE, 2, 10);
  ASSERT_TRUE(nr_up_du_ddds_due(UE, 2, 1000, true, MS(1), &r));
  EXPECT_TRUE(r.highest_transmitted_present);
  EXPECT_EQ(r.highest_transmitted_sn, 10u);
  EXPECT_FALSE(r.highest_delivered_present);
}

TEST_F(nr_up_du_ddds_test, unknown_sdu_id_is_ignored)
{
  initial();
  tx(-1);
  nr_up_du_ddds_report_t r;
  ASSERT_TRUE(nr_up_du_ddds_due(UE, DRB, 1000, true, MS(1), &r));
  EXPECT_FALSE(r.highest_transmitted_present);
}

/* Autonomous trigger: a changed value is reported at most every 5 ms */
TEST_F(nr_up_du_ddds_test, change_reported_after_min_interval)
{
  initial(1000);
  nr_up_du_ddds_report_t r;
  EXPECT_FALSE(nr_up_du_ddds_due(UE, DRB, 2000, false, MS(4), &r));
  EXPECT_TRUE(nr_up_du_ddds_due(UE, DRB, 2000, false, MS(5), &r));
  EXPECT_EQ(r.desired_buffer_size, 2000u);
  tx(1);
  EXPECT_FALSE(nr_up_du_ddds_due(UE, DRB, 2000, false, MS(9), &r));
  EXPECT_TRUE(nr_up_du_ddds_due(UE, DRB, 2000, false, MS(10), &r));
}

/* The 5 ms minimum holds in wall time: a change 4.999 ms after the last report waits */
TEST_F(nr_up_du_ddds_test, min_interval_in_wall_time)
{
  initial(1000);
  nr_up_du_ddds_report_t r;
  EXPECT_FALSE(nr_up_du_ddds_due(UE, DRB, 2000, false, MS(5) - 1, &r));
  EXPECT_TRUE(nr_up_du_ddds_due(UE, DRB, 2000, false, MS(5), &r));
  tx(1);
  EXPECT_FALSE(nr_up_du_ddds_due(UE, DRB, 2000, false, MS(10) - 1, &r));
  EXPECT_TRUE(nr_up_du_ddds_due(UE, DRB, 2000, false, MS(10), &r));
}

/* Autonomous trigger: with no change, a report is forced every 40 ms */
TEST_F(nr_up_du_ddds_test, forced_report_without_change)
{
  initial(1000);
  nr_up_du_ddds_report_t r;
  EXPECT_FALSE(nr_up_du_ddds_due(UE, DRB, 1000, false, MS(39), &r));
  EXPECT_TRUE(nr_up_du_ddds_due(UE, DRB, 1000, false, MS(40), &r));
  EXPECT_FALSE(nr_up_du_ddds_due(UE, DRB, 1000, false, MS(79), &r));
  EXPECT_TRUE(nr_up_du_ddds_due(UE, DRB, 1000, false, MS(80), &r));
}

/* TS 38.425 clause 5.4.2.1: DBS 0 means stop, so a change to or from 0 is reported at once */
TEST_F(nr_up_du_ddds_test, zero_dbs_edge_is_immediate)
{
  initial(1000);
  nr_up_du_ddds_report_t r;
  EXPECT_TRUE(nr_up_du_ddds_due(UE, DRB, 0, false, MS(1), &r));
  EXPECT_EQ(r.desired_buffer_size, 0u);
  EXPECT_FALSE(nr_up_du_ddds_due(UE, DRB, 0, false, MS(2), &r));
  EXPECT_TRUE(nr_up_du_ddds_due(UE, DRB, 500, false, MS(3), &r));
}

/* TS 38.425 clause 5.4.1.1: Report Polling gives a report at once */
TEST_F(nr_up_du_ddds_test, report_polling_is_immediate)
{
  initial(1000);
  nr_up_du_ddds_report_t r;
  EXPECT_TRUE(nr_up_du_ddds_due(UE, DRB, 1000, true, MS(1), &r));
}

/* TS 38.425 clause 5.4.1.1: report when the DL report NR PDCP PDU SN is delivered in sequence */
TEST_F(nr_up_du_ddds_test, report_delivered_sn)
{
  initial(1000);
  nr_up_du_ddds_report_delivered_request(UE, DRB, 3);
  tx(1);
  tx(2);
  tx(3);
  delivered(1);
  delivered(3);
  nr_up_du_ddds_report_t r;
  EXPECT_FALSE(nr_up_du_ddds_due(UE, DRB, 1000, false, MS(1), &r)) << "SN 2 missing, SN 3 not in sequence";
  delivered(2);
  ASSERT_TRUE(nr_up_du_ddds_due(UE, DRB, 1000, false, MS(2), &r));
  EXPECT_EQ(r.highest_delivered_sn, 3u);
  EXPECT_FALSE(nr_up_du_ddds_due(UE, DRB, 1000, false, MS(3), &r)) << "request served once";
}

TEST_F(nr_up_du_ddds_test, release_and_update_ue_id)
{
  ue_id_t ues[4];
  rb_id_t drbs[4];
  EXPECT_EQ(nr_up_du_ddds_list_drbs(ues, drbs, 4), 1);
  nr_up_du_ddds_update_ue_id(UE, UE + 1);
  ASSERT_EQ(nr_up_du_ddds_list_drbs(ues, drbs, 4), 1);
  EXPECT_EQ(ues[0], UE + 1);
  nr_up_du_ddds_release_drb(UE + 1, DRB);
  EXPECT_EQ(nr_up_du_ddds_list_drbs(ues, drbs, 4), 0);
}

int main(int argc, char **argv)
{
  logInit();
  testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
