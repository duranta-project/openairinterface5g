/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "rrc_gNB_security.h"
#include <string.h>
#include "common/utils/LOG/log.h"
#include "openair3/SECU/key_nas_deriver.h"

/* Masks for NR Encryption algorithms (NGAP/XnAP), NEA0 is always supported (not coded) */
static const uint16_t NR_ENCRYPTION_NEA1_MASK = 0x8000;
static const uint16_t NR_ENCRYPTION_NEA2_MASK = 0x4000;
static const uint16_t NR_ENCRYPTION_NEA3_MASK = 0x2000;

/* Masks for NR Integrity algorithms (NGAP/XnAP), NIA0 is always supported (not coded) */
static const uint16_t NR_INTEGRITY_NIA1_MASK = 0x8000;
static const uint16_t NR_INTEGRITY_NIA2_MASK = 0x4000;
static const uint16_t NR_INTEGRITY_NIA3_MASK = 0x2000;

NR_CipheringAlgorithm_t rrc_gNB_select_ciphering(const gNB_RRC_INST *rrc, uint16_t algorithms)
{
  int i;
  /* preset nea0 as fallback */
  int ret = 0;

  /* Select ciphering algorithm based on gNB configuration file and
   * UE's supported algorithms.
   * We take the first from the list that is supported by the UE.
   * The ordering of the list comes from the configuration file.
   */
  for (i = 0; i < rrc->security.ciphering_algorithms_count; i++) {
    int nea_mask[4] = {
      0,
      NR_ENCRYPTION_NEA1_MASK,
      NR_ENCRYPTION_NEA2_MASK,
      NR_ENCRYPTION_NEA3_MASK
    };
    if (rrc->security.ciphering_algorithms[i] == 0) {
      /* nea0 */
      break;
    }
    if (algorithms & nea_mask[rrc->security.ciphering_algorithms[i]]) {
      ret = rrc->security.ciphering_algorithms[i];
      break;
    }
  }

  LOG_D(RRC, "selecting ciphering algorithm %d\n", ret);

  return ret;
}

e_NR_IntegrityProtAlgorithm rrc_gNB_select_integrity(const gNB_RRC_INST *rrc, uint16_t algorithms)
{
  int i;
  /* preset nia0 as fallback */
  int ret = 0;

  /* Select integrity algorithm based on gNB configuration file and
   * UE's supported algorithms.
   * We take the first from the list that is supported by the UE.
   * The ordering of the list comes from the configuration file.
   */
  for (i = 0; i < rrc->security.integrity_algorithms_count; i++) {
    int nia_mask[4] = {
      0,
      NR_INTEGRITY_NIA1_MASK,
      NR_INTEGRITY_NIA2_MASK,
      NR_INTEGRITY_NIA3_MASK
    };
    if (rrc->security.integrity_algorithms[i] == 0) {
      /* nia0 */
      break;
    }
    if (algorithms & nia_mask[rrc->security.integrity_algorithms[i]]) {
      ret = rrc->security.integrity_algorithms[i];
      break;
    }
  }

  LOG_D(RRC, "selecting integrity algorithm %d\n", ret);

  return ret;
}

void rrc_gNB_derive_kgnb_star(const gNB_RRC_UE_t *UE, uint16_t pci, uint32_t ssb_arfcn, uint8_t kgnb_star[32])
{
  /* TS 33.501 §6.9.2.3: vertical derivation from an unused {NH, NCC} pair, otherwise
   * horizontal from the current KgNB. The UE does the same based on the NCC it receives */
  const bool vertical = UE->nh_ncc != UE->kgnb_ncc;
  LOG_I(NR_RRC, "UE %u: KgNB* from %s, NCC %d -> %d\n", UE->rrc_ue_id, vertical ? "NH" : "KgNB", UE->kgnb_ncc, UE->nh_ncc);
  nr_derive_key_ng_ran_star(pci, ssb_arfcn, vertical ? UE->nh : UE->kgnb, kgnb_star);
}

void rrc_gNB_update_kgnb(gNB_RRC_UE_t *UE, uint16_t pci, uint32_t ssb_arfcn)
{
  uint8_t kgnb_star[32];
  rrc_gNB_derive_kgnb_star(UE, pci, ssb_arfcn, kgnb_star);
  memcpy(UE->kgnb, kgnb_star, sizeof(UE->kgnb));
  UE->kgnb_ncc = UE->nh_ncc;
}
