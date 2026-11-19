/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "xran_pkt_dmrs_bf_cfg.h"
#include "xran_pkt_ulpi.h"
#include <stdbool.h>
#include <stddef.h>

#define MAX_PRBS 275 // TS 38.101 maximum transmission bandwidth configuration

// True if the representative and the members of l are all different
static bool port_list_unique(const xran_dmrs_bf_port_list_t *l)
{
  for (int i = 0; i < l->num_members; i++) {
    if (l->members[i] == l->representative)
      return false;
    for (int j = 0; j < i; j++)
      if (l->members[j] == l->members[i])
        return false;
  }
  return true;
}

const char *xran_dmrs_bf_cfg_check(const xran_dmrs_bf_cfg_t *cfg)
{
  if (cfg->mode == XRAN_DMRS_BF_OFF)
    return NULL;
  if (cfg->mode != XRAN_DMRS_BF_NEQ && cfg->mode != XRAN_DMRS_BF_EQ)
    return "mode";
  if (cfg->ue_id_layer_bits < 0 || cfg->ue_id_layer_bits > XRAN_DMRS_BF_MAX_LAYER_BITS)
    return "ue_id_layer_bits";
  if (cfg->se10_beam_group_type != XRAN_SE10_BGT_10B && cfg->se10_beam_group_type != XRAN_SE10_BGT_11B)
    return "se10_beam_group_type";
  if (cfg->weight_group_size <= 0 || XRAN_DMRS_BF_PRB_SC % cfg->weight_group_size != 0)
    return "weight_group_size";
  if (cfg->continuity_block_prbs < 1 || cfg->continuity_block_prbs > MAX_PRBS)
    return "continuity_block_prbs";
  if (cfg->point_a_offset_prbs < 0 || cfg->point_a_offset_prbs > XRAN_DMRS_BF_MAX_POINT_A_OFFSET)
    return "point_a_offset_prbs";
  if (cfg->num_port_lists < 0 || cfg->num_port_lists > XRAN_DMRS_BF_MAX_PORT_LISTS)
    return "port_lists";
  for (int i = 0; i < cfg->num_port_lists; i++) {
    const xran_dmrs_bf_port_list_t *l = &cfg->port_lists[i];
    if (l->num_members < 0 || l->num_members > XRAN_DMRS_BF_MAX_MEMBERS || !port_list_unique(l))
      return "members";
    for (int j = 0; j < i; j++)
      if (cfg->port_lists[j].representative == l->representative)
        return "representative";
  }
  return NULL;
}

static uint32_t fnv1a(uint32_t h, uint32_t value, int bytes)
{
  for (int i = bytes - 1; i >= 0; i--) {
    h ^= (value >> (8 * i)) & 0xFF;
    h *= 16777619u;
  }
  return h;
}

uint32_t xran_dmrs_bf_cfg_hash(const xran_dmrs_bf_cfg_t *cfg)
{
  uint32_t h = 2166136261u;
  h = fnv1a(h, cfg->mode, 1);
  h = fnv1a(h, cfg->ue_id_layer_bits, 1);
  h = fnv1a(h, cfg->se10_beam_group_type, 1);
  h = fnv1a(h, cfg->weight_group_size, 2);
  h = fnv1a(h, cfg->continuity_block_prbs, 2);
  h = fnv1a(h, cfg->point_a_offset_prbs, 2);
  h = fnv1a(h, cfg->num_port_lists, 1);
  for (int i = 0; i < cfg->num_port_lists; i++) {
    const xran_dmrs_bf_port_list_t *l = &cfg->port_lists[i];
    h = fnv1a(h, l->representative, 2);
    h = fnv1a(h, l->num_members, 1);
    for (int j = 0; j < l->num_members; j++)
      h = fnv1a(h, l->members[j], 2);
  }
  return h;
}
