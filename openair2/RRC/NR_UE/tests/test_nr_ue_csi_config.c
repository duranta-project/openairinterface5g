/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "common/utils/LOG/log.h"
#include "../verify_RRC.h"

static int check_config(const NR_CellGroupConfig_t *cg, bool expected, const char *name)
{
  if (check_cellgroup_config(cg) == expected)
    return 0;
  fprintf(stderr, "FAIL: %s should be %s\n", name, expected ? "accepted" : "rejected");
  return 1;
}

int main(void)
{
  logInit();
  uint8_t allocation[] = {0, 0x10};
  NR_NZP_CSI_RS_Resource_t nzp = {0};
  NR_CSI_RS_ResourceMapping_t *mapping = &nzp.resourceMapping;
  mapping->frequencyDomainAllocation.present = NR_CSI_RS_ResourceMapping__frequencyDomainAllocation_PR_row2;
  mapping->frequencyDomainAllocation.choice.row2 = (BIT_STRING_t){.buf = allocation, .size = sizeof(allocation), .bits_unused = 4};
  mapping->nrofPorts = NR_CSI_RS_ResourceMapping__nrofPorts_p1;
  mapping->density.present = NR_CSI_RS_ResourceMapping__density_PR_one;
  mapping->cdm_Type = NR_CSI_RS_ResourceMapping__cdm_Type_noCDM;
  NR_NZP_CSI_RS_Resource_t *nzp_list[] = {&nzp};
  struct NR_CSI_MeasConfig__nzp_CSI_RS_ResourceToAddModList resources = {.list = {.array = nzp_list, .count = 1}};
  NR_CSI_MeasConfig_t meas = {.nzp_CSI_RS_ResourceToAddModList = &resources};
  struct NR_SetupRelease_CSI_MeasConfig csi = {.present = NR_SetupRelease_CSI_MeasConfig_PR_setup, .choice.setup = &meas};
  NR_ServingCellConfig_t cell = {.csi_MeasConfig = &csi};
  NR_SpCellConfig_t sp_cell = {.spCellConfigDedicated = &cell};
  NR_CellGroupConfig_t cg = {.spCellConfig = &sp_cell};

  const struct {
    long start;
    long width;
    bool valid;
    const char *name;
  } ranges[] = {
      {0, 24, true, "minimum signalled width"},
      {0, 276, true, "maximum signalled width"},
      {272, 24, true, "last aligned start"},
      {0, 20, false, "undersized signalled width"},
      {2, 24, false, "unaligned start"},
      {0, 25, false, "unaligned width"},
      {-4, 24, false, "negative start"},
      {276, 24, false, "start beyond grid"},
      {0, 280, false, "oversized width"},
  };
  int failures = 0;
  for (size_t i = 0; i < sizeof(ranges) / sizeof(ranges[0]); i++) {
    mapping->freqBand.startingRB = ranges[i].start;
    mapping->freqBand.nrofRBs = ranges[i].width;
    failures += check_config(&cg, ranges[i].valid, ranges[i].name);
  }

  mapping->freqBand.startingRB = 0;
  mapping->freqBand.nrofRBs = 24;
  mapping->frequencyDomainAllocation.choice.row2.size = 1;
  failures += check_config(&cg, false, "short row 2 allocation");
  mapping->frequencyDomainAllocation.choice.row2.size = sizeof(allocation);
  allocation[1] = 0;
  failures += check_config(&cg, false, "empty allocation");
  allocation[1] = 0x10;
  mapping->firstOFDMSymbolInTimeDomain = 14;
  failures += check_config(&cg, false, "invalid symbol");
  mapping->firstOFDMSymbolInTimeDomain = 4;

  NR_ZP_CSI_RS_Resource_t zp = {.resourceMapping = *mapping};
  NR_ZP_CSI_RS_Resource_t *zp_list[] = {&zp};
  struct NR_PDSCH_Config__zp_CSI_RS_ResourceToAddModList zp_resources = {.list = {.array = zp_list, .count = 1}};
  NR_PDSCH_Config_t pdsch = {.zp_CSI_RS_ResourceToAddModList = &zp_resources};
  struct NR_SetupRelease_PDSCH_Config setup = {.present = NR_SetupRelease_PDSCH_Config_PR_setup, .choice.setup = &pdsch};
  NR_BWP_DownlinkDedicated_t dedicated = {.pdsch_Config = &setup};
  cell.initialDownlinkBWP = &dedicated;
  failures += check_config(&cg, true, "valid NZP and ZP resources");
  zp.resourceMapping.freqBand.nrofRBs = 25;
  failures += check_config(&cg, false, "invalid ZP resource on initial BWP");

  cell.initialDownlinkBWP = NULL;
  NR_BWP_Downlink_t bwp = {.bwp_Dedicated = &dedicated};
  NR_BWP_Downlink_t *bwps[] = {&bwp};
  struct NR_ServingCellConfig__downlinkBWP_ToAddModList additional = {.list = {.array = bwps, .count = 1}};
  cell.downlinkBWP_ToAddModList = &additional;
  failures += check_config(&cg, false, "invalid ZP resource on additional BWP");
  setup.present = NR_SetupRelease_PDSCH_Config_PR_release;
  failures += check_config(&cg, true, "PDSCH release");

  // The same six-bit allocation field encodes different numbers of frequency offsets depending on the row.
  mapping->frequencyDomainAllocation.present = NR_CSI_RS_ResourceMapping__frequencyDomainAllocation_PR_other;
  mapping->frequencyDomainAllocation.choice.other = (BIT_STRING_t){.buf = allocation, .size = 1, .bits_unused = 2};
  mapping->cdm_Type = NR_CSI_RS_ResourceMapping__cdm_Type_fd_CDM2;
  mapping->nrofPorts = NR_CSI_RS_ResourceMapping__nrofPorts_p8;
  allocation[0] = 0x04;
  failures += check_config(&cg, false, "too few offsets for eight ports");
  allocation[0] = 0x0c;
  failures += check_config(&cg, true, "row 7");
  allocation[0] = 0x3c;
  failures += check_config(&cg, true, "row 6");
  mapping->nrofPorts = NR_CSI_RS_ResourceMapping__nrofPorts_p12;
  failures += check_config(&cg, false, "too few offsets for twelve ports");
  allocation[0] = 0xfc;
  failures += check_config(&cg, true, "row 9");
  return failures != 0;
}
