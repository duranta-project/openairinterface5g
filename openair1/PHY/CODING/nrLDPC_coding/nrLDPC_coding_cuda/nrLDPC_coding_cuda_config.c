/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/*!
 * \brief Configuration of the CUDA LDPC coding library, read from the config module (section nrLDPC_coding_cuda)
 */

#include <stdbool.h>
#include <stdint.h>
#include "nrLDPC_coding_cuda_config.h"
#include "common/config/config_paramdesc.h"
#include "common/config/config_userapi.h"
#include "common/utils/LOG/log.h"

#define OPT_WAIT_MODE "wait_mode"
#define OPT_NUM_CONTEXTS "num_contexts"
#define OPT_CRC_CHECK_INTERVAL "crc_check_interval"
#define OPT_CRC_CHECK "crc_check"

#define OPT_BLOCK_SCALE "block_scale"

#define OPT_CN_R13_SWITCH "cn_r13_switch"
#define OPT_BN_R13_SWITCH "bn_r13_switch"
#define OPT_CN_R23_SWITCH "cn_r23_switch"
#define OPT_BN_R23_SWITCH "bn_r23_switch"
#define OPT_CN_R89_SWITCH "cn_r89_switch"
#define OPT_BN_R89_SWITCH "bn_r89_switch"

#define HLP_WAIT_MODE "how a host thread waits for the GPU: spin, yield or block"
#define HLP_NUM_CONTEXTS "number of decoder contexts, i.e. transport blocks decoded concurrently (1-8)"
#define HLP_CRC_CHECK_INTERVAL "decoder iterations between CRC checks (context-based decoding only, 1-64)"
#define HLP_CRC_CHECK "where code block CRCs are checked in context-based decoding: gpu or host"

#define HLP_BLOCK_SCALE "log2 of the number of messages/nodes per decoder thread block (0-3)"
#define HLP_NODE_EDGE_SWITCH "code block count above which node-based kernels are selected (-1: automatic)"

#define CRC_CHECK_INTERVAL_MAX 64
#define LDPC_CUDA_LARGE_GPU_MIN_SM 64
#define NODE_EDGE_SWITCH_AUTO (-1)

// names and values of the enums, in the same order
#define WAIT_MODE_NAMES "spin", "yield", "block"
#define WAIT_MODE_VALUES LDPC_CUDA_WAIT_SPIN, LDPC_CUDA_WAIT_YIELD, LDPC_CUDA_WAIT_BLOCK
#define CRC_CHECK_NAMES "host", "gpu"
#define CRC_CHECK_VALUES LDPC_CUDA_CRC_CHECK_HOST, LDPC_CUDA_CRC_CHECK_GPU

const char *const ldpc_cuda_wait_mode_names[] = {WAIT_MODE_NAMES};
static const char *const crc_check_names[] = {CRC_CHECK_NAMES};

// Static Node/Edge profiles based on the calibrated Jetson Orin
// and GH200 configurations.
static const nodeEdge_switch_t small_gpu = {
    .cn_r13 = 3,
    .bn_r13 = 1,
    .cn_r23 = 3,
    .bn_r23 = 1,
    .cn_r89 = 4,
    .bn_r89 = 2,
};

static const nodeEdge_switch_t large_gpu = {
    .cn_r13 = 32,
    .bn_r13 = 10,
    .cn_r23 = 32,
    .bn_r23 = 12,
    .cn_r89 = 48,
    .bn_r89 = 24,
};

// Default library configuration.
// Node/Edge thresholds use the hardware-based profile unless
// explicitly overridden by the user.
static const ldpc_cuda_config_t ldpc_cuda_config_default = {
    .wait_mode = LDPC_CUDA_WAIT_YIELD,
    .num_contexts = 4,
    .crc_check_interval = 2,
    .crc_check = LDPC_CUDA_CRC_CHECK_GPU,

    .block_scale = 1,

    .node_edge_switch = {
        .cn_r13 = NODE_EDGE_SWITCH_AUTO,
        .bn_r13 = NODE_EDGE_SWITCH_AUTO,
        .cn_r23 = NODE_EDGE_SWITCH_AUTO,
        .bn_r23 = NODE_EDGE_SWITCH_AUTO,
        .cn_r89 = NODE_EDGE_SWITCH_AUTO,
        .bn_r89 = NODE_EDGE_SWITCH_AUTO,
    },
};

// value set by config_checkstr_assign_integer() for string option name, def if its check failed (if the config module
// does not abort on it). The value is read in place: the config module frees it in end_configmodule(), which
// config_get_processedint() would make a double free.
static int processed_or_default(paramdef_t *params, int nparams, const char *name, int def)
{
  paramdef_t *p = &params[config_paramidx_fromname(params, nparams, (char *)name)];
  return p->processedvalue ? *p->processedvalue : def;
}

