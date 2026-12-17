/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "du_fhi_config.h"
#include "du_fhi_core.h"
#include "xran_pkt_api.h" // XRAN_NUM_RU_PORT_IDS
#include <sched.h>
#include <string.h>
#include "assertions.h"
#include "common/config/config_userapi.h"
#include "common/utils/utils.h"
#include "common/utils/LOG/log.h"

#define CONFIG_SECTION_FHI_NATIVE "fhi_72_native"

#define CONFIG_STRING_DPDK_DEVICES "dpdk_devices"
#define CONFIG_STRING_WORKER_CORE "worker_core"
#define CONFIG_STRING_EXTRA_EAL_ARGS "extra_eal_args"
#define CONFIG_STRING_RU_ADDR "ru_addr"
#define CONFIG_STRING_MTU "mtu"
#define CONFIG_STRING_COMP_TYPE "comp_type"
#define CONFIG_STRING_COMP_HDR_TYPE "comp_hdr_type"
#define CONFIG_STRING_IQ_WIDTH "iq_width"
#define CONFIG_STRING_CPLANE_MODE "cplane_mode"
#define CONFIG_STRING_T1A_CP_DL "T1a_cp_dl"
#define CONFIG_STRING_T1A_CP_UL "T1a_cp_ul"
#define CONFIG_STRING_T1A_UP "T1a_up"
#define CONFIG_STRING_TA4 "Ta4"
#define CONFIG_STRING_PRACH_EAXC_OFFSET "prach_eaxc_offset"
#define CONFIG_STRING_PRACH_KBAR "prach_kbar"

#define COMP_TYPE_CHECK                                                                        \
  &(checkedparam_t)                                                                            \
  {                                                                                             \
    .s3a = { config_checkstr_assign_integer, {"none", "bfp", "blkscale", "ulaw"}, {0, 1, 2, 3}, 4 } \
  }

#define COMP_HDR_TYPE_CHECK                                                       \
  &(checkedparam_t)                                                               \
  {                                                                               \
    .s3a = { config_checkstr_assign_integer, {"dynamic", "static"}, {0, 1}, 2 } \
  }

#define CPLANE_MODE_CHECK                                                      \
  &(checkedparam_t)                                                            \
  {                                                                            \
    .s3a = { config_checkstr_assign_integer, {"slot", "symbol"}, {0, 1}, 2 } \
  }

// clang-format off
#define CMDLINE_PARAMS_DESC_FHI_NATIVE \
{ \
  {CONFIG_STRING_DPDK_DEVICES,   "DPDK devices: one, or one for the U-plane and one for the C-plane.", PARAMFLAG_MANDATORY, .strptr=NULL, .defstrval=NULL,     TYPE_STRINGLIST, 0}, \
  {CONFIG_STRING_WORKER_CORE,    "CPU core for the DU fronthaul RX/timer/TX worker, used by nothing else: it polls at real-time priority.",PARAMFLAG_MANDATORY, .iptr=NULL,   .defintval=-1,       TYPE_INT,        0}, \
  {CONFIG_STRING_EXTRA_EAL_ARGS, "Extra arguments passed to RTE_EAL_INIT.",            0,                   .strptr=NULL, .defstrval=NULL,     TYPE_STRINGLIST, 0}, \
  {CONFIG_STRING_RU_ADDR,        "O-RU MAC addresses: one, or one for the U-plane and one for the C-plane.", PARAMFLAG_MANDATORY, .strptr=NULL, .defstrval=NULL,  TYPE_STRINGLIST, 0}, \
  {CONFIG_STRING_MTU,            "MTU for RX and TX.",                                  0,                   .iptr=NULL,   .defintval=9600,     TYPE_INT,        0}, \
  {CONFIG_STRING_COMP_TYPE,      "DL/UL U-plane compression method: none, bfp, blkscale, or ulaw.", 0,       .strptr=NULL, .defstrval="none",   TYPE_STRING,     0, COMP_TYPE_CHECK}, \
  {CONFIG_STRING_COMP_HDR_TYPE,  "Compression header in the U-plane, as the O-RU expects it: dynamic (present) or static (absent). Mandatory with compression.", 0, .strptr=NULL, .defstrval="dynamic", TYPE_STRING,   0, COMP_HDR_TYPE_CHECK}, \
  {CONFIG_STRING_IQ_WIDTH,       "IQ bit width, also of PRACH: 1 to 16 and mandatory with compression, 16 without.",           0,                   .uptr=NULL,   .defintval=16,       TYPE_UINT,       0}, \
  {CONFIG_STRING_CPLANE_MODE,    "C-plane messages per antenna: slot (one for the symbols of a slot with the same beam) or symbol (one each).", 0, .strptr=NULL, .defstrval="slot", TYPE_STRING, 0, CPLANE_MODE_CHECK}, \
  {CONFIG_STRING_T1A_CP_DL,      "DL C-Plane advance window [min,max] in uS.",          0,                   .iptr=NULL,   .defintarrayval=NULL, TYPE_INTARRAY,  0}, \
  {CONFIG_STRING_T1A_CP_UL,      "UL/PRACH C-Plane advance window [min,max] in uS.",    0,                   .iptr=NULL,   .defintarrayval=NULL, TYPE_INTARRAY,  0}, \
  {CONFIG_STRING_T1A_UP,         "DL U-Plane advance window [min,max] in uS.",          0,                   .iptr=NULL,   .defintarrayval=NULL, TYPE_INTARRAY,  0}, \
  {CONFIG_STRING_TA4,            "UL U-Plane receive window after OTA [min,max] in uS. Packets outside are dropped.",    0,                   .iptr=NULL,   .defintarrayval=NULL, TYPE_INTARRAY,  0}, \
  {CONFIG_STRING_PRACH_EAXC_OFFSET, "eAxC RU port of PRACH antenna 0, after the UL antennas.", PARAMFLAG_MANDATORY, .u8ptr=NULL, .defuintval=0, TYPE_UINT8, 0}, \
  {CONFIG_STRING_PRACH_KBAR,     "PRACH sequence offset in the PRACH PRBs, in int16; default: 2 * k_bar of TS 38.211 Table 6.3.3.2-1.", 0, .uptr=NULL, .type=TYPE_UINT, .numelt=0}, \
}
// clang-format on

