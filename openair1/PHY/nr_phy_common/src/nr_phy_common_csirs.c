/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "PHY/nr_phy_common/inc/nr_phy_common_csi_rs.h"
#include "PHY/NR_REFSIG/nr_refsig.h"
#include "log.h"

static uint32_t get_csi_beta_amplitude(const int16_t amp, int power_control_offset_ss)
{
  uint32_t beta = amp;
  // assuming amp is the amplitude of SSB channels
  switch (power_control_offset_ss) {
    case 0:
      beta = (amp * ONE_OVER_SQRT2_Q15) >> 15;
      break;
    case 1:
      beta = amp;
      break;
    case 2:
      beta = (amp * ONE_OVER_SQRT2_Q15) >> 14;
      break;
    case 3:
      beta = amp << 1;
      break;
    default:
      AssertFatal(false, "Invalid SS power offset density index for CSI\n");
  }
  return beta;
}

static double get_csi_rho(int freq_density)
{
  // setting the frequency density from its index
  double rho = 0;
  switch (freq_density) {
    case 0:
      rho = 0.5;
      break;
    case 1:
      rho = 0.5;
      break;
     case 2:
      rho = 1;
      break;
     case 3:
      rho = 3;
      break;
    default:
      AssertFatal(false, "Invalid frequency density index for CSI\n");
  }
  return rho;
}

int get_cdm_group_size(int cdm_type)
{
  // CDM group size from CDM type index
  int gs = 0;
  switch (cdm_type) {
    case 0:
      gs = 1;
      break;
    case 1:
      gs = 2;
      break;
    case 2:
      gs = 4;
      break;
    case 3:
      gs = 8;
      break;
    default:
      AssertFatal(false, "Invalid cdm type index for CSI\n");
  }
  return gs;
}

