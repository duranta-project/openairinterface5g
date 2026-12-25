/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */
 
#include "verify_RRC.h"
#include "common/utils/LOG/log.h"
#include "common/utils/bits.h"
#include "common/utils/nr/nr_common.h"
#include "common/utils/oai_asn1.h"
 
static bool check_resourcesForInterference(const NR_CSI_MeasConfig_t *meas, NR_CSI_ResourceConfigId_t res_id, bool is_CSIIM)
{
  NR_CSI_ResourceConfig_t *res = NULL;
  if (meas->csi_ResourceConfigToAddModList) {
    for (int i = 0; i < meas->csi_ResourceConfigToAddModList->list.count; i++) {
      if (meas->csi_ResourceConfigToAddModList->list.array[i]->csi_ResourceConfigId == res_id)
        res = meas->csi_ResourceConfigToAddModList->list.array[i];
    }
  }
  if (!res) {
    LOG_E(NR_RRC, "No CSI-Resource matching with resourcesForInterference set in report config\n");
    return false;
  } else {
    if (is_CSIIM) {
      if (res->csi_RS_ResourceSetList.present != NR_CSI_ResourceConfig__csi_RS_ResourceSetList_PR_csi_IM_ResourceSetList) {
        LOG_E(NR_RRC, "resourcesForInterference doesn't point to CSI-IM resource\n");
        return false;
      }
    } else {
      if (res->csi_RS_ResourceSetList.present != NR_CSI_ResourceConfig__csi_RS_ResourceSetList_PR_nzp_CSI_RS_SSB
          || !res->csi_RS_ResourceSetList.choice.nzp_CSI_RS_SSB
          || !res->csi_RS_ResourceSetList.choice.nzp_CSI_RS_SSB->nzp_CSI_RS_ResourceSetList) {
        LOG_E(NR_RRC, "NZP CSI-RS resourcesForInterference doesn't point to NZP CSI-RS resource\n");
        return false;
      }
    }
  }
  return true;
}

static bool check_resourcesForChannelMeasurement(const NR_CSI_MeasConfig_t *meas,
                                                 NR_CSI_ResourceConfigId_t res_id,
                                                 struct NR_CSI_ReportConfig__reportQuantity quantity)
{
  NR_CSI_ResourceConfig_t *res = NULL;
  if (meas->csi_ResourceConfigToAddModList) {
    for (int i = 0; i < meas->csi_ResourceConfigToAddModList->list.count; i++) {
      if (meas->csi_ResourceConfigToAddModList->list.array[i]->csi_ResourceConfigId == res_id)
        res = meas->csi_ResourceConfigToAddModList->list.array[i];
    }
  }
  if (!res) {
    LOG_E(NR_RRC, "No CSI-Resource matching with resourcesForChannelMeasurement set in report config\n");
    return false;
  } else {
    if (res->csi_RS_ResourceSetList.present != NR_CSI_ResourceConfig__csi_RS_ResourceSetList_PR_nzp_CSI_RS_SSB) {
      LOG_E(NR_RRC, "resourcesForChannelMeasurement doesn't point to CSI-RS-SSB resource\n");
      return false;
    } else {
      if (!res->csi_RS_ResourceSetList.choice.nzp_CSI_RS_SSB
          || (!res->csi_RS_ResourceSetList.choice.nzp_CSI_RS_SSB->nzp_CSI_RS_ResourceSetList
              && (quantity.present != NR_CSI_ReportConfig__reportQuantity_PR_ssb_Index_RSRP
                  && quantity.present != NR_CSI_ReportConfig__reportQuantity_PR_NOTHING
                  && quantity.present != NR_CSI_ReportConfig__reportQuantity_PR_none))) {
        LOG_E(NR_RRC, "resourcesForChannelMeasurement is for CRI measurement but doesn't point to a CSI-RS resource\n");
        return false;
      }
    }
  }
  return true;
}

static int csi_allocation_count(const BIT_STRING_t *allocation, int bits)
{
  const int bytes = (bits + 7) / 8;
  if (!allocation->buf || allocation->size != bytes || allocation->bits_unused != bytes * 8 - bits)
    return 0;
  const uint32_t bitmap = BIT_STRING_to_uint16(allocation);
  return count_bits(&bitmap, 1);
}

