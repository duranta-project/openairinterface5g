/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include <array>
#include <cstdint>
#include <cstring>
#include <type_traits>
#include "gtest/gtest.h"

extern "C" {
#include "openair2/LAYER2/NR_MAC_UE/nr_ue_csi.h"
#include "NR_CSI-MeasConfig.h"
#include "NR_CSI-ResourceConfig.h"
#include "NR_NZP-CSI-RS-ResourceSet.h"
#include "NR_asn_constant.h"
#include "common/utils/LOG/log.h"
}

namespace {

class CsiResourceMapping : public testing::Test {
 protected:
  NR_CSI_RS_ResourceMapping_t mapping = {};
  fapi_nr_dl_config_csirs_pdu_rel15_t pdu = {};
  uint8_t allocation[2] = {0, 0x10};

  void SetUp() override
  {
    mapping.frequencyDomainAllocation.present = NR_CSI_RS_ResourceMapping__frequencyDomainAllocation_PR_row2;
    mapping.frequencyDomainAllocation.choice.row2.buf = allocation;
    mapping.frequencyDomainAllocation.choice.row2.size = sizeof(allocation);
    mapping.frequencyDomainAllocation.choice.row2.bits_unused = 4;
    mapping.nrofPorts = NR_CSI_RS_ResourceMapping__nrofPorts_p1;
    mapping.firstOFDMSymbolInTimeDomain = 4;
    mapping.cdm_Type = NR_CSI_RS_ResourceMapping__cdm_Type_noCDM;
    mapping.density.present = NR_CSI_RS_ResourceMapping__density_PR_one;

    pdu.csi_type = 1;
    pdu.scramb_id = 123;
    pdu.measurement_bitmap = 1;
    pdu.power_control_offset = 8;
    pdu.power_control_offset_ss = 1;
    pdu.symb_l1 = 9;
  }
};

TEST_F(CsiResourceMapping, DerivesBandwidthWithinBwp)
{
  struct TestCase {
    const char *name;
    uint32_t bwp_start;
    uint32_t bwp_size;
    long configured_start;
    long configured_width;
    uint16_t expected_start;
    uint16_t expected_width;
  };
  const TestCase cases[] = {
      {"20 RB BWP", 0, 20, 0, 24, 0, 20},
      {"21 RB BWP", 0, 21, 0, 24, 0, 21},
      {"24 RB boundary", 0, 24, 0, 24, 0, 24},
      {"normal bandwidth", 0, 106, 4, 24, 4, 24},
      {"wide BWP clipping", 0, 50, 0, 52, 0, 50},
      {"nonzero BWP start", 24, 52, 32, 40, 32, 40},
      {"unaligned BWP start", 101, 21, 100, 24, 101, 21},
      // TS 38.214 section 5.2.2.3.1 adjusts the start before limiting the configured width.
      {"start adjustment preserves width", 100, 52, 96, 24, 100, 24},
      {"resource ends at BWP boundary", 0, 52, 28, 24, 28, 24},
      {"maximum configured width", 0, 275, 0, 276, 0, 275},
      {"one RB BWP", 0, 1, 0, 24, 0, 1},
  };

  for (const TestCase &test : cases) {
    SCOPED_TRACE(test.name);
    mapping.freqBand.startingRB = test.configured_start;
    mapping.freqBand.nrofRBs = test.configured_width;
    ASSERT_TRUE(configure_csi_resource_mapping(&pdu, &mapping, test.bwp_size, test.bwp_start));
    EXPECT_EQ(pdu.start_rb, test.expected_start);
    EXPECT_EQ(pdu.nr_of_rbs, test.expected_width);
    EXPECT_EQ(pdu.row, 2);
    EXPECT_EQ(pdu.freq_domain, 1);
    EXPECT_EQ(pdu.symb_l0, 4);
    EXPECT_EQ(pdu.symb_l1, 0);
    EXPECT_EQ(pdu.cdm_type, 0);
    EXPECT_EQ(pdu.freq_density, 2);
    EXPECT_EQ(pdu.csi_type, 1);
    EXPECT_EQ(pdu.scramb_id, 123);
    EXPECT_EQ(pdu.measurement_bitmap, 1);
    EXPECT_EQ(pdu.power_control_offset, 8);
    EXPECT_EQ(pdu.power_control_offset_ss, 1);
  }
}

TEST_F(CsiResourceMapping, RejectsInvalidRangesWithoutChangingPdu)
{
  struct TestCase {
    const char *name;
    uint32_t bwp_start;
    uint32_t bwp_size;
    long configured_start;
    long configured_width;
  };
  const TestCase cases[] = {
      {"partial narrow BWP", 0, 20, 4, 24},
      {"one RB remainder in wide BWP", 0, 25, 24, 24},
      {"resource starts at BWP end", 0, 24, 24, 24},
      {"resource starts beyond BWP end", 0, 24, 28, 24},
      {"empty BWP", 0, 0, 0, 24},
      {"oversized BWP", 0, 276, 0, 24},
      {"BWP starts beyond grid", 275, 1, 272, 24},
      {"BWP ends beyond grid", 252, 24, 252, 24},
      {"BWP start overflow", UINT32_MAX, 24, 0, 24},
      {"BWP size overflow", 4, UINT32_MAX, 4, 24},
  };

  for (const TestCase &test : cases) {
    SCOPED_TRACE(test.name);
    mapping.freqBand.startingRB = test.configured_start;
    mapping.freqBand.nrofRBs = test.configured_width;
    std::memset(&pdu, 0x5a, sizeof(pdu));
    std::array<unsigned char, sizeof(pdu)> before;
    std::memcpy(before.data(), &pdu, sizeof(pdu));
    EXPECT_FALSE(configure_csi_resource_mapping(&pdu, &mapping, test.bwp_size, test.bwp_start));
    EXPECT_EQ(std::memcmp(before.data(), &pdu, sizeof(pdu)), 0);
  }
}

TEST_F(CsiResourceMapping, SupportsClippedNarrowBwpRateMatching)
{
  mapping.freqBand.startingRB = 0;
  mapping.freqBand.nrofRBs = 24;

  for (const uint16_t bwp_size : {1, 20, 21, 24}) {
    SCOPED_TRACE(bwp_size);
    fapi_nr_dl_config_dlsch_pdu_rel15_t dlsch = {};
    dlsch.BWPSize = bwp_size;
    dlsch.resource_alloc = 1;
    dlsch.number_rbs = bwp_size;
    dlsch.start_symbol = 4;
    dlsch.number_symbols = 2;
    ASSERT_TRUE(nr_ue_add_csi_for_rate_matching(&dlsch, &mapping, 1));
    ASSERT_EQ(dlsch.numCsiRsForRateMatching, 1);
    EXPECT_EQ(dlsch.csiRsForRateMatching[0].nr_of_rbs, bwp_size);
  }
}

class CsiRateMatching : public CsiResourceMapping {
 protected:
  fapi_nr_dl_config_dlsch_pdu_rel15_t dlsch = {};