csi_mapping_parms_t get_csi_mapping_parms(int row, int b, int l0, int l1)
{
  AssertFatal(b != 0, "Invalid CSI frequency domain mapping: no bit selected in bitmap\n");
  csi_mapping_parms_t csi_parms = {0};
  int found = 0;
  int fi = 0;
  int k_n[6];
  // implementation of table 7.4.1.5.3-1 of 38.211
  // lprime and kprime are the max value of l' and k'
  switch (row) {
    case 1:
      csi_parms.ports = 1;
      csi_parms.kprime = 0;
      csi_parms.lprime = 0;
      csi_parms.size = 3;
      while (found < 1) {
        if ((b >> fi) & 0x01) {
          k_n[found] = fi;
          found++;
        }
        else
          fi++;
      }
      for (int i = 0; i < csi_parms.size; i++) {
        csi_parms.j[i] = 0;
        csi_parms.loverline[i] = l0;
        csi_parms.koverline[i] = k_n[0] + (i << 2);
      }
      break;
    case 2:
      csi_parms.ports = 1;
      csi_parms.kprime = 0;
      csi_parms.lprime = 0;
      csi_parms.size = 1;
      while (found < 1) {
        if ((b >> fi) & 0x01) {
          k_n[found] = fi;
          found++;
        }
        else
          fi++;
      }
      for (int i = 0; i < csi_parms.size; i++) {
        csi_parms.j[i] = 0;
        csi_parms.loverline[i] = l0;
        csi_parms.koverline[i] = k_n[0];
      }
      break;
    case 3:
      csi_parms.ports = 2;
      csi_parms.kprime = 1;
      csi_parms.lprime = 0;
      csi_parms.size = 1;
      while (found < 1) {
        if ((b >> fi) & 0x01) {
          k_n[found] = fi << 1;
          found++;
        }
        else
          fi++;
      }
      for (int i = 0; i < csi_parms.size; i++) {
        csi_parms.j[i] = 0;
        csi_parms.loverline[i] = l0;
        csi_parms.koverline[i] = k_n[0];
      }
      break;
    case 4:
      csi_parms.ports = 4;
      csi_parms.kprime = 1;
      csi_parms.lprime = 0;
      csi_parms.size = 2;
      while (found < 1) {
        if ((b >> fi) & 0x01) {
          k_n[found] = fi << 2;
          found++;
        }
        else
          fi++;
      }
      for (int i = 0; i < csi_parms.size; i++) {
        csi_parms.j[i] = i;
        csi_parms.loverline[i] = l0;
        csi_parms.koverline[i] = k_n[0] + (i << 1);
      }
      break;
    case 5:
      csi_parms.ports = 4;
      csi_parms.kprime = 1;
      csi_parms.lprime = 0;
      csi_parms.size = 2;
      while (found < 1) {
        if ((b >> fi) & 0x01) {
          k_n[found] = fi << 1;
          found++;
        }
        else
          fi++;
      }
      for (int i = 0; i < csi_parms.size; i++) {
        csi_parms.j[i] = i;
        csi_parms.loverline[i] = l0 + i;
        csi_parms.koverline[i] = k_n[0];
      }
      break;
    case 6:
      csi_parms.ports = 8;
      csi_parms.kprime = 1;
      csi_parms.lprime = 0;
      csi_parms.size = 4;
      while (found < 4) {
        if ((b >> fi) & 0x01) {
          k_n[found] = fi << 1;
          found++;
        }
        fi++;
      }
      for (int i = 0; i < csi_parms.size; i++) {
        csi_parms.j[i] = i;
        csi_parms.loverline[i] = l0;
        csi_parms.koverline[i] = k_n[i];
      }
      break;
    case 7:
      csi_parms.ports = 8;
      csi_parms.kprime = 1;
      csi_parms.lprime = 0;
      csi_parms.size = 4;
      while (found < 2) {
        if ((b >> fi) & 0x01) {
          k_n[found] = fi << 1;
          found++;
        }
        fi++;
      }
      for (int i = 0; i < csi_parms.size; i++) {
        csi_parms.j[i] = i;
        csi_parms.loverline[i] = l0 + (i >> 1);
        csi_parms.koverline[i] = k_n[i % 2];
      }
      break;
    case 8:
      csi_parms.ports = 8;
      csi_parms.kprime = 1;
      csi_parms.lprime = 1;
      csi_parms.size = 2;
      while (found < 2) {
        if ((b >> fi) & 0x01) {
          k_n[found] = fi << 1;
          found++;
        }
        fi++;
      }
      for (int i = 0; i < csi_parms.size; i++) {
        csi_parms.j[i] = i;
        csi_parms.loverline[i] = l0;
        csi_parms.koverline[i] = k_n[i];
      }
      break;
    case 9:
      csi_parms.ports = 12;
      csi_parms.kprime = 1;
      csi_parms.lprime = 0;
      csi_parms.size = 6;
      while (found < 6) {
        if ((b >> fi) & 0x01) {
          k_n[found] = fi << 1;
          found++;
        }
        fi++;
      }
      for (int i = 0; i < csi_parms.size; i++) {
        csi_parms.j[i] = i;
        csi_parms.loverline[i] = l0;
        csi_parms.koverline[i] = k_n[i];
      }
      break;
    case 10:
      csi_parms.ports = 12;
      csi_parms.kprime = 1;
      csi_parms.lprime = 1;
      csi_parms.size = 3;
      while (found < 3) {
        if ((b >> fi) & 0x01) {
          k_n[found] = fi << 1;
          found++;
        }
        fi++;
      }
      for (int i = 0; i < csi_parms.size; i++) {
        csi_parms.j[i] = i;
        csi_parms.loverline[i] = l0;
        csi_parms.koverline[i] = k_n[i];
      }
      break;
    case 11:
      csi_parms.ports = 16;
      csi_parms.kprime = 1;
      csi_parms.lprime = 0;
      csi_parms.size = 8;
      while (found < 4) {
        if ((b >> fi) & 0x01) {
          k_n[found] = fi << 1;
          found++;
        }
        fi++;
      }
      for (int i = 0; i < csi_parms.size; i++) {
        csi_parms.j[i] = i;
        csi_parms.loverline[i] = l0 + (i >> 2);
        csi_parms.koverline[i] = k_n[i % 4];
      }
      break;
    case 12:
      csi_parms.ports = 16;
      csi_parms.kprime = 1;
      csi_parms.lprime = 1;
      csi_parms.size = 4;
      while (found < 4) {
        if ((b >> fi) & 0x01) {
          k_n[found] = fi << 1;
          found++;
        }
        fi++;
      }
      for (int i = 0; i < csi_parms.size; i++) {
        csi_parms.j[i] = i;
        csi_parms.loverline[i] = l0;
        csi_parms.koverline[i] = k_n[i];
      }
      break;
    case 13:
      csi_parms.ports = 24;
      csi_parms.kprime = 1;
      csi_parms.lprime = 0;
      csi_parms.size = 12;
      while (found < 3) {
        if ((b >> fi) & 0x01) {
          k_n[found] = fi << 1;
          found++;
        }
        fi++;
      }
      for (int i = 0; i < csi_parms.size; i++) {
        csi_parms.j[i] = i;
        if (i < 6)
          csi_parms.loverline[i] = l0 + i / 3;
        else
          csi_parms.loverline[i] = l1 + i / 9;
        csi_parms.koverline[i] = k_n[i % 3];
      }
      break;
    case 14:
      csi_parms.ports = 24;
      csi_parms.kprime = 1;
      csi_parms.lprime = 1;
      csi_parms.size = 6;
      while (found < 3) {
        if ((b >> fi) & 0x01) {
          k_n[found] = fi << 1;
          found++;
        }
        fi++;
      }
      for (int i = 0; i < csi_parms.size; i++) {
        csi_parms.j[i] = i;
        if (i < 3)
          csi_parms.loverline[i] = l0;
        else
          csi_parms.loverline[i] = l1;
        csi_parms.koverline[i] = k_n[i % 3];
      }
      break;
    case 15:
      csi_parms.ports = 24;
      csi_parms.kprime = 1;
      csi_parms.lprime = 3;
      csi_parms.size = 3;
      while (found < 3) {
        if ((b >> fi) & 0x01) {
          k_n[found] = fi << 1;
          found++;
        }
        fi++;
      }
      for (int i = 0; i < csi_parms.size; i++) {
        csi_parms.j[i] = i;
        csi_parms.loverline[i] = l0;
        csi_parms.koverline[i] = k_n[i];
      }
      break;
    case 16:
      csi_parms.ports = 32;
      csi_parms.kprime = 1;
      csi_parms.lprime = 0;
      csi_parms.size = 16;
      while (found < 4) {
        if ((b >> fi) & 0x01) {
          k_n[found] = fi << 1;
          found++;
        }
        fi++;
      }
      for (int i = 0; i < csi_parms.size; i++) {
        csi_parms.j[i] = i;
        if (i < 8)
          csi_parms.loverline[i] = l0 + (i >> 2);
        else
          csi_parms.loverline[i] = l1 + (i / 12);
        csi_parms.koverline[i] = k_n[i % 4];
      }
      break;
    case 17:
      csi_parms.ports = 32;
      csi_parms.kprime = 1;
      csi_parms.lprime = 1;
      csi_parms.size = 8;
      while (found < 4) {
        if ((b >> fi) & 0x01) {
          k_n[found] = fi << 1;
          found++;
        }
        fi++;
      }
      for (int i = 0; i < csi_parms.size; i++) {
        csi_parms.j[i] = i;
        if (i < 4)
          csi_parms.loverline[i] = l0;
        else
          csi_parms.loverline[i] = l1;
        csi_parms.koverline[i] = k_n[i % 4];
      }
      break;
    case 18:
      csi_parms.ports = 32;
      csi_parms.kprime = 1;
      csi_parms.lprime = 3;
      csi_parms.size = 4;
      while (found < 4) {
        if ((b >> fi) & 0x01) {
          k_n[found] = fi << 1;
          found++;
        }
        fi++;
      }
      for (int i = 0; i < csi_parms.size; i++) {
        csi_parms.j[i] = i;
        csi_parms.loverline[i] = l0;
        csi_parms.koverline[i] = k_n[i];
      }
      break;
    default:
      AssertFatal(false, "Row %d is not valid for CSI Table 7.4.1.5.3-1\n", row);
  }
  return csi_parms;
}

