/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#ifndef NR_UE_CSI_H
#define NR_UE_CSI_H

#include <stdbool.h>
#include <stdint.h>
#include "NR_BWP-Id.h"
#include "NR_CSI-MeasConfig.h"
#include "NR_CSI-RS-ResourceMapping.h"
#include "NR_NZP-CSI-RS-Resource.h"
#include "nfapi/open-nFAPI/nfapi/public_inc/fapi_nr_ue_interface.h"

/* Return -1 for an unassociated resource, or a value above the config ID range for TRS. */
NR_CSI_ResourceConfigId_t nr_ue_find_csi_resource_config(const NR_CSI_MeasConfig_t *meas,
                                                        NR_BWP_Id_t bwp_id,
                                                        NR_NZP_CSI_RS_ResourceId_t resource_id,
                                                        bool *is_last_res);

/* Map an RRC-validated resource to the active BWP. On failure, skip scheduling and leave the output unchanged. */
bool configure_csi_resource_mapping(fapi_nr_dl_config_csirs_pdu_rel15_t *csirs_config_pdu,
                                    const NR_CSI_RS_ResourceMapping_t *resourceMapping,
                                    uint32_t bwp_size,
                                    uint32_t bwp_start);

/* Append only CSI-RS resources overlapping the decoded PDSCH grant. Return false if the grant cannot be processed. */
bool nr_ue_add_csi_for_rate_matching(fapi_nr_dl_config_dlsch_pdu_rel15_t *dlsch,
                                     const NR_CSI_RS_ResourceMapping_t *mapping,
                                     uint8_t csi_type);

bool nr_ue_add_nzp_csi_for_rate_matching(fapi_nr_dl_config_dlsch_pdu_rel15_t *dlsch,
                                         const NR_CSI_MeasConfig_t *meas,
                                         NR_BWP_Id_t bwp_id,
                                         const NR_NZP_CSI_RS_Resource_t *resource);

#endif