  void SetUp() override
  {
    CsiResourceMapping::SetUp();
    mapping.freqBand.startingRB = 12;
    mapping.freqBand.nrofRBs = 24;
    dlsch.BWPStart = 12;
    dlsch.BWPSize = 52;
    dlsch.SubcarrierSpacing = 1;
    dlsch.resource_alloc = 1;
    dlsch.number_rbs = 8;
    dlsch.start_symbol = 4;
    dlsch.number_symbols = 2;
  }
};

class NzpRateMatching : public CsiRateMatching {
 protected:
  NR_CSI_MeasConfig_t meas = {};
  NR_NZP_CSI_RS_Resource_t resources[2] = {};
  NR_NZP_CSI_RS_ResourceSet_t sets[2] = {};
  NR_CSI_ResourceConfig_t configs[2] = {};
  std::remove_pointer_t<decltype(meas.csi_ResourceConfigToAddModList)> config_list = {};
  std::remove_pointer_t<decltype(meas.nzp_CSI_RS_ResourceSetToAddModList)> set_list = {};
  std::remove_pointer_t<decltype(configs[0].csi_RS_ResourceSetList.choice.nzp_CSI_RS_SSB)> nzp[2] = {};
  std::remove_pointer_t<decltype(nzp[0].nzp_CSI_RS_ResourceSetList)> set_ids[2] = {};
  NR_CSI_ResourceConfig_t *config_ptrs[2] = {&configs[0], &configs[1]};
  NR_NZP_CSI_RS_ResourceSet_t *set_ptrs[2] = {&sets[0], &sets[1]};
  NR_NZP_CSI_RS_ResourceSetId_t *set_id[2] = {};
  NR_NZP_CSI_RS_ResourceId_t *resource_id[2] = {};

