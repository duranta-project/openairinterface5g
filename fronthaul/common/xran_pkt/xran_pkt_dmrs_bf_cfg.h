/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#pragma once

#include <stdint.h>
#include "xran_pkt_ulpi.h"

#ifdef __cplusplus
extern "C" {
#endif

// Static DMRS-BF configuration (CUS v16.01 clause 12.6). The O-DU and the O-RU must use the same values: it replaces
// the M-Plane until nr-oru has one. nr-oru logs xran_dmrs_bf_cfg_hash() at start-up. Compare it with the hash of the
// O-DU configuration to find a mismatch.

#define XRAN_DMRS_BF_MAX_PORT_LISTS 16 // representative eAxCs with an SE 10 port list
#define XRAN_DMRS_BF_MAX_MEMBERS 15 // member eAxCs of one representative
#define XRAN_DMRS_BF_MAX_LAYER_BITS 4 // ueId layer bits: up to 16 layers for each UE (userGroupSize is at most 12)
#define XRAN_DMRS_BF_PRB_SC 12
#define XRAN_DMRS_BF_MAX_POINT_A_OFFSET 2199 // offsetToCarrier range (TS 38.331 SCS-SpecificCarrier)

typedef enum {
  XRAN_DMRS_BF_OFF = 0, // no DMRS-BF: the O-RU drops Section Type 5
  XRAN_DMRS_BF_NEQ = 1, // DMRS-BF-NEQ (12.6.2)
  XRAN_DMRS_BF_EQ = 2, // DMRS-BF-EQ (12.6.3)
} xran_dmrs_bf_mode_t;

// SE 10 port list of a representative eAxC (7.9.3.2, SE10-MEMBER-CANDIDATE-LIST in 7.7.10.1): portListIndex 1 is
// the representative, portListIndex k >= 2 is members[k - 2]. With beamGroupType 10b, the n-th listed port is
// members[n - 1]. The members don't include the representative.
typedef struct {
  uint16_t representative; // eAxC ID
  int num_members;
  uint16_t members[XRAN_DMRS_BF_MAX_MEMBERS]; // eAxC IDs
} xran_dmrs_bf_port_list_t;

typedef struct {
  xran_dmrs_bf_mode_t mode;
  int ue_id_layer_bits; // the low bits of a ueId are the UE layer, the high bits the UE
  uint8_t se10_beam_group_type; // sent by the O-DU: XRAN_SE10_BGT_10B or XRAN_SE10_BGT_11B. The O-RU decodes both.
  int weight_group_size; // subcarriers that share one weight, a divisor of 12
  int continuity_block_prbs; // continuity block size B (12.6.1.2.1), in PRBs
  // PRBs from Point A to PRB 0 of the O-RU, at the carrier SCS. Replaces the M-Plane parameters
  // point-a-offset-to-absolute-frequency-center and offset-to-absolute-frequency-center: the DMRS sequence of entryType 2
  // is generated from Point A (7.7.24.3). 0 is the M-Plane default, Point A at RE 0 of PRB 0.
  int point_a_offset_prbs;
  int num_port_lists;
  xran_dmrs_bf_port_list_t port_lists[XRAN_DMRS_BF_MAX_PORT_LISTS];
} xran_dmrs_bf_cfg_t;

// Returns NULL if cfg is valid, else the name of the first wrong parameter. With mode XRAN_DMRS_BF_OFF, only the mode
// is checked.
const char *xran_dmrs_bf_cfg_check(const xran_dmrs_bf_cfg_t *cfg);

// 32-bit FNV-1a hash of the fields of cfg, which must pass xran_dmrs_bf_cfg_check(). Each field is hashed big-endian,
// in struct order, with the width of its wire or config range, so the hash does not depend on the struct layout.
uint32_t xran_dmrs_bf_cfg_hash(const xran_dmrs_bf_cfg_t *cfg);

// One scheduled UE layer of a Section Type 5 section
typedef struct {
  uint16_t eaxc; // eAxC ID of the layer
  uint16_t ue_id; // 15 bits
} xran_dmrs_bf_layer_t;

typedef enum {
  XRAN_DMRS_BF_MAP_ERR_PORT_LIST = -1, // SE 10 on an eAxC that is not a representative in cfg
  XRAN_DMRS_BF_MAP_ERR_BEAM_GROUP_TYPE = -2, // beamGroupType 00b or 01b: not allowed in Section Type 5
  XRAN_DMRS_BF_MAP_ERR_NUM_PORTC = -3, // 10b: more listed ports than members
  XRAN_DMRS_BF_MAP_ERR_PORT_LIST_INDEX = -4, // 11b: portListIndex outside the port list
  XRAN_DMRS_BF_MAP_ERR_DUP_EAXC = -5, // 11b: two layers on one eAxC
  XRAN_DMRS_BF_MAP_ERR_TOO_MANY = -6, // more layers than the caller has room for
} xran_dmrs_bf_map_err_t;

// Writes the scheduled UE layers of a Section Type 5 section on eAxC eaxc to layers_out (CUS v16.01 7.9.3.2,
// 12.6.1.3.1.3). layers_out has room for max_layers. The section header ueId is the first port. Its eAxC is the
// representative, or with 11b the eAxC at se10->firstPortListIndex. Each SE 10 port follows. With 10b, the n-th port
// is the n-th member. With 11b, it is the eAxC at its portListIndex. A ueId of 0x7FFF is not scheduled and is left
// out. se10 and ports are NULL for a section without SE 10 (one UE layer). Returns the number of layers, or an
// xran_dmrs_bf_map_err_t.
int xran_dmrs_bf_map_layers(const xran_dmrs_bf_cfg_t *cfg,
                            uint16_t eaxc,
                            uint16_t section_ue_id,
                            const xran_se10_hdr_t *se10,
                            const xran_se10_port_t *ports,
                            int max_layers,
                            xran_dmrs_bf_layer_t *layers_out);

// Writes the n decoded SE 24 entries in to out with their implicit values applied (CUS v16.01 7.7.24.3). An entryType 0
// or 1 entry takes all fields of the last preceding entryType 2 or 3 entry, its entryType included, except
// dmrsPortNumber and ueIdReset (0 for entryType 0, 1 for entryType 1). An entryType 3 entry gets dType 0 and
// cdmWithoutData 2. in must come from xran_decode_se24(), so its first entry is entryType 2 or 3.
void xran_dmrs_bf_resolve_se24(const xran_se24_entry_t *in, int n, xran_se24_entry_t *out);

#ifdef __cplusplus
}
#endif