static bool check_csi_resourceMapping_consistency(NR_CSI_RS_ResourceMapping_t resourceMapping)
{
  // TS 38.331 section 6.3.2, CSI-FrequencyOccupation: check the signalled width before MAC clips it to the active BWP.
  const long start = resourceMapping.freqBand.startingRB;
  const long width = resourceMapping.freqBand.nrofRBs;
  if (start < 0 || start >= MAX_BWP_SIZE || start % 4 != 0 || width < 24 || width > MAX_BWP_SIZE + 1 || width % 4 != 0)
    return false;
  const long *l1 = resourceMapping.firstOFDMSymbolInTimeDomain2;
  if (resourceMapping.firstOFDMSymbolInTimeDomain < 0 || resourceMapping.firstOFDMSymbolInTimeDomain >= NR_SYMBOLS_PER_SLOT
      || (l1 && (*l1 < 2 || *l1 > 12)))
    return false;

  bool valid = true;
  struct NR_CSI_RS_ResourceMapping__density *density = &resourceMapping.density;
  // TS 38.211 Table 7.4.1.5.3-1: PHY needs one set bit for each frequency offset in the selected row.
  switch (resourceMapping.frequencyDomainAllocation.present) {
    case NR_CSI_RS_ResourceMapping__frequencyDomainAllocation_PR_row1:
      if (csi_allocation_count(&resourceMapping.frequencyDomainAllocation.choice.row1, 4) != 1)
        return false;
      if (resourceMapping.nrofPorts != NR_CSI_RS_ResourceMapping__nrofPorts_p1)
        valid = false;
      else if (resourceMapping.cdm_Type != NR_CSI_RS_ResourceMapping__cdm_Type_noCDM)
        valid = false;
      else if (density->present != NR_CSI_RS_ResourceMapping__density_PR_three)
        valid = false;
      break;
    case NR_CSI_RS_ResourceMapping__frequencyDomainAllocation_PR_row2:
      if (csi_allocation_count(&resourceMapping.frequencyDomainAllocation.choice.row2, 12) != 1)
        return false;
      if (resourceMapping.nrofPorts != NR_CSI_RS_ResourceMapping__nrofPorts_p1)
        valid = false;
      else if (resourceMapping.cdm_Type != NR_CSI_RS_ResourceMapping__cdm_Type_noCDM)
        valid = false;
      else if (density->present != NR_CSI_RS_ResourceMapping__density_PR_dot5
               && density->present != NR_CSI_RS_ResourceMapping__density_PR_one)
        valid = false;
      break;
    case NR_CSI_RS_ResourceMapping__frequencyDomainAllocation_PR_row4:
      if (csi_allocation_count(&resourceMapping.frequencyDomainAllocation.choice.row4, 3) != 1)
        return false;
      if (resourceMapping.nrofPorts != NR_CSI_RS_ResourceMapping__nrofPorts_p4)
        valid = false;
      else if (resourceMapping.cdm_Type != NR_CSI_RS_ResourceMapping__cdm_Type_fd_CDM2)
        valid = false;
      else if (density->present != NR_CSI_RS_ResourceMapping__density_PR_one)
        valid = false;
      break;
    case NR_CSI_RS_ResourceMapping__frequencyDomainAllocation_PR_other: {
      const int offsets = csi_allocation_count(&resourceMapping.frequencyDomainAllocation.choice.other, 6);
      const bool cdm4 = resourceMapping.cdm_Type == NR_CSI_RS_ResourceMapping__cdm_Type_cdm4_FD2_TD2;
      switch (resourceMapping.nrofPorts) {
        case NR_CSI_RS_ResourceMapping__nrofPorts_p1:
          valid = false;  // 1 port is row 1 or 2 not other
          break;
        case NR_CSI_RS_ResourceMapping__nrofPorts_p2:
          if (offsets != 1 || resourceMapping.cdm_Type != NR_CSI_RS_ResourceMapping__cdm_Type_fd_CDM2)
            valid = false;
          else if (density->present != NR_CSI_RS_ResourceMapping__density_PR_dot5
                   && density->present != NR_CSI_RS_ResourceMapping__density_PR_one)
            valid = false;
          break;
        case NR_CSI_RS_ResourceMapping__nrofPorts_p4:
          // row 5 -> l0+1
          if (offsets != 1 || resourceMapping.firstOFDMSymbolInTimeDomain == 13)
            valid = false;
          else if (resourceMapping.cdm_Type != NR_CSI_RS_ResourceMapping__cdm_Type_fd_CDM2)
            valid = false;
          else if (density->present != NR_CSI_RS_ResourceMapping__density_PR_one)
            valid = false;
          break;
        case NR_CSI_RS_ResourceMapping__nrofPorts_p8:
          if (offsets != 2 && (cdm4 || offsets != 4))
            return false;
          // Rows 7 and 8 occupy l0 and l0+1.
          if (offsets == 2 && resourceMapping.firstOFDMSymbolInTimeDomain == 13)
            valid = false;
          if (resourceMapping.cdm_Type != NR_CSI_RS_ResourceMapping__cdm_Type_fd_CDM2 && !cdm4)
            valid = false;
          else if (density->present != NR_CSI_RS_ResourceMapping__density_PR_one)
            valid = false;
          break;
        case NR_CSI_RS_ResourceMapping__nrofPorts_p12:
          if (offsets != (cdm4 ? 3 : 6) || density->present != NR_CSI_RS_ResourceMapping__density_PR_one)
            return false;
          if (cdm4) {
            // row 10 -> l0+1
            if (resourceMapping.firstOFDMSymbolInTimeDomain == 13)
              valid = false;
          } else if (resourceMapping.cdm_Type != NR_CSI_RS_ResourceMapping__cdm_Type_fd_CDM2)
            valid = false;
          break;
        case NR_CSI_RS_ResourceMapping__nrofPorts_p16:
          // l0 + 1 in all cases
          if (offsets != 4 || resourceMapping.firstOFDMSymbolInTimeDomain == 13)
            valid = false;
          else if (resourceMapping.cdm_Type != NR_CSI_RS_ResourceMapping__cdm_Type_fd_CDM2
                   && resourceMapping.cdm_Type != NR_CSI_RS_ResourceMapping__cdm_Type_cdm4_FD2_TD2)
            valid = false;
          else if (density->present != NR_CSI_RS_ResourceMapping__density_PR_dot5
                   && density->present != NR_CSI_RS_ResourceMapping__density_PR_one)
            valid = false;
          break;
        case NR_CSI_RS_ResourceMapping__nrofPorts_p24:
        case NR_CSI_RS_ResourceMapping__nrofPorts_p32:
          if (offsets != (resourceMapping.nrofPorts == NR_CSI_RS_ResourceMapping__nrofPorts_p24 ? 3 : 4))
            return false;
          if (resourceMapping.cdm_Type == NR_CSI_RS_ResourceMapping__cdm_Type_noCDM)
            valid = false;
          else if (resourceMapping.cdm_Type == NR_CSI_RS_ResourceMapping__cdm_Type_cdm4_FD2_TD2
              || resourceMapping.cdm_Type == NR_CSI_RS_ResourceMapping__cdm_Type_fd_CDM2) {
            // row 13, 14 and 16, 17 -> l0+1 and l1 (which should be larger than l0+1
            if (resourceMapping.firstOFDMSymbolInTimeDomain == 13)
              valid = false;
            if (!resourceMapping.firstOFDMSymbolInTimeDomain2
                || *resourceMapping.firstOFDMSymbolInTimeDomain2 <= resourceMapping.firstOFDMSymbolInTimeDomain + 1)
              valid = false;
          } else {
            // row 15 and 18 -> l0+3
            if (resourceMapping.firstOFDMSymbolInTimeDomain > 10)
              valid = false;
          }
          if (valid
              && (density->present != NR_CSI_RS_ResourceMapping__density_PR_dot5
              && density->present != NR_CSI_RS_ResourceMapping__density_PR_one))
            valid = false;
          break;
        default:
          valid = false;
      }
      break;
    }
    default:
      valid = false;
  }
  return valid;
}