  void SetUp() override
  {
    CsiRateMatching::SetUp();
    dlsch.BWPSize = 20;
    meas.csi_ResourceConfigToAddModList = &config_list;
    config_list.list.array = config_ptrs;
    config_list.list.count = 2;
    meas.nzp_CSI_RS_ResourceSetToAddModList = &set_list;
    set_list.list.array = set_ptrs;
    set_list.list.count = 2;
    for (int i = 0; i < 2; ++i) {
      resources[i].resourceMapping = mapping;
      resources[i].nzp_CSI_RS_ResourceId = 10 + i;
      resource_id[i] = &resources[i].nzp_CSI_RS_ResourceId;
      sets[i].nzp_CSI_ResourceSetId = 4 + i;
      sets[i].nzp_CSI_RS_Resources.list.array = &resource_id[i];
      sets[i].nzp_CSI_RS_Resources.list.count = 1;
      set_id[i] = &sets[i].nzp_CSI_ResourceSetId;
      set_ids[i].list.array = &set_id[i];
      set_ids[i].list.count = 1;
      nzp[i].nzp_CSI_RS_ResourceSetList = &set_ids[i];
      configs[i].csi_RS_ResourceSetList.present = NR_CSI_ResourceConfig__csi_RS_ResourceSetList_PR_nzp_CSI_RS_SSB;
      configs[i].csi_RS_ResourceSetList.choice.nzp_CSI_RS_SSB = &nzp[i];
      configs[i].csi_ResourceConfigId = i;
      configs[i].bwp_Id = i + 1;
    }
  }
};

TEST_F(NzpRateMatching, SkipsInactiveBwpBeforeMapping)
{
  resources[1].resourceMapping.freqBand.startingRB = 48;
  ASSERT_TRUE(nr_ue_add_nzp_csi_for_rate_matching(&dlsch, &meas, 1, &resources[1]));
  EXPECT_EQ(dlsch.numCsiRsForRateMatching, 0);
  ASSERT_TRUE(nr_ue_add_nzp_csi_for_rate_matching(&dlsch, &meas, 1, &resources[0]));
  EXPECT_EQ(dlsch.numCsiRsForRateMatching, 1);
}

TEST_F(NzpRateMatching, SelectsByBwpIdEvenWithIdenticalFrequencies)
{
  for (int i = 0; i < 2; ++i) {
    dlsch.numCsiRsForRateMatching = 0;
    ASSERT_TRUE(nr_ue_add_nzp_csi_for_rate_matching(&dlsch, &meas, i + 1, &resources[1 - i]));
    EXPECT_EQ(dlsch.numCsiRsForRateMatching, 0);
    ASSERT_TRUE(nr_ue_add_nzp_csi_for_rate_matching(&dlsch, &meas, i + 1, &resources[i]));
    EXPECT_EQ(dlsch.numCsiRsForRateMatching, 1);
  }
}

TEST_F(NzpRateMatching, StillRejectsUnsupportedActiveOverlap)
{
  dlsch.BWPSize = 52;
  EXPECT_FALSE(nr_ue_add_nzp_csi_for_rate_matching(&dlsch, &meas, 1, &resources[0]));
  EXPECT_EQ(dlsch.numCsiRsForRateMatching, 0);
}

TEST_F(NzpRateMatching, PreservesTrackingSetAndLastResource)
{
  long trs = NR_NZP_CSI_RS_ResourceSet__trs_Info_true;
  sets[0].trs_Info = &trs;
  sets[0].nzp_CSI_RS_Resources.list.count = 2;
  bool last = true;
  for (int i = 0; i < 2; ++i) {
    EXPECT_EQ(nr_ue_find_csi_resource_config(&meas, 1, resources[i].nzp_CSI_RS_ResourceId, &last),
              NR_maxNrofCSI_ResourceConfigurations + 1);
    EXPECT_EQ(last, i == 1);
    ASSERT_TRUE(nr_ue_add_nzp_csi_for_rate_matching(&dlsch, &meas, 1, &resources[i]));
  }
  EXPECT_EQ(dlsch.numCsiRsForRateMatching, 2);
}

TEST_F(CsiRateMatching, ChecksScheduledPdschOverlap)
{
  struct TestCase {
    const char *name;
    int csi_start;
    int start_rb;
    int start_symbol;
    bool accepted;
  };
  const TestCase cases[] = {
      {"after CSI-RS in frequency", 12, 24, 4, true},
      {"before CSI-RS in frequency", 20, 0, 4, true},
      {"after CSI-RS in time", 12, 0, 5, true},
      {"before CSI-RS in time", 12, 0, 2, true},
      {"overlap on first RB", 20, 1, 4, false},
      {"overlap on last RB and symbol", 12, 23, 3, false},
      {"PDSCH inside partial CSI-RS", 12, 0, 4, false},
  };
  for (const auto &test : cases) {
    SCOPED_TRACE(test.name);
    mapping.freqBand.startingRB = test.csi_start;
    dlsch.start_rb = test.start_rb;
    dlsch.start_symbol = test.start_symbol;
    EXPECT_EQ(nr_ue_add_csi_for_rate_matching(&dlsch, &mapping, 1), test.accepted);
    EXPECT_EQ(dlsch.numCsiRsForRateMatching, 0);
  }
}

TEST_F(CsiRateMatching, ChecksAllocatedRbsInBitmap)
{
  dlsch.resource_alloc = 0;
  mapping.freqBand.startingRB = 28;
  // CSI-RS occupies BWP-relative RBs [16, 40). The scheduled RB groups straddle this gap.
  dlsch.rb_bitmap[1] = 0xf0;
  dlsch.rb_bitmap[5] = 0x0f;
  EXPECT_TRUE(nr_ue_add_csi_for_rate_matching(&dlsch, &mapping, 2));
  dlsch.rb_bitmap[4] = 0xf0;
  EXPECT_FALSE(nr_ue_add_csi_for_rate_matching(&dlsch, &mapping, 2));
  EXPECT_EQ(dlsch.numCsiRsForRateMatching, 0);
}

TEST_F(CsiRateMatching, UsesCommonRbParityForHalfDensity)
{
  dlsch.BWPStart = 13;
  dlsch.number_rbs = 1;
  mapping.density.present = NR_CSI_RS_ResourceMapping__density_PR_dot5;
  mapping.density.choice.dot5 = NR_CSI_RS_ResourceMapping__density__dot5_evenPRBs;
  EXPECT_TRUE(nr_ue_add_csi_for_rate_matching(&dlsch, &mapping, 1));
  dlsch.start_rb = 1;
  EXPECT_FALSE(nr_ue_add_csi_for_rate_matching(&dlsch, &mapping, 1));
  mapping.density.choice.dot5 = NR_CSI_RS_ResourceMapping__density__dot5_oddPRBs;
  EXPECT_TRUE(nr_ue_add_csi_for_rate_matching(&dlsch, &mapping, 1));
  EXPECT_EQ(dlsch.numCsiRsForRateMatching, 0);
}

TEST_F(CsiRateMatching, ChecksAllSymbolsOfMultiportResources)
{
  mapping.nrofPorts = NR_CSI_RS_ResourceMapping__nrofPorts_p24;
  mapping.frequencyDomainAllocation.present = NR_CSI_RS_ResourceMapping__frequencyDomainAllocation_PR_other;
  auto &other = mapping.frequencyDomainAllocation.choice.other;
  allocation[0] = 0x1c;
  other.buf = allocation;
  other.size = 1;
  other.bits_unused = 2;
  mapping.cdm_Type = NR_CSI_RS_ResourceMapping__cdm_Type_fd_CDM2;
  long l1 = 9;
  mapping.firstOFDMSymbolInTimeDomain2 = &l1;
  // Row 13 uses symbols 4, 5, 9 and 10.
  dlsch.start_symbol = 6;
  EXPECT_TRUE(nr_ue_add_csi_for_rate_matching(&dlsch, &mapping, 1));
  dlsch.start_symbol = 10;
  EXPECT_FALSE(nr_ue_add_csi_for_rate_matching(&dlsch, &mapping, 1));
  // Row 15 uses four consecutive symbols starting at symbol 4.
  mapping.firstOFDMSymbolInTimeDomain2 = nullptr;
  mapping.cdm_Type = NR_CSI_RS_ResourceMapping__cdm_Type_cdm8_FD2_TD4;
  dlsch.start_symbol = 7;
  EXPECT_FALSE(nr_ue_add_csi_for_rate_matching(&dlsch, &mapping, 1));
  dlsch.start_symbol = 8;
  EXPECT_TRUE(nr_ue_add_csi_for_rate_matching(&dlsch, &mapping, 1));
  EXPECT_EQ(dlsch.numCsiRsForRateMatching, 0);
}

TEST_F(CsiRateMatching, DoesNotInferPhysicalRbsFromInterleavedVrbs)
{
  dlsch.vrb_to_prb_mapping = vrb_to_prb_mapping_interleaved;
  dlsch.start_rb = 24;
  EXPECT_FALSE(nr_ue_add_csi_for_rate_matching(&dlsch, &mapping, 1));
  dlsch.start_symbol = 5;
  EXPECT_TRUE(nr_ue_add_csi_for_rate_matching(&dlsch, &mapping, 1));
  EXPECT_EQ(dlsch.numCsiRsForRateMatching, 0);
}

TEST_F(CsiRateMatching, OnlyOverlappingResourcesConsumeCapacity)
{
  dlsch.start_rb = 24;
  for (int i = 0; i < NFAPI_MAX_NUM_CSI_RATEMATCH; i++) {
    mapping.freqBand.nrofRBs = 24;
    ASSERT_TRUE(nr_ue_add_csi_for_rate_matching(&dlsch, &mapping, 1));
    ASSERT_EQ(dlsch.numCsiRsForRateMatching, i);
    mapping.freqBand.nrofRBs = 52;
    const int type = 1 + i % 2;
    ASSERT_TRUE(nr_ue_add_csi_for_rate_matching(&dlsch, &mapping, type));
    ASSERT_EQ(dlsch.numCsiRsForRateMatching, i + 1);
    EXPECT_EQ(dlsch.csiRsForRateMatching[i].csi_type, type);
    EXPECT_EQ(dlsch.csiRsForRateMatching[i].subcarrier_spacing, dlsch.SubcarrierSpacing);
  }
  dlsch.start_symbol = 5;
  EXPECT_TRUE(nr_ue_add_csi_for_rate_matching(&dlsch, &mapping, 1));
  dlsch.start_symbol = 4;
  EXPECT_FALSE(nr_ue_add_csi_for_rate_matching(&dlsch, &mapping, 1));
  EXPECT_EQ(dlsch.numCsiRsForRateMatching, NFAPI_MAX_NUM_CSI_RATEMATCH);
}

} // namespace

int main(int argc, char **argv)
{
  logInit();
  testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