const ldpc_cuda_config_t *ldpc_cuda_get_config(void)
{
  static ldpc_cuda_config_t cfg;
  static bool read = false;
  if (read)
    return &cfg;
  read = true;
  cfg = ldpc_cuda_config_default; // also used if the config module is not available

  // the config module checks the values and converts the strings to the enum values
  const ldpc_cuda_config_t *def = &ldpc_cuda_config_default;
  char *wait_mode = NULL, *def_wait = (char *)ldpc_cuda_wait_mode_names[def->wait_mode];
  char *crc_check = NULL, *def_crc = (char *)crc_check_names[def->crc_check];
  // clang-format off
  checkedparam_t wait_check        = {.s3a = {config_checkstr_assign_integer, {WAIT_MODE_NAMES}, {WAIT_MODE_VALUES}, 3}};
  checkedparam_t contexts_check    = {.s2  = {config_check_intrange, {1, LDPC_CUDA_MAX_CTX}}};
  checkedparam_t interval_check    = {.s2  = {config_check_intrange, {1, CRC_CHECK_INTERVAL_MAX}}};
  checkedparam_t crc_check_chk     = {.s3a = {config_checkstr_assign_integer, {CRC_CHECK_NAMES}, {CRC_CHECK_VALUES}, 2}};
  checkedparam_t block_scale_check = {.s2  = {config_check_intrange, {0, LDPC_CUDA_BLOCK_SCALE_MAX}}};
  checkedparam_t switch_check      = {.s2  = {config_check_intrange, {NODE_EDGE_SWITCH_AUTO, UINT8_MAX}}};

  paramdef_t params[] = {
    // Library execution parameters
    {OPT_WAIT_MODE,          HLP_WAIT_MODE,          0, .strptr = &wait_mode,            .defstrval = def_wait,                TYPE_STRING, 0, &wait_check},
    {OPT_NUM_CONTEXTS,       HLP_NUM_CONTEXTS,       0, .iptr = &cfg.num_contexts,       .defintval = def->num_contexts,       TYPE_INT,    0, &contexts_check},
    {OPT_CRC_CHECK_INTERVAL, HLP_CRC_CHECK_INTERVAL, 0, .iptr = &cfg.crc_check_interval, .defintval = def->crc_check_interval, TYPE_INT,    0, &interval_check},
    {OPT_CRC_CHECK,          HLP_CRC_CHECK,          0, .strptr = &crc_check,            .defstrval = def_crc,                 TYPE_STRING, 0, &crc_check_chk},

    // Decoder kernel launch parameters
    {OPT_BLOCK_SCALE, HLP_BLOCK_SCALE, 0, .iptr = &cfg.block_scale, .defintval = def->block_scale, TYPE_INT, 0, &block_scale_check},

    // Node/Edge switching thresholds
    {OPT_CN_R13_SWITCH, HLP_NODE_EDGE_SWITCH, 0, .iptr = &cfg.node_edge_switch.cn_r13, .defintval = def->node_edge_switch.cn_r13, TYPE_INT, 0, &switch_check},
    {OPT_BN_R13_SWITCH, HLP_NODE_EDGE_SWITCH, 0, .iptr = &cfg.node_edge_switch.bn_r13, .defintval = def->node_edge_switch.bn_r13, TYPE_INT, 0, &switch_check},
    {OPT_CN_R23_SWITCH, HLP_NODE_EDGE_SWITCH, 0, .iptr = &cfg.node_edge_switch.cn_r23, .defintval = def->node_edge_switch.cn_r23, TYPE_INT, 0, &switch_check},
    {OPT_BN_R23_SWITCH, HLP_NODE_EDGE_SWITCH, 0, .iptr = &cfg.node_edge_switch.bn_r23, .defintval = def->node_edge_switch.bn_r23, TYPE_INT, 0, &switch_check},
    {OPT_CN_R89_SWITCH, HLP_NODE_EDGE_SWITCH, 0, .iptr = &cfg.node_edge_switch.cn_r89, .defintval = def->node_edge_switch.cn_r89, TYPE_INT, 0, &switch_check},
    {OPT_BN_R89_SWITCH, HLP_NODE_EDGE_SWITCH, 0, .iptr = &cfg.node_edge_switch.bn_r89, .defintval = def->node_edge_switch.bn_r89, TYPE_INT, 0, &switch_check},
  };
  // clang-format on
  const int nparams = sizeofArray(params);
  if (config_get(config_get_if(), params, nparams, LDPC_CUDA_CONFIG_SECTION) < 0) {
    LOG_W(NR_PHY, "CUDA LDPC: config module not available, default configuration\n");
    cfg = *def;
    return &cfg;
  }
  cfg.wait_mode = processed_or_default(params, nparams, OPT_WAIT_MODE, def->wait_mode);
  cfg.crc_check = processed_or_default(params, nparams, OPT_CRC_CHECK, def->crc_check);
  return &cfg;
}

static int resolve_switch_threshold(int value, int profile_value)
{
  if (value == NODE_EDGE_SWITCH_AUTO)
    return profile_value;

  if (value < 0 || value > UINT8_MAX) {
    LOG_W(NR_PHY,
          "CUDA LDPC: invalid node/edge switch threshold %d, using profile value %d\n",
          value,
          profile_value);
    return profile_value;
  }

  return value;
}

nodeEdge_switch_t ldpc_cuda_resolve_node_edge_switch(int sm_count)
{
  const nodeEdge_switch_t *user = &ldpc_cuda_get_config()->node_edge_switch;

  const nodeEdge_switch_t *profile =
      sm_count >= LDPC_CUDA_LARGE_GPU_MIN_SM ? &large_gpu : &small_gpu;

  return (nodeEdge_switch_t){
      .cn_r13 = resolve_switch_threshold(user->cn_r13, profile->cn_r13),
      .bn_r13 = resolve_switch_threshold(user->bn_r13, profile->bn_r13),
      .cn_r23 = resolve_switch_threshold(user->cn_r23, profile->cn_r23),
      .bn_r23 = resolve_switch_threshold(user->bn_r23, profile->bn_r23),
      .cn_r89 = resolve_switch_threshold(user->cn_r89, profile->cn_r89),
      .bn_r89 = resolve_switch_threshold(user->bn_r89, profile->bn_r89),
  };
}
