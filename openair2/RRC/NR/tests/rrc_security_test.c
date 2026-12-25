/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include <stdint.h>
#include <string.h>
#include "openair2/RRC/NR/rrc_gNB_security.h"
#include "openair2/RRC/NR/nr_rrc_defs.h"
#include "openair3/SECU/key_nas_deriver.h"
#include "common/utils/LOG/log.h"
#include "common/utils/assertions.h"

/* referenced by LOG */
configmodule_interface_t *uniqCfg = NULL;

static const uint16_t pci = 1;
static const uint32_t ssb_arfcn = 641280;

static void init_ue(gNB_RRC_UE_t *ue, int8_t kgnb_ncc, int8_t nh_ncc)
{
  memset(ue, 0, sizeof(*ue));
  memset(ue->kgnb, 0x11, sizeof(ue->kgnb));
  memset(ue->nh, 0x22, sizeof(ue->nh));
  ue->kgnb_ncc = kgnb_ncc;
  ue->nh_ncc = nh_ncc;
}

/* KgNB* derived from `base` for the test cell */
static void expected_kgnb_star(const uint8_t base[32], uint8_t out[32])
{
  nr_derive_key_ng_ran_star(pci, ssb_arfcn, base, out);
}

/* {NH, NCC} already used: horizontal derivation from KgNB, NCC kept */
static void test_horizontal(void)
{
  gNB_RRC_UE_t ue;
  init_ue(&ue, 3, 3);
  uint8_t exp[32], out[32];
  expected_kgnb_star(ue.kgnb, exp);
  rrc_gNB_derive_kgnb_star(&ue, pci, ssb_arfcn, out);
  AssertFatal(memcmp(out, exp, sizeof(exp)) == 0, "wrong KgNB*\n");
}

/* unused {NH, NCC}, e.g. after a Path Switch Acknowledge: vertical derivation from NH */
static void test_vertical(void)
{
  gNB_RRC_UE_t ue;
  init_ue(&ue, 0, 1);
  uint8_t exp[32], out[32];
  expected_kgnb_star(ue.nh, exp);
  rrc_gNB_derive_kgnb_star(&ue, pci, ssb_arfcn, out);
  AssertFatal(memcmp(out, exp, sizeof(exp)) == 0, "wrong KgNB*\n");
}

/* the 3-bit NCC wraps from 7 to 0: still an unused {NH, NCC}, so vertical */
static void test_vertical_ncc_wrap(void)
{
  gNB_RRC_UE_t ue;
  init_ue(&ue, 7, 0);
  uint8_t exp[32], out[32];
  expected_kgnb_star(ue.nh, exp);
  rrc_gNB_derive_kgnb_star(&ue, pci, ssb_arfcn, out);
  AssertFatal(memcmp(out, exp, sizeof(exp)) == 0, "wrong KgNB*\n");
}

/* rrc_gNB_update_kgnb() replaces UE->kgnb and associates it with nh_ncc, as used for
 * RRCReestablishment and the full-config F1 HO */
static void test_update(void)
{
  for (int vertical = 0; vertical <= 1; vertical++) {
    gNB_RRC_UE_t ue;
    init_ue(&ue, 2, vertical ? 3 : 2);
    uint8_t exp[32];
    expected_kgnb_star(vertical ? ue.nh : ue.kgnb, exp);
    rrc_gNB_update_kgnb(&ue, pci, ssb_arfcn);
    AssertFatal(ue.kgnb_ncc == ue.nh_ncc, "kgnb_ncc %d, expected %d\n", ue.kgnb_ncc, ue.nh_ncc);
    AssertFatal(memcmp(ue.kgnb, exp, sizeof(exp)) == 0, "wrong updated KgNB (vertical %d)\n", vertical);
  }
}

int main(void)
{
  logInit();
  test_horizontal();
  test_vertical();
  test_vertical_ncc_wrap();
  test_update();
  return 0;
}
