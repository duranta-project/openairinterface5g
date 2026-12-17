/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/* The RLC data and status paths must not create an RLC UE: DL from PDCP/RRC
 * and MAC queries can still arrive for a UE that RLC already removed. */

#include "gtest/gtest.h"
extern "C" {
#include "openair2/LAYER2/nr_rlc/nr_rlc_oai_api.h"
#include "common/utils/LOG/log.h"
#include "common/config/config_load_configmodule.h"
extern configmodule_interface_t *uniqCfg;
#include "executables/softmodem-common.h"

static softmodem_params_t softmodem_params;
softmodem_params_t *get_softmodem_params(void)
{
  return &softmodem_params;
}

bool nr_pdcp_data_ind(const protocol_ctxt_t *const, const srb_flag_t, const rb_id_t, const sdu_size_t, uint8_t *const)
{
  return true;
}
}

/* nr_rlc_update_id() only succeeds for a UE that has an RLC context */
static bool rlc_ue_exists(int ue_id)
{
  if (!nr_rlc_update_id(ue_id, ue_id + 1))
    return false;
  nr_rlc_update_id(ue_id + 1, ue_id);
  return true;
}

static void no_initial_ul_rrc(int, const uint8_t *, sdu_size_t, void *)
{
}

TEST(nr_rlc_no_ue_context, srb_sdu_is_dropped)
{
  unsigned char buf[4] = {0};
  nr_rlc_srb_recv_sdu(0x1001, 1, buf, sizeof(buf));
  EXPECT_FALSE(rlc_ue_exists(0x1001));
}

TEST(nr_rlc_no_ue_context, pdcp_sdu_is_dropped)
{
  protocol_ctxt_t ctxt = {};
  ctxt.enb_flag = 1;
  ctxt.rntiMaybeUEid = 0x1002;
  uint8_t *sdu = (uint8_t *)malloc(10);
  ASSERT_NE(sdu, nullptr);
  nr_rlc_data_req(&ctxt, SRB_FLAG_NO, 1, 0, 10, sdu); /* takes ownership of sdu */
  EXPECT_FALSE(rlc_ue_exists(0x1002));
}

TEST(nr_rlc_no_ue_context, mac_queries_see_nothing)
{
  logical_chan_id_t lcid = 4;
  mac_rlc_status_resp_t status = {};
  status.bytes_in_buffer = 1234;
  nr_mac_rlc_status_ind(0x1003, 0, 1, &lcid, &status);
  EXPECT_EQ(status.bytes_in_buffer, 0);

  char pdu[100];
  EXPECT_EQ(nr_mac_rlc_data_req(0, 0x1003, true, lcid, sizeof(pdu), pdu), 0);
  tb_size_t pdu_sizes[4];
  EXPECT_EQ(nr_mac_rlc_multi_data_req(0, 0x1003, true, lcid, sizeof(pdu), pdu, pdu_sizes, 4), 0);
  EXPECT_EQ(nr_rlc_get_available_tx_space(0x1003, lcid), -1);
  EXPECT_EQ(nr_rlc_tx_list_occupancy(0x1003, lcid), 0);
  EXPECT_FALSE(rlc_ue_exists(0x1003));
}

TEST(nr_rlc_no_ue_context, ul_pdu_is_dropped)
{
  uint8_t pdu[4] = {0};
  nr_rlc_data_ind_t data = {.ch = 1, .buf = pdu, .len = sizeof(pdu)};
  nr_mac_rlc_data_ind(0, 0x1004, true, &data, 1);
  EXPECT_FALSE(rlc_ue_exists(0x1004));
}

TEST(nr_rlc_no_ue_context, srb0_needs_a_created_ue)
{
  EXPECT_FALSE(nr_rlc_activate_srb0(0x1008, nullptr, no_initial_ul_rrc));
  EXPECT_FALSE(rlc_ue_exists(0x1008));
  nr_rlc_create_ue(0x1008);
  EXPECT_TRUE(nr_rlc_activate_srb0(0x1008, nullptr, no_initial_ul_rrc));
  nr_rlc_remove_ue(0x1008);
}

TEST(nr_rlc_no_ue_context, update_id_moves_an_existing_ue_only)
{
  nr_rlc_create_ue(0x1005);
  ASSERT_TRUE(nr_rlc_activate_srb0(0x1005, nullptr, no_initial_ul_rrc));
  EXPECT_TRUE(nr_rlc_update_id(0x1005, 0x1006));
  EXPECT_FALSE(nr_rlc_update_id(0x1005, 0x1007));
  EXPECT_TRUE(rlc_ue_exists(0x1006));
  nr_rlc_remove_ue(0x1006);
  EXPECT_FALSE(rlc_ue_exists(0x1006));
}

int main(int argc, char **argv)
{
  logInit();
  uniqCfg = load_configmodule(argc, argv, CONFIG_ENABLECMDLINEONLY);
  nr_rlc_module_init(NR_RLC_OP_MODE_MONO_GNB);
  testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
