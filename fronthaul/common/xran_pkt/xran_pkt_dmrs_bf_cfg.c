/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "xran_pkt_dmrs_bf_cfg.h"
#include "common/utils/assertions.h"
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

#define UE_ID_NOT_SCHEDULED 0x7FFF // 7.7.10.1

static const xran_dmrs_bf_port_list_t *find_port_list(const xran_dmrs_bf_cfg_t *cfg, uint16_t eaxc)
{
  for (int i = 0; i < cfg->num_port_lists; i++)
    if (cfg->port_lists[i].representative == eaxc)
      return &cfg->port_lists[i];
  return NULL;
}

// eAxC at portListIndex index of l (1 is the representative), or -1 if index is outside the list
static int port_list_eaxc(const xran_dmrs_bf_port_list_t *l, int index)
{
  if (index == 1)
    return l->representative;
  if (index < 2 || index - 2 >= l->num_members)
    return -1;
  return l->members[index - 2];
}

int xran_dmrs_bf_map_layers(const xran_dmrs_bf_cfg_t *cfg,
                            uint16_t eaxc,
                            uint16_t section_ue_id,
                            const xran_se10_hdr_t *se10,
                            const xran_se10_port_t *ports,
                            int max_layers,
                            xran_dmrs_bf_layer_t *layers_out)
{
  // All ports of the section, with the ones that are not scheduled
  xran_dmrs_bf_layer_t all[XRAN_SE10_MAX_PORTS + 1];
  int n_all = 0;
  if (se10 == NULL) {
    all[n_all++] = (xran_dmrs_bf_layer_t){eaxc, section_ue_id};
  } else {
    const xran_dmrs_bf_port_list_t *l = find_port_list(cfg, eaxc);
    if (se10->beamGroupType != XRAN_SE10_BGT_10B && se10->beamGroupType != XRAN_SE10_BGT_11B)
      return XRAN_DMRS_BF_MAP_ERR_BEAM_GROUP_TYPE;
    if (l == NULL)
      return XRAN_DMRS_BF_MAP_ERR_PORT_LIST;
    const int n_ports = xran_se10_num_ports(se10);
    if (se10->beamGroupType == XRAN_SE10_BGT_10B) {
      if (n_ports > l->num_members)
        return XRAN_DMRS_BF_MAP_ERR_NUM_PORTC;
      all[n_all++] = (xran_dmrs_bf_layer_t){l->representative, section_ue_id};
      for (int k = 0; k < n_ports; k++)
        all[n_all++] = (xran_dmrs_bf_layer_t){l->members[k], ports[k].id};
    } else {
      int e = port_list_eaxc(l, se10->firstPortListIndex);
      if (e < 0)
        return XRAN_DMRS_BF_MAP_ERR_PORT_LIST_INDEX;
      all[n_all++] = (xran_dmrs_bf_layer_t){e, section_ue_id};
      for (int k = 0; k < n_ports; k++) {
        e = port_list_eaxc(l, ports[k].portListIndex);
        if (e < 0)
          return XRAN_DMRS_BF_MAP_ERR_PORT_LIST_INDEX;
        for (int j = 0; j < n_all; j++)
          if (all[j].eaxc == e)
            return XRAN_DMRS_BF_MAP_ERR_DUP_EAXC;
        all[n_all++] = (xran_dmrs_bf_layer_t){e, ports[k].id};
      }
    }
  }

  int n = 0;
  for (int i = 0; i < n_all; i++) {
    if (all[i].ue_id == UE_ID_NOT_SCHEDULED)
      continue;
    if (n == max_layers)
      return XRAN_DMRS_BF_MAP_ERR_TOO_MANY;
    layers_out[n++] = all[i];
  }
  return n;
}

void xran_dmrs_bf_resolve_se24(const xran_se24_entry_t *in, int n, xran_se24_entry_t *out)
{
  const xran_se24_entry_t *last = NULL; // last preceding entryType 2 or 3
  for (int i = 0; i < n; i++) {
    if (in[i].entryType >= XRAN_SE24_ENTRY_CP_OFDM) {
      last = &in[i];
      out[i] = in[i];
    } else {
      AssertFatal(last != NULL, "SE 24 entry %d has entryType %d and no entry to inherit from\n", i, in[i].entryType);
      out[i] = *last;
      out[i].dmrsPortNumber = in[i].dmrsPortNumber;
      out[i].ueIdReset = in[i].entryType == XRAN_SE24_ENTRY_INHERIT_RESET;
    }
    if (out[i].entryType == XRAN_SE24_ENTRY_DFT_S_OFDM) {
      out[i].dType = 0;
      out[i].cdmWithoutData = 2;
    }
  }
}