int get_du_fh_options(du_fh_config_t *cfg, const split7_config_t *s7cfg, frequency_range_t *prach_freq_range)
{
  memset(cfg, 0, sizeof(*cfg));

  if (s7cfg->num_tx_bb < 1 || s7cfg->num_tx_bb > DU_FHI_MAX_ANTENNAS || s7cfg->num_rx_bb < 1 || s7cfg->num_rx_bb > DU_FHI_MAX_ANTENNAS) {
    LOG_E(HW,
          "native DU fronthaul: %d TX and %d RX antennas not supported, 1 to %d each\n",
          s7cfg->num_tx_bb,
          s7cfg->num_rx_bb,
          DU_FHI_MAX_ANTENNAS);
    return -1;
  }
  cfg->numerology = s7cfg->mu;
  cfg->num_prbs = (uint16_t)s7cfg->num_rb_dl;
  cfg->fdd_mode = (s7cfg->duplex_mode == duplex_mode_FDD);
  cfg->prach_kbar = s7cfg->prach_kbar;
  *prach_freq_range = cfg->numerology > 2 ? FR2 : FR1;
  if (!cfg->fdd_mode) {
    AssertFatal(s7cfg->n_tdd_period > 0 && s7cfg->n_tdd_period <= (int)sizeofArray(s7cfg->slot_dirs),
                "invalid TDD period %d\n",
                s7cfg->n_tdd_period);
    symbol_direction_t dirs[s7cfg->n_tdd_period][NR_SYMBOLS_PER_SLOT];
    for (int slot = 0; slot < s7cfg->n_tdd_period; slot++)
      memcpy(dirs[slot], s7cfg->slot_dirs[slot].sym_dir, sizeof(dirs[slot]));
    if (!du_fhi_derive_tdd_pattern(s7cfg->n_tdd_period, dirs, &cfg->tdd_pattern)) {
      LOG_E(HW,
            "native DU fronthaul: TDD period of %d slots not supported: full DL slots, then DL, flexible and UL symbols, then full "
            "UL slots only\n",
            s7cfg->n_tdd_period);
      return -1;
    }
  }

  paramdef_t param[] = CMDLINE_PARAMS_DESC_FHI_NATIVE;
  int nump = sizeofArray(param);
  int ret = config_get(config_get_if(), param, nump, CONFIG_SECTION_FHI_NATIVE);
  if (ret <= 0) {
    LOG_E(HW, "problem reading section \"%s\"\n", CONFIG_SECTION_FHI_NATIVE);
    return -1;
  }

  fh_dpdk_config_t *dpdk_conf = &cfg->dpdk_conf;
  int num_dpdk_devices = gpd(param, nump, CONFIG_STRING_DPDK_DEVICES)->numelt;
  AssertFatal(num_dpdk_devices > 0 && num_dpdk_devices <= FH_IO_MAX_PORTS,
              "Invalid number of DPDK devices (%d). Configure 1 to %d devices\n",
              num_dpdk_devices,
              FH_IO_MAX_PORTS);
  dpdk_conf->num_dpdk_devices = num_dpdk_devices;
  for (int i = 0; i < num_dpdk_devices; i++) {
    dpdk_conf->dpdk_devices[i] = gpd(param, nump, CONFIG_STRING_DPDK_DEVICES)->strlistptr[i];
  }
  dpdk_conf->extra_eal_args = gpd(param, nump, CONFIG_STRING_EXTRA_EAL_ARGS)->strlistptr;
  dpdk_conf->num_extra_eal_args = gpd(param, nump, CONFIG_STRING_EXTRA_EAL_ARGS)->numelt;

  cfg->num_ru_mac_addrs = gpd(param, nump, CONFIG_STRING_RU_ADDR)->numelt;
  AssertFatal(cfg->num_ru_mac_addrs > 0 && cfg->num_ru_mac_addrs <= FH_IO_MAX_PORTS,
              "Invalid number of RU MAC addresses (%d). Configure 1 to %d\n",
              cfg->num_ru_mac_addrs,
              FH_IO_MAX_PORTS);
  for (int i = 0; i < cfg->num_ru_mac_addrs; i++) {
    cfg->ru_mac_addrs[i] = gpd(param, nump, CONFIG_STRING_RU_ADDR)->strlistptr[i];
    AssertFatal(strlen(cfg->ru_mac_addrs[i]) == 17, "Invalid MAC address\n");
  }

  int comp_type_idx = config_paramidx_fromname(param, nump, CONFIG_STRING_COMP_TYPE);
  AssertFatal(comp_type_idx >= 0, "Index for %s config option not found!\n", CONFIG_STRING_COMP_TYPE);
  cfg->comp_type = (fh_comp_method_t)config_get_processedint(config_get_if(), &param[comp_type_idx]);
  int comp_hdr_type_idx = config_paramidx_fromname(param, nump, CONFIG_STRING_COMP_HDR_TYPE);
  AssertFatal(comp_hdr_type_idx >= 0, "Index for %s config option not found!\n", CONFIG_STRING_COMP_HDR_TYPE);
  cfg->comp_hdr_type = (fh_comp_hdr_type_t)config_get_processedint(config_get_if(), &param[comp_hdr_type_idx]);
  int cplane_mode_idx = config_paramidx_fromname(param, nump, CONFIG_STRING_CPLANE_MODE);
  AssertFatal(cplane_mode_idx >= 0, "Index for %s config option not found!\n", CONFIG_STRING_CPLANE_MODE);
  cfg->cplane_per_symbol = config_get_processedint(config_get_if(), &param[cplane_mode_idx]) == 1;
  const paramdef_t *iq_width = gpd(param, nump, CONFIG_STRING_IQ_WIDTH);
  const char *comp_error = du_fhi_compression_error(cfg->comp_type,
                                                    *iq_width->uptr,
                                                    iq_width->paramflags & PARAMFLAG_PARAMSET,
                                                    param[comp_hdr_type_idx].paramflags & PARAMFLAG_PARAMSET);
  if (comp_error) {
    LOG_E(HW, "native DU fronthaul: %s\n", comp_error);
    return -1;
  }
  cfg->iq_width = *iq_width->uptr;
  cfg->worker_core = *gpd(param, nump, CONFIG_STRING_WORKER_CORE)->iptr;
  cfg->worker_rt_priority = sched_get_priority_max(SCHED_FIFO) - 1; // below the kernel's migration and RCU threads
  cfg->mtu = (uint16_t)*gpd(param, nump, CONFIG_STRING_MTU)->iptr;
  cfg->prach_eaxc_offset = *gpd(param, nump, CONFIG_STRING_PRACH_EAXC_OFFSET)->u8ptr;
  // PRACH antennas take the RU ports after the UL ones, which is how received packets are told apart
  if (cfg->prach_eaxc_offset < s7cfg->num_rx_bb || cfg->prach_eaxc_offset + s7cfg->num_rx_bb > XRAN_NUM_RU_PORT_IDS) {
    LOG_E(HW,
          "native DU fronthaul: %s %d must leave the %d UL RU ports below it and %d PRACH ones up to %d\n",
          CONFIG_STRING_PRACH_EAXC_OFFSET,
          cfg->prach_eaxc_offset,
          s7cfg->num_rx_bb,
          s7cfg->num_rx_bb,
          XRAN_NUM_RU_PORT_IDS - 1);
    return -1;
  }

  // Each window is (min, max) in uS, 0 <= min <= max
  const char *window_names[] = {CONFIG_STRING_T1A_CP_DL, CONFIG_STRING_T1A_CP_UL, CONFIG_STRING_T1A_UP, CONFIG_STRING_TA4};
  uint32_t *window_values[][2] = {{&cfg->T1a_cp_dl_min_uS, &cfg->T1a_cp_dl_max_uS},
                                  {&cfg->T1a_cp_ul_min_uS, &cfg->T1a_cp_ul_max_uS},
                                  {&cfg->T1a_up_min_uS, &cfg->T1a_up_max_uS},
                                  {&cfg->Ta4_min_uS, &cfg->Ta4_max_uS}};
  for (int i = 0; i < (int)sizeofArray(window_names); i++) {
    const paramdef_t *w = gpd(param, nump, window_names[i]);
    if (w->numelt != 2 || w->iptr[0] < 0 || w->iptr[0] > w->iptr[1]) {
      LOG_E(HW, "native DU fronthaul: %s must be set to (min, max) in uS with 0 <= min <= max\n", window_names[i]);
      return -1;
    }
    *window_values[i][0] = w->iptr[0];
    *window_values[i][1] = w->iptr[1];
  }

  const paramdef_t *kbar = gpd(param, nump, CONFIG_STRING_PRACH_KBAR);
  if (kbar->paramflags & PARAMFLAG_PARAMSET)
    cfg->prach_kbar = *kbar->uptr;
  return 0;
}
