/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include <string.h>
#include <math.h>

#include "PHY/NR_UE_TRANSPORT/pucch_nr.h"
#include "PHY/nr_phy_common/inc/nr_sequences_tables.h"
#include "PHY/nr_phy_common/inc/nr_phy_common.h"
#include "PHY/NR_REFSIG/nr_refsig.h"
#include "common/utils/LOG/log.h"
#include "PHY/NR_UE_TRANSPORT/nr_transport_proto_ue.h"

//#define DEBUG_NR_PSFCH_RX 1

// 12-point IDFT tables (identical to the ones used by the gNB PUCCH0 receiver
// in PHY/NR_TRANSPORT/pucch_rx.c); the copy in defs_nr_common.h is commented out.
static const int16_t idft12_re[12][12] = {
    {23170, 23170, 23170, 23170, 23170, 23170, 23170, 23170, 23170, 23170, 23170, 23170},
    {23170, 20066, 11585, 0, -11585, -20066, -23170, -20066, -11585, 0, 11585, 20066},
    {23170, 11585, -11585, -23170, -11585, 11585, 23170, 11585, -11585, -23170, -11585, 11585},
    {23170, 0, -23170, 0, 23170, 0, -23170, 0, 23170, 0, -23170, 0},
    {23170, -11585, -11585, 23170, -11585, -11585, 23170, -11585, -11585, 23170, -11585, -11585},
    {23170, -20066, 11585, 0, -11585, 20066, -23170, 20066, -11585, 0, 11585, -20066},
    {23170, -23170, 23170, -23170, 23170, -23170, 23170, -23170, 23170, -23170, 23170, -23170},
    {23170, -20066, 11585, 0, -11585, 20066, -23170, 20066, -11585, 0, 11585, -20066},
    {23170, -11585, -11585, 23170, -11585, -11585, 23170, -11585, -11585, 23170, -11585, -11585},
    {23170, 0, -23170, 0, 23170, 0, -23170, 0, 23170, 0, -23170, 0},
    {23170, 11585, -11585, -23170, -11585, 11585, 23170, 11585, -11585, -23170, -11585, 11585},
    {23170, 20066, 11585, 0, -11585, -20066, -23170, -20066, -11585, 0, 11585, 20066}};

