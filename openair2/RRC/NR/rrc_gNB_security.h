/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#ifndef RRC_GNB_SECURITY_H_
#define RRC_GNB_SECURITY_H_

#include <stdint.h>
#include "nr_rrc_defs.h"

/* Select the AS security algorithms from the gNB configuration and the UE's NR
 * encryption/integrity algorithms bitmaps, as received over NGAP or XnAP */
NR_CipheringAlgorithm_t rrc_gNB_select_ciphering(const gNB_RRC_INST *rrc, uint16_t algorithms);
e_NR_IntegrityProtAlgorithm rrc_gNB_select_integrity(const gNB_RRC_INST *rrc, uint16_t algorithms);

/* Derive the KgNB* for the cell (pci, ssb_arfcn) into kgnb_star (not UE->kgnb). The NCC to
 * send to the UE, and to associate with kgnb_star once it is in use, is UE->nh_ncc. */
void rrc_gNB_derive_kgnb_star(const gNB_RRC_UE_t *UE, uint16_t pci, uint32_t ssb_arfcn, uint8_t kgnb_star[32]);
/* Replace UE->kgnb with its KgNB* for the cell (pci, ssb_arfcn), associated with UE->nh_ncc */
void rrc_gNB_update_kgnb(gNB_RRC_UE_t *UE, uint16_t pci, uint32_t ssb_arfcn);

#endif /* RRC_GNB_SECURITY_H_ */
