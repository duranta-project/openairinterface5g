/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "fuzz_input.h"
extern "C" {
#include "common/config/config_load_configmodule.h"
#include "common/utils/LOG/log.h"
extern configmodule_interface_t *uniqCfg;
}

void l2::fuzz_init_oai()
{
  /* not the fuzzer's arguments: the configuration module would parse them */
  static char name[] = "l2_fuzz";
  static char *argv[] = {name, nullptr};
  uniqCfg = load_configmodule(1, argv, CONFIG_ENABLECMDLINEONLY);
  logInit();
  set_glog(OAILOG_DISABLE);
}