static const int16_t idft12_im[12][12] = {{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
                                          {0, 11585, 20066, 23170, 20066, 11585, 0, -11585, -20066, -23170, -20066, -11585},
                                          {0, 20066, 20066, 0, -20066, -20066, 0, 20066, 20066, 0, -20066, -20066},
                                          {0, 23170, 0, -23170, 0, 23170, 0, -23170, 0, 23170, 0, -23170},
                                          {0, 20066, -20066, 0, 20066, -20066, 0, 20066, -20066, 0, 20066, -20066},
                                          {0, 11585, -20066, 23170, -20066, 11585, 0, -11585, 20066, -23170, 20066, -11585},
                                          {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
                                          {0, -11585, 20066, -23170, 20066, -11585, 0, 11585, -20066, 23170, -20066, 11585},
                                          {0, -20066, 20066, 0, -20066, 20066, 0, -20066, 20066, 0, -20066, 20066},
                                          {0, -23170, 0, 23170, 0, -23170, 0, 23170, 0, -23170, 0, 23170},
                                          {0, -20066, -20066, 0, 20066, 20066, 0, -20066, -20066, 0, 20066, 20066},
                                          {0, -11585, -20066, -23170, -20066, -11585, 0, 11585, 20066, 23170, 20066, 11585}};

int8_t nr_ue_decode_psfch0(PHY_VARS_NR_UE *ue,
                           int frame,
                           int slot,
                           int samples_per_slot,
                           c16_t rxdataF[][samples_per_slot],
                           const sl_nr_tx_rx_config_psfch_pdu_t *psfch_pdu)
{
  AssertFatal(ue != NULL && ue->sl != NULL, "PSFCH reception requires an initialized sidelink context\n");
  NR_DL_FRAME_PARMS *frame_parms = &ue->sl->phy.sl_frame_params;
  AssertFatal(samples_per_slot == frame_parms->samples_per_slot_wCP, "Invalid PSFCH receive buffer stride\n");

  int soffset = 0;
  int nr_sequences = 0;
  const uint8_t *mcs;
  AssertFatal(psfch_pdu->bit_len_harq == 0 ||  psfch_pdu->bit_len_harq == 1, "Invalid value for bit_len_harq %d\n", psfch_pdu->bit_len_harq);
  if(psfch_pdu->bit_len_harq == 0){
    mcs = table1_mcs;
    nr_sequences = 1;
  }
  else if(psfch_pdu->bit_len_harq == 1){
    mcs = table1_mcs;
    nr_sequences = 4 >> 1;
  }

  AssertFatal(nr_sequences == 1 || nr_sequences == 2, "nr_sequences must be either 1 or 2, nr_sequences %d (bit_len_harq %d)\n", nr_sequences, psfch_pdu->bit_len_harq);

  LOG_D(PHY, "%s psfch: nr_symbols %d, start_symbol %d, prb_start %d, second_hop_prb %d, group_hop_flag %d, sequence_hop_flag %d, O_ACK %d, O_SR %d, mcs %d, initial_cyclic_shift %d, subcarrier_spacing %d\n",
        __FUNCTION__,
        psfch_pdu->nr_of_symbols,
        psfch_pdu->start_symbol_index,
        psfch_pdu->prb,
        psfch_pdu->second_hop_prb,
        psfch_pdu->group_hop_flag,
        psfch_pdu->sequence_hop_flag,
        psfch_pdu->bit_len_harq,
        0,
        mcs[0],
        psfch_pdu->initial_cyclic_shift,
        frame_parms->numerology_index);

  int cs_ind = nr_pucch0_lut_index(&ue->pucch0_lut, psfch_pdu->hopping_id, frame_parms->numerology_index);
  /* The PSFCH sequence uses the same group and cyclic-shift hopping helpers as PUCCH. */
  uint8_t u[2] = {0}, v[2] = {0};

  int n, i;
  int prb_offset[2] = {psfch_pdu->sl_bwp_start + psfch_pdu->prb, psfch_pdu->sl_bwp_start + psfch_pdu->prb};

  pucch_GroupHopping_t group_hopping = psfch_pdu->group_hop_flag + (psfch_pdu->sequence_hop_flag << 1);
  nr_group_sequence_hopping(group_hopping,
                            psfch_pdu->hopping_id,
                            0,
                            slot,
                            &u[0],
                            &v[0]);
  LOG_D(PHY, "psfch: u %d, v %d\n", u[0], v[0]);

  if (psfch_pdu->freq_hop_flag == 1) {
    nr_group_sequence_hopping(group_hopping,
                              psfch_pdu->hopping_id,
                              1,
                              slot,
                              &u[1],
                              &v[1]);
    LOG_D(PHY, "psfch second hop: u %d, v %d\n", u[1], v[1]);
    prb_offset[1] = psfch_pdu->sl_bwp_start + psfch_pdu->second_hop_prb;
  }

  AssertFatal(psfch_pdu->nr_of_symbols < 3, "nr_of_symbols %d not allowed\n", psfch_pdu->nr_of_symbols);
  uint32_t re_offset[2] = {0};

  const int16_t *x_re[2], *x_im[2];
  x_re[0] = table_5_2_2_2_2_Re[u[0]];
  x_im[0] = table_5_2_2_2_2_Im[u[0]];
  const unsigned second_group = u[psfch_pdu->freq_hop_flag ? 1 : 0];
  x_re[1] = table_5_2_2_2_2_Re[second_group];
  x_im[1] = table_5_2_2_2_2_Im[second_group];

  c64_t xr[frame_parms->nb_antennas_rx][psfch_pdu->nr_of_symbols][12]  __attribute__((aligned(32)));
  int64_t xrtmag = 0, xrtmag_next = 0;
  uint8_t maxpos = 0;
  uint8_t index = 0;
  LOG_D(NR_PHY, "prb_size %d\n", 1);
  int nb_re_psfch = NR_NB_SC_PER_RB;
  int32_t rp[frame_parms->nb_antennas_rx][psfch_pdu->nr_of_symbols][nb_re_psfch];
  memset(rp, 0, sizeof(rp));
  int32_t *tmp_rp = NULL;
  int64_t signal_energy = 0;
  int64_t noise_energy[2] = {0};
  const int guard_symbol = psfch_pdu->start_symbol_index + psfch_pdu->nr_of_symbols;
  if (guard_symbol >= frame_parms->symbols_per_slot)
    return -1;
  // TS 38.211 section 8.2.1: the following SL symbol is a guard, not a second PSFCH symbol.

  for (int l=0; l<psfch_pdu->nr_of_symbols; l++) {
    uint8_t l2 = l + psfch_pdu->start_symbol_index;

    // rxdataF is FFT shifted by nr_slot_fep(), matching nr_generate_pucch0() on TX
    re_offset[l] = 12 * prb_offset[l];

    for (int aa = 0; aa < frame_parms->nb_antennas_rx; aa++) {
      LOG_D(NR_PHY, "soffset %i, soffset + l2*frame_parms->ofdm_symbol_size %i %i re_offset[%d] %i\n",
           soffset, soffset + l2*frame_parms->ofdm_symbol_size,
           (soffset + l2*frame_parms->ofdm_symbol_size + nb_re_psfch), l, re_offset[l]);
      for (int z = soffset + l2*frame_parms->ofdm_symbol_size + re_offset[l]; z < (soffset + l2*frame_parms->ofdm_symbol_size + re_offset[l] + nb_re_psfch); z++)
        LOG_D(NR_PHY, "%4d.%2d z %d rxdataF (%d,%d)\n", frame, slot, z, rxdataF[aa][z].r, rxdataF[aa][z].i);
      tmp_rp = (int32_t *)&rxdataF[aa][soffset + l2 * frame_parms->ofdm_symbol_size];
      if(re_offset[l] + nb_re_psfch > frame_parms->ofdm_symbol_size) {
        int neg_length = frame_parms->ofdm_symbol_size - re_offset[l];
        int pos_length = nb_re_psfch - neg_length;
        memcpy((void*)rp[aa][l], (void*)&tmp_rp[re_offset[l]], neg_length*sizeof(int32_t));
        memcpy((void*)&rp[aa][l][neg_length], (void*)tmp_rp, pos_length*sizeof(int32_t));
      }
      else
        memcpy((void*)rp[aa][l], (void*)&tmp_rp[re_offset[l]], nb_re_psfch*sizeof(int32_t));

      c16_t *r = (c16_t*)&rp[aa][l];
      signal_energy += signal_energy_nodc(r, nb_re_psfch);
      const c16_t *guard = &rxdataF[aa][guard_symbol * frame_parms->ofdm_symbol_size];
      c16_t noise[NR_NB_SC_PER_RB];
      for (int re = 0; re < NR_NB_SC_PER_RB; re++)
        noise[re] = guard[(re_offset[l] + re) % frame_parms->ofdm_symbol_size];
      noise_energy[l] += signal_energy_nodc(noise, NR_NB_SC_PER_RB);

      for (n=0; n<nb_re_psfch; n++) {
        xr[aa][l][n].r = (int32_t)x_re[l][n] * r[n].r + (int32_t)x_im[l][n] * r[n].i;
        xr[aa][l][n].i = (int32_t)x_re[l][n] * r[n].i - (int32_t)x_im[l][n] * r[n].r;
#ifdef DEBUG_NR_PSFCH_RX
        LOG_I(NR_PHY, "x (%d,%d), r%d.%d (%d,%d), xr (%lld,%lld)\n",
               x_re[l][n], x_im[l][n], l2, re_offset[l], r[n].r, r[n].i, xr[aa][l][n].r, xr[aa][l][n].i);
#endif

      }
    }
  }

  int seq_index = 0;
  int64_t temp;

  for(i=0; i<nr_sequences; i++) {
    c64_t corr[frame_parms->nb_antennas_rx][2];
    for (int aa=0; aa<frame_parms->nb_antennas_rx; aa++) {
      for (int l=0; l<psfch_pdu->nr_of_symbols; l++) {
        seq_index = (psfch_pdu->initial_cyclic_shift+
                     mcs[i]+
                     ue->pucch0_lut.lut[cs_ind][slot][l+psfch_pdu->start_symbol_index])%12;
#ifdef DEBUG_NR_PSFCH_RX
        LOG_I(NR_PHY, "PSFCH symbol %d seq %d, seq_index %d, mcs %d , slot %d, cs_ind %d\n",
              l, i, seq_index, mcs[i], slot, cs_ind);
#endif
        corr[aa][l] = (c64_t){0};
        for (n = 0; n < 12; n++) {
          corr[aa][l].r += xr[aa][l][n].r * idft12_re[seq_index][n] + xr[aa][l][n].i * idft12_im[seq_index][n];
          corr[aa][l].i += xr[aa][l][n].r * idft12_im[seq_index][n] - xr[aa][l][n].i * idft12_re[seq_index][n];
        }
        corr[aa][l].r >>= 31;
        corr[aa][l].i >>= 31;
      }
    }
    LOG_D(PHY,"PSFCH IDFT[%d/%d] = (%ld,%ld)=>%f\n",
          mcs[i], seq_index, corr[0][0].r, corr[0][0].i,
          10*log10((double)squaredMod(corr[0][0])));
    if (psfch_pdu->nr_of_symbols == 2)
       LOG_D(PHY,"PSFCH 2nd symbol IDFT[%d/%d] = (%ld,%ld)=>%f\n",
             mcs[i], seq_index, corr[0][1].r, corr[0][1].i,
             10*log10((double)squaredMod(corr[0][1])));
    if (psfch_pdu->freq_hop_flag == 0) {
       if (psfch_pdu->nr_of_symbols == 1) {// non-coherent correlation
          temp = 0;
          for (int aa=0; aa<frame_parms->nb_antennas_rx; aa++)
            temp += squaredMod(corr[aa][0]);
        } else {
          temp = 0;
          for (int aa=0; aa<frame_parms->nb_antennas_rx; aa++) {
            c64_t corr2;
            csum(corr2, corr[aa][0], corr[aa][1]);
            // coherent combining of 2 symbols and then complex modulus for single-frequency case
            temp += corr2.r*corr2.r + corr2.i*corr2.i;
          }
        }
    } else if (psfch_pdu->freq_hop_flag == 1) {
      // full non-coherent combining of 2 symbols for frequency-hopping case
      temp = 0;
      for (int aa=0; aa<frame_parms->nb_antennas_rx; aa++)
        temp += squaredMod(corr[aa][0]) + squaredMod(corr[aa][1]);
    }
    else AssertFatal(1==0,"shouldn't happen\n");
    LOG_D(PHY, "Sequence %d temp %ld vs. xrtmag %ld xrtmag_next %ld, slot %d rx atnennas %u\n",
          i, temp, xrtmag, xrtmag_next, slot, frame_parms->nb_antennas_rx);
    if (temp > xrtmag) {
      xrtmag_next = xrtmag;
      xrtmag = temp;
      LOG_D(PHY,"Sequence %d xrtmag %ld xrtmag_next %ld, slot %d\n", i, xrtmag, xrtmag_next, slot);
      maxpos = i;
    }
    else if (temp > xrtmag_next)
      xrtmag_next = temp;
  }

#ifdef DEBUG_NR_PSFCH_RX
  LOG_D(NR_PHY, "PSFCH: maxpos %d\n", maxpos);
#endif
  index = maxpos;
  signal_energy /= psfch_pdu->nr_of_symbols * frame_parms->nb_antennas_rx;
  int max_n0 = 0;
  for (int l = 0; l < psfch_pdu->nr_of_symbols; l++) {
    const int n0 = dB_fixed(max(1, noise_energy[l] / frame_parms->nb_antennas_rx));
    max_n0 = max(max_n0, n0);
  }
  const int psfch_power_dBtimes10 = 10 * dB_fixed(signal_energy);
  const int SNRtimes10 = psfch_power_dBtimes10 - 10 * max_n0;
  // Use the PUCCH format 0 DTX threshold in 0.1 dB units.
  const int psfch_dtx_threshold = 100;
  if (signal_energy == 0 || (nr_sequences > 1 && SNRtimes10 < psfch_dtx_threshold))
    return -1;
  uint8_t ack_nack = !(index & 0x01);
  return ack_nack;
}