bool check_csi_report_consistency(const NR_CSI_MeasConfig_t *meas)
{
  if (!meas || !meas->csi_ReportConfigToAddModList)
    return true;
  for (int i = 0; i < meas->csi_ReportConfigToAddModList->list.count; i++) {
    NR_CSI_ReportConfig_t *csirep = meas->csi_ReportConfigToAddModList->list.array[i];
    if (!check_resourcesForChannelMeasurement(meas, csirep->resourcesForChannelMeasurement, csirep->reportQuantity))
      return false;
    if (csirep->csi_IM_ResourcesForInterference) {
      if (!check_resourcesForInterference(meas, *csirep->csi_IM_ResourcesForInterference, true))
        return false;
    }
    if (csirep->nzp_CSI_RS_ResourcesForInterference) {
      if (!check_resourcesForInterference(meas, *csirep->nzp_CSI_RS_ResourcesForInterference, false))
        return false;
    }
  }
  return true;
}

static bool check_csi_resource_consistency(const NR_CSI_MeasConfig_t *meas)
{
  if (!meas || !meas->nzp_CSI_RS_ResourceToAddModList)
    return true;
  for (int i = 0; i < meas->nzp_CSI_RS_ResourceToAddModList->list.count; i++) {
    NR_NZP_CSI_RS_Resource_t *res = meas->nzp_CSI_RS_ResourceToAddModList->list.array[i];
    if (!check_csi_resourceMapping_consistency(res->resourceMapping)) {
      LOG_E(NR_RRC, "Invalid NZP CSI-RS resource mapping for resource %ld\n", res->nzp_CSI_RS_ResourceId);
      return false;
    }
  }
  return true;
}

