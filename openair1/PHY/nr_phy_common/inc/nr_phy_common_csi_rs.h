/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#ifndef __NR_PHY_COMMON_CSI_RS__H__
#define __NR_PHY_COMMON_CSI_RS__H__

#include "common/platform_types.h"
#include "common/utils/nr/nr_common.h"
#include "PHY/sse_intrin.h"
#include "PHY/NR_REFSIG/nr_mod_table.h"

// forward declarations
typedef struct NR_DL_FRAME_PARMS_s NR_DL_FRAME_PARMS;

typedef struct {
  int size;
  int ports;
  int kprime;
  int lprime;
  int j[16];
  int koverline[16];
  int loverline[16];
} csi_mapping_parms_t;

// TS 38.211 Table 7.4.1.5.3-1. Some rows occupy a second group of symbols starting at l1.
static inline bool nr_csi_rs_overlaps_symbols(int row, int l0, int l1, int start, int count)
{
  static const int num_l0[18] = {1, 1, 1, 1, 2, 1, 2, 2, 1, 2, 2, 2, 2, 2, 4, 2, 2, 4};
  const int end = start + count;
  if (start < l0 + num_l0[row - 1] && l0 < end)
    return true;
  return (row == 13 || row == 14 || row == 16 || row == 17) && start < l1 + 2 && l1 < end;
}

csi_mapping_parms_t get_csi_mapping_parms(int row, int b, int l0, int l1);
int get_cdm_group_size(int cdm_type);

// What a CSI-RS resource keeps from RE to RE in a slot (TS 38.211 Section 7.4.1.5)
typedef struct {
  const csi_mapping_parms_t *map;
  int cdm_group_size;
  int beta; // amplitude, power_control_offset_ss applied
  int alpha2; // 2 alpha
  int kpn[16]; // floor(k_bar rho / 12) of each CDM group
  const uint32_t *gold[NR_SYMBOLS_PER_SLOT]; // Gold sequence of the OFDM symbols the resource occupies
} nr_csi_rs_seq_t;

nr_csi_rs_seq_t nr_csi_rs_sequence(const NR_DL_FRAME_PARMS *frame_parms,
                                   const csi_mapping_parms_t *mapping_parms,
                                   int16_t amp,
                                   int slot,
                                   uint8_t freq_density,
                                   uint16_t scramb_id,
                                   uint8_t power_control_offset_ss,
                                   uint8_t cdm_type);

// QPSK symbol r(m') of k' and l' of the CDM group cdm_id in RB rb, the same for every port of the group:
// m' = floor(n alpha) + k' + floor(k_bar rho / 12), bits 2 m' and 2 m' + 1 of the Gold sequence of the symbol
static inline c16_t nr_csi_rs_qpsk(const nr_csi_rs_seq_t *seq, int rb, int cdm_id, int kp, int lp)
{
  const int mprime = rb * seq->alpha2 / 2 + kp + seq->kpn[cdm_id];
  const uint32_t *gold = seq->gold[seq->map->loverline[cdm_id] + lp];
  return nr_qpsk_mod_table[(gold[mprime >> 4] >> ((mprime & 15) << 1)) & 3];
}

// CSI-RS of port s + j * CDM group size from the QPSK symbol of its CDM group: beta wf(k') wt(l') r(m') with the
// covers of TS 38.211 Tables 7.4.1.5.3-2 to 7.4.1.5.3-5
static inline c16_t nr_csi_rs_re(const nr_csi_rs_seq_t *seq, c16_t qpsk, int s, int kp, int lp)
{
  const int wf = kp == 0 ? 1 : -2 * (s % 2) + 1;
  int wt;
  if (s < 2)
    wt = 1;
  else if (s < 4)
    wt = -2 * (lp % 2) + 1;
  else if (s < 6)
    wt = -2 * (lp / 2) + 1;
  else
    wt = (lp == 0 || lp == 3) ? 1 : -1;
  const int w = seq->beta * wf * wt;
  return (c16_t){.r = (w * qpsk.r) >> 15, .i = (w * qpsk.i) >> 15};
}

// dataF[p] holds port p from symbol first_symbol on, which is 0 for a slot-sized buffer
void nr_generate_csi_rs(const NR_DL_FRAME_PARMS *frame_parms,
                        const csi_mapping_parms_t *phy_csi_parms,
                        const int16_t amp,
                        const int slot,
                        const uint8_t freq_density,
                        const uint16_t start_rb,
                        const uint16_t nr_of_rbs,
                        const uint16_t scramb_id,
                        const uint8_t power_control_offset_ss,
                        const uint8_t cdm_type,
                        c16_t **dataF,
                        int first_symbol);

#endif /* __NR_PHY_COMMON_CSI_RS__H__ */
