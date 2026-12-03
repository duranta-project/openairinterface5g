/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "gtest/gtest.h"
extern "C" {
#include "openair2/LAYER2/nr_rlc/nr_rlc_ue_manager.h"
#include "common/utils/LOG/log.h"
#include "common/config/config_load_configmodule.h"
extern configmodule_interface_t *uniqCfg;
}

TEST(nr_rlc_ue_manager, get_ue_does_not_create)
{
  nr_rlc_ue_manager_t *m = new_nr_rlc_ue_manager(NR_RLC_OP_MODE_MONO_GNB);
  nr_rlc_manager_lock(m);
  EXPECT_EQ(nr_rlc_manager_get_ue(m, 0x1234), nullptr);
  /* a second lookup must still not find it: the first one created nothing */
  EXPECT_EQ(nr_rlc_manager_get_ue(m, 0x1234), nullptr);
  nr_rlc_manager_unlock(m);
}

TEST(nr_rlc_ue_manager, get_or_create_ue_creates_and_get_ue_returns_it)
{
  nr_rlc_ue_manager_t *m = new_nr_rlc_ue_manager(NR_RLC_OP_MODE_MONO_GNB);
  nr_rlc_manager_lock(m);
  nr_rlc_ue_t *ue = nr_rlc_manager_get_or_create_ue(m, 0x1234);
  ASSERT_NE(ue, nullptr);
  EXPECT_EQ(ue->ue_id, 0x1234);
  EXPECT_EQ(nr_rlc_manager_get_or_create_ue(m, 0x1234), ue);
  EXPECT_EQ(nr_rlc_manager_get_ue(m, 0x1234), ue);
  EXPECT_EQ(nr_rlc_manager_get_ue(m, 0x5678), nullptr);
  nr_rlc_manager_unlock(m);
}

TEST(nr_rlc_ue_manager, get_ue_after_remove)
{
  nr_rlc_ue_manager_t *m = new_nr_rlc_ue_manager(NR_RLC_OP_MODE_MONO_GNB);
  nr_rlc_manager_lock(m);
  nr_rlc_ue_t *a = nr_rlc_manager_get_or_create_ue(m, 1);
  nr_rlc_ue_t *b = nr_rlc_manager_get_or_create_ue(m, 2);
  ASSERT_NE(a, nullptr);
  ASSERT_NE(b, nullptr);
  nr_rlc_manager_remove_ue(m, 1);
  EXPECT_EQ(nr_rlc_manager_get_ue(m, 1), nullptr);
  EXPECT_EQ(nr_rlc_manager_get_ue(m, 2), b);
  nr_rlc_manager_unlock(m);
}

int main(int argc, char **argv)
{
  logInit();
  uniqCfg = load_configmodule(argc, argv, CONFIG_ENABLECMDLINEONLY);
  testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
