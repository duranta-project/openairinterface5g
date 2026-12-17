/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include "openair2/LAYER2/NR_MAC_COMMON/nr_mac_common.h"
#include "executables/softmodem-common.h"

softmodem_params_t *get_softmodem_params(void)
{
  return NULL;
}

int main(void)
{
  // Test that period <= 0 returns false without divide-by-zero (SIGFPE)
  assert(!is_periodic_occasion(0, 0, 10, 0, 0));
  assert(!is_periodic_occasion(0, 5, 20, 0, 0));
  assert(!is_periodic_occasion(1, 0, 10, -1, 0));
  assert(!is_periodic_occasion(5, 5, 20, -5, 2));

  // Test valid periodic occasions
  assert(is_periodic_occasion(0, 0, 10, 10, 0));
  assert(is_periodic_occasion(1, 0, 10, 10, 0));
  assert(is_periodic_occasion(0, 5, 10, 10, 5));
  assert(!is_periodic_occasion(0, 4, 10, 10, 5));

  // Test csi_period_offset with NULL configurations
  int period = -1, offset = -1;
  bool res = csi_period_offset(NULL, NULL, &period, &offset);
  assert(!res);
  assert(period == 0);
  assert(offset == 0);

  assert(is_periodic_occasion(1, 7, 20, 20, 7));
  assert(!is_periodic_occasion(1, 8, 20, 20, 7));

  NR_CSI_ReportConfig_t report = {0};
  report.reportConfigType.present = NR_CSI_ReportConfig__reportConfigType_PR_aperiodic;
  period = offset = -1;
  assert(!csi_period_offset(&report, NULL, &period, &offset));
  assert(period == 0 && offset == 0);

  report.reportConfigType.present = NR_CSI_ReportConfig__reportConfigType_PR_periodic;
  period = offset = -1;
  assert(!csi_period_offset(&report, NULL, &period, &offset));
  assert(period == 0 && offset == 0);

  struct NR_CSI_ReportConfig__reportConfigType__periodic periodic = {0};
  report.reportConfigType.choice.periodic = &periodic;
  periodic.reportSlotConfig.present = NR_CSI_ReportPeriodicityAndOffset_PR_slots10;
  periodic.reportSlotConfig.choice.slots10 = 5;
  assert(csi_period_offset(&report, NULL, &period, &offset));
  assert(period == 10 && offset == 5);
  periodic.reportSlotConfig.present = NR_CSI_ReportPeriodicityAndOffset_PR_slots80;
  periodic.reportSlotConfig.choice.slots80 = 33;
  assert(csi_period_offset(&report, NULL, &period, &offset));
  assert(period == 80 && offset == 33);

  NR_CSI_ResourcePeriodicityAndOffset_t resource = {0};
  resource.present = NR_CSI_ResourcePeriodicityAndOffset_PR_slots4;
  resource.choice.slots4 = 2;
  assert(csi_period_offset(NULL, &resource, &period, &offset));
  assert(period == 4 && offset == 2);
  resource.present = NR_CSI_ResourcePeriodicityAndOffset_PR_slots20;
  resource.choice.slots20 = 15;
  assert(csi_period_offset(NULL, &resource, &period, &offset));
  assert(period == 20 && offset == 15);
  resource.present = NR_CSI_ResourcePeriodicityAndOffset_PR_slots160;
  resource.choice.slots160 = 42;
  assert(csi_period_offset(NULL, &resource, &period, &offset));
  assert(period == 160 && offset == 42);

  printf("All periodic occasion unit tests passed.\n");
  return 0;
}