nr_csi_rs_seq_t nr_csi_rs_sequence(const NR_DL_FRAME_PARMS *frame_parms,
                                   const csi_mapping_parms_t *mapping_parms,
                                   int16_t amp,
                                   int slot,
                                   uint8_t freq_density,
                                   uint16_t scramb_id,
                                   uint8_t power_control_offset_ss,
                                   uint8_t cdm_type)
{
  // rho is 0.5, 1 or 3: 2 rho and 2 alpha are integers
  const int rho2 = 2 * get_csi_rho(freq_density);
  nr_csi_rs_seq_t seq = {
      .map = mapping_parms,
      .cdm_group_size = get_cdm_group_size(cdm_type),
      .beta = get_csi_beta_amplitude(amp, power_control_offset_ss),
      .alpha2 = mapping_parms->ports == 1 ? rho2 : 2 * rho2,
  };
  for (int cdm_id = 0; cdm_id < mapping_parms->size; cdm_id++) {
    seq.kpn[cdm_id] = rho2 * mapping_parms->koverline[cdm_id] / (2 * NR_NB_SC_PER_RB);
    for (int lp = 0; lp <= mapping_parms->lprime; lp++) {
      const int l = mapping_parms->loverline[cdm_id] + lp;
      if (!seq.gold[l])
        seq.gold[l] = nr_gold_csi_rs(frame_parms->N_RB_DL, frame_parms->symbols_per_slot, slot, l, scramb_id);
    }
  }
  return seq;
}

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
                        int first_symbol)
{
  const nr_csi_rs_seq_t seq =
      nr_csi_rs_sequence(frame_parms, phy_csi_parms, amp, slot, freq_density, scramb_id, power_control_offset_ss, cdm_type);
  const int gs = seq.cdm_group_size;
  // resource mapping of TS 38.211 Section 7.4.1.5.3, one RE of a CDM group at a time across the RBs: the port
  // buffers and their symbol rows are 4 KiB aligned, so walking all the REs of one RB at once thrashes a cache set
  // with up to 32 ports x 4 symbols
  for (int ji = 0; ji < phy_csi_parms->size; ji++) {
    for (int lp = 0; lp <= phy_csi_parms->lprime; lp++) {
      for (int kp = 0; kp <= phy_csi_parms->kprime; kp++) {
        const int l = phy_csi_parms->loverline[ji] + lp - first_symbol;
        const int re0 = l * frame_parms->ofdm_symbol_size + phy_csi_parms->koverline[ji] + kp;
        for (int n = start_rb; n < start_rb + nr_of_rbs; n++) {
          if (freq_density <= 1 && freq_density != (n % 2)) // density 0.5: even or odd RBs
            continue;
          const int re = re0 + n * NR_NB_SC_PER_RB;
          const c16_t qpsk = nr_csi_rs_qpsk(&seq, n, ji, kp, lp);
          for (int s = 0; s < gs; s++)
            dataF[s + phy_csi_parms->j[ji] * gs][re] = nr_csi_rs_re(&seq, qpsk, s, kp, lp);
        }
      }
    }
  }
}