static bool check_csi_MeasConfig(struct NR_SetupRelease_CSI_MeasConfig *csi_MeasConfig)
{
  if (csi_MeasConfig->present != NR_SetupRelease_CSI_MeasConfig_PR_setup)
    return true;
  const NR_CSI_MeasConfig_t *meas = csi_MeasConfig->choice.setup;
  if (!meas)
    return false;
  if (!check_csi_resource_consistency(meas))
    return false;
  return true;
}

static bool check_dl_bwp_config(const NR_BWP_DownlinkDedicated_t *bwp)
{
  if (!bwp || !bwp->pdsch_Config || bwp->pdsch_Config->present != NR_SetupRelease_PDSCH_Config_PR_setup)
    return true;
  const NR_PDSCH_Config_t *pdsch = bwp->pdsch_Config->choice.setup;
  if (!pdsch)
    return false;
  if (!pdsch->zp_CSI_RS_ResourceToAddModList)
    return true;
  for (int i = 0; i < pdsch->zp_CSI_RS_ResourceToAddModList->list.count; i++) {
    const NR_ZP_CSI_RS_Resource_t *res = pdsch->zp_CSI_RS_ResourceToAddModList->list.array[i];
    if (!check_csi_resourceMapping_consistency(res->resourceMapping)) {
      LOG_E(NR_RRC, "Invalid ZP CSI-RS resource mapping for resource %ld\n", res->zp_CSI_RS_ResourceId);
      return false;
    }
  }
  return true;
}

static bool check_srs_config(NR_SRS_Config_t *srs_Config)
{
  if (srs_Config->srs_ResourceToAddModList) {
    for (int i = 0; i < srs_Config->srs_ResourceToAddModList->list.count; i++) {
      NR_SRS_Resource_t *res = srs_Config->srs_ResourceToAddModList->list.array[i];
      int start = NR_SYMBOLS_PER_SLOT - res->resourceMapping.startPosition - 1;
      int num = 1 << res->resourceMapping.nrofSymbols;
      if (start + num > NR_SYMBOLS_PER_SLOT) {
        LOG_E(NR_RRC, "The configured SRS resource exceeds the slot boundary\n");
        return false;
      }
    }
  }
  return true;
}

static bool check_ul_bwp_config(NR_BWP_UplinkDedicated_t *bwp_Config)
{
  if (bwp_Config->srs_Config && bwp_Config->srs_Config->choice.setup) {
    if (!check_srs_config(bwp_Config->srs_Config->choice.setup))
      return false;
  }
  return true;
}

bool check_cellgroup_config(const NR_CellGroupConfig_t *cgConfig)
{
  if (cgConfig->spCellConfig && cgConfig->spCellConfig->spCellConfigDedicated) {
    NR_ServingCellConfig_t *spCellConfigDedicated = cgConfig->spCellConfig->spCellConfigDedicated;
    if (spCellConfigDedicated->csi_MeasConfig) {
      if (!check_csi_MeasConfig(spCellConfigDedicated->csi_MeasConfig))
        return false;
    }
    if (!check_dl_bwp_config(spCellConfigDedicated->initialDownlinkBWP))
      return false;
    if (spCellConfigDedicated->downlinkBWP_ToAddModList) {
      for (int i = 0; i < spCellConfigDedicated->downlinkBWP_ToAddModList->list.count; i++) {
        const NR_BWP_Downlink_t *bwp = spCellConfigDedicated->downlinkBWP_ToAddModList->list.array[i];
        if (!check_dl_bwp_config(bwp->bwp_Dedicated))
          return false;
      }
    }
    if (spCellConfigDedicated->uplinkConfig) {
      NR_UplinkConfig_t *ul_Config = spCellConfigDedicated->uplinkConfig;
      if (ul_Config->initialUplinkBWP) {
        if (!check_ul_bwp_config(ul_Config->initialUplinkBWP))
          return false;
      }
      if (ul_Config->uplinkBWP_ToAddModList) {
        for (int i = 0; i < ul_Config->uplinkBWP_ToAddModList->list.count; i++) {
          NR_BWP_Uplink_t *ul_bwp = ul_Config->uplinkBWP_ToAddModList->list.array[i];
          if (ul_bwp->bwp_Dedicated) {
            if (!check_ul_bwp_config(ul_bwp->bwp_Dedicated))
              return false;
          }
        }
      }
    }
  }

  if (cgConfig->ext1 && cgConfig->ext1->reportUplinkTxDirectCurrent) {
    LOG_E(NR_RRC, "Reporting of UplinkTxDirectCurrent not implemented\n");
    return false;
  }
  if (cgConfig->sCellToReleaseList) {
    LOG_E(NR_RRC, "Secondary serving cell release not implemented\n");
    return false;
  }
  if (cgConfig->sCellToAddModList) {
    LOG_E(NR_RRC, "Secondary serving cell addition not implemented\n");
    return false;
  }
  return true;
}
