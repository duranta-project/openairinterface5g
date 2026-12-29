/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/**********************************************************************
*
* FILENAME    :  sss_nr.c
*
* MODULE      :  Functions for secundary synchronisation signal
*
* DESCRIPTION :  generation of sss
*                3GPP TS 38.211 7.4.2.3 Secondary synchronisation signal
*
************************************************************************/

#include <stdio.h>
#include <assert.h>
#include <errno.h>

#include "PHY/defs_nr_UE.h"
#include "PHY/MODULATION/modulation_UE.h"
#include "PHY/NR_REFSIG/ss_pbch_nr.h"

#define DEFINE_VARIABLES_SSS_NR_H
#include "PHY/NR_REFSIG/sss_nr.h"
#undef DEFINE_VARIABLES_SSS_NR_H

/*******************************************************************
*
* NAME :         init_context_sss_nr
*
* PARAMETERS :   N_ID_2 : element 2 of physical layer cell identity
*                value : { 0, 1, 2 }
*
* RETURN :       generate binary sss sequence (this is a m-sequence)
*                d_sss is a third dimension array depending on
*                Cell identity elements:
*                - N_ID_1 : value from 0 to 335
*                - N_ID_2 : value from 0 to 2
*
* DESCRIPTION :  3GPP TS 38.211 7.4.2.3 Secundary synchronisation signal
*                Sequence generation
*
*********************************************************************/

static void init_context_sss_nr(int N_ID_2, int start_nid1, int nb_nid1, int16_t d_sss[nb_nid1][LENGTH_SSS_NR])
{
  const int INITIAL_SSS_NR = 7;
  int16_t x0[LENGTH_SSS_NR] = {1, 0, 0, 0, 0, 0, 0};
  int16_t x1[LENGTH_SSS_NR] = {1, 0, 0, 0, 0, 0, 0};

  for (int i = 0; i < LENGTH_SSS_NR - INITIAL_SSS_NR; i++) {
    x0[i + INITIAL_SSS_NR] = (x0[i + 4] + x0[i]) % 2;
    x1[i + INITIAL_SSS_NR] = (x1[i + 1] + x1[i]) % 2;
  }

  for (int i = 0; i < nb_nid1; i++) {
    int N_ID_1 = start_nid1 + i;
    int m0 = 15 * (N_ID_1 / 112) + (5 * N_ID_2);
    int m1 = N_ID_1 % 112;
    for (int n = 0; n < LENGTH_SSS_NR; n++)
      d_sss[i][n] = (1 - 2 * x0[(n + m0) % LENGTH_SSS_NR]) * (1 - 2 * x1[(n + m1) % LENGTH_SSS_NR]);
  }
}

// #define DEBUG_SSS_NR
// #define DEBUG_PLOT_SSS

/*******************************************************************
*
* NAME :         pss_ch_est
*
* PARAMETERS :   none
*
* RETURN :       none
*
* DESCRIPTION :  pss channel estimation
*
*********************************************************************/

static void pss_ch_est_nr(int nb_antennas_rx,
                          int nid2,
                          c16_t pss_ext[nb_antennas_rx][LENGTH_PSS_NR],
                          c16_t sss_ext[nb_antennas_rx][LENGTH_SSS_NR],
                          c16_t sss_comp[LENGTH_SSS_NR])
{
  int16_t pss[LENGTH_PSS_NR];
  generate_pss_nr(nid2, pss);
  for (int aarx = 0; aarx < nb_antennas_rx; aarx++) {
    c16_t *sss_ext2 = sss_ext[aarx];
    c16_t *pss_ext2 = pss_ext[aarx];
    for (int i = 0; i < LENGTH_PSS_NR; i++) {
      // This is H*(PSS) = R* \cdot PSS
      const c16_t tmp = (c16_t){pss_ext2[i].r * pss[i], -pss_ext2[i].i * pss[i]};
      const int32_t amp = squaredMod(tmp);
      const int shift = log2_approx(amp) / 2;
      // This is R(SSS) \cdot H*(PSS)
      const c16_t new_sss = c16mulShift(tmp, sss_ext2[i], shift);
      sss_comp[i] = c16add(sss_comp[i], new_sss);
    }
  }
}

// Average the PSS channel over the central tone and up to three neighbours on either side.
// Use a common scale so that a weak antenna does not get the same weight as a strong one.
static void combine_sss(int nb_antennas_rx,
                        int nid2,
                        const c16_t pss_ext[nb_antennas_rx][LENGTH_PSS_NR],
                        const c16_t sss_ext[nb_antennas_rx][LENGTH_SSS_NR],
                        c16_t sss_comp[LENGTH_SSS_NR])
{
  int16_t pss[LENGTH_PSS_NR];
  generate_pss_nr(nid2, pss);
  c64_t sum[LENGTH_SSS_NR] = {};
  for (int a = 0; a < nb_antennas_rx; a++) {
    for (int i = 0; i < LENGTH_SSS_NR; i++) {
      c32_t h = {};
      for (int k = cmax(0, i - 3); k <= cmin(LENGTH_PSS_NR - 1, i + 3); k++) {
        h.r += pss[k] * pss_ext[a][k].r;
        h.i += pss[k] * pss_ext[a][k].i;
      }
      const c16_t y = sss_ext[a][i];
      sum[i].r += (int64_t)h.r * y.r + (int64_t)h.i * y.i;
      sum[i].i += (int64_t)h.r * y.i - (int64_t)h.i * y.r;
    }
  }

  int64_t peak = 0;
  for (int i = 0; i < LENGTH_SSS_NR; i++)
    peak = cmax(peak, cmax(llabs(sum[i].r), llabs(sum[i].i)));
  const int shift = cmax(0, log2_approx64(peak) - 14);
  for (int i = 0; i < LENGTH_SSS_NR; i++)
    sss_comp[i] = (c16_t){sum[i].r >> shift, sum[i].i >> shift};
}

/*******************************************************************
 *
 * NAME :         pss_sss_extract_nr
 *
 * PARAMETERS :   none
 *
 * RETURN :       none
 *
 * DESCRIPTION : it allows extracting sss from samples buffer
 *
 *********************************************************************
 */

static void pss_sss_extract_nr(
    nr_sss_params_t *params,
    c16_t pss_ext[params->nb_antennas_rx][LENGTH_PSS_NR],
    c16_t sss_ext[params->nb_antennas_rx][LENGTH_SSS_NR],
    const c16_t rxdataF[NR_N_SYMBOLS_SSB][params->nb_antennas_rx]
                       [params->ofdm_symbol_size]) // add flag to indicate extracting only PSS, only SSS, or both
{
  AssertFatal(params->nb_antennas_rx > 0, "nb antennas as sss_ext is not set to any value\n");
  const int pss_symbol = 0;
  const int sss_symbol = SSS_SYMBOL_NB - PSS_SYMBOL_NB;
  const unsigned int k = params->ssb_start_subcarrier + PSS_SSS_SUB_CARRIER_START;

  for (int aarx = 0; aarx < params->nb_antennas_rx; aarx++) {
    memcpy(pss_ext[aarx], &rxdataF[pss_symbol][aarx][k], LENGTH_PSS_NR * sizeof(c16_t));
    memcpy(sss_ext[aarx], &rxdataF[sss_symbol][aarx][k], LENGTH_SSS_NR * sizeof(c16_t));
  }
}

static bool skip_pci(int Nid1, int Nid2, const uint16_t *exclude_nid_cells, int num_exclude_nid_cells)
{
  int current_pci = Nid2 + (3 * Nid1);
  for (int i = 0; i < num_exclude_nid_cells; i++) {
    if (current_pci == exclude_nid_cells[i]) {
      return true;
    }
  }
  return false;
}

/*******************************************************************
 *
 * NAME :         rx_sss_nr
 *
 * PARAMETERS :   none
 *
 * RETURN :       Set Nid_cell in ue context, return true if cell detected
 *
 * DESCRIPTION :  Determine element Nid1 of cell identity
 *                so Nid_cell in ue context is set according to Nid1 & Nid2
 *
 *********************************************************************/
sss_detection_result_t rx_sss_nr(nr_sss_params_t *params,
                                 pss_detection_result_t *pss,
                                 int target_Nid_cell,
                                 c16_t rxdataF[NR_N_SYMBOLS_SSB][params->nb_antennas_rx][params->ofdm_symbol_size])
{
  c16_t pss_ext[params->nb_antennas_rx][LENGTH_PSS_NR];
  c16_t sss_ext[params->nb_antennas_rx][LENGTH_SSS_NR];
  pss_sss_extract_nr(params, pss_ext, sss_ext, rxdataF); /* subframe */
  const int Nid2 = pss->nid2;
  AssertFatal(Nid2 >= 0 && Nid2 < NUMBER_PSS_SEQUENCE, "Wrong nid2: %d\n", Nid2);

#ifdef DEBUG_PLOT_SSS
  write_output("rxsig0.m","rxs0",&ue->common_vars.rxdata[0][0],ue->frame_parms.samples_per_subframe,1,1);
  write_output("rxdataF0_pss.m","rxF0_pss",&ue->common_vars.rxdataF[0][0],frame_parms->ofdm_symbol_size,1,1);
  write_output("rxdataF0_sss.m","rxF0_sss",&ue->common_vars.rxdataF[0][(SSS_SYMBOL_NB-PSS_SYMBOL_NB)*frame_parms->ofdm_symbol_size],frame_parms->ofdm_symbol_size,1,1);
  write_output("pss_ext.m", "pss_ext", pss_ext, LENGTH_PSS_NR, 1, 1);
#endif

  // get conjugated channel estimate from PSS, H* = R* \cdot PSS
  // and do channel estimation and compensation based on PSS
  c16_t sss_comp[LENGTH_SSS_NR] = {};
  if (params->symbol_duration)
    combine_sss(params->nb_antennas_rx, Nid2, pss_ext, sss_ext, sss_comp);
  else
    pss_ch_est_nr(params->nb_antennas_rx, Nid2, pss_ext, sss_ext, sss_comp);

  int nid1_start = 0;
  int nb_nid1 = NUMBER_SSS_SEQUENCE;
  if (target_Nid_cell != -1) {
    if (target_Nid_cell % NUMBER_PSS_SEQUENCE != Nid2) {
      LOG_E(PHY, "calling sss detection with incoherent context %d, %d\n", Nid2, target_Nid_cell);
    } else {
      nid1_start = target_Nid_cell / NUMBER_PSS_SEQUENCE;
      nb_nid1 = 1;
    }
  }

  int16_t d_sss[nb_nid1][LENGTH_SSS_NR];
  init_context_sss_nr(Nid2, nid1_start, nb_nid1, d_sss);

  // the phase has been compensated according to PSS detected
  // A more accurate phase can be computed with SSS signal, we try phase angle around the PSS phase
  const int phase_to_try[] = {0, 2, -2, 4, -4, 6, -6, 8, -8, 10, -10, 12, -12, 14, -14};

  // now do the SSS detection based on the precomputed sequences
  int Nid1 = -1;
  int64_t max_metric = 0;
  sss_detection_result_t res = {};
  int64_t base_power = 0;
  for (int i = 0; i < LENGTH_SSS_NR; i++) {
    base_power += squaredMod(sss_comp[i]);
  }
  base_power = sqrt(base_power);
  if (base_power == 0) {
    LOG_W(PHY, "SSS detection on a null signal skipping it\n");
    base_power = INT64_MAX;
  }

  // Correlate each real SSS sequence once. Each component sums 127 signed 16-bit samples.
  c32_t corr[nb_nid1];
  for (int n = 0; n < nb_nid1; n++) {
    c32_t sum = {};
    if (!skip_pci(nid1_start + n, Nid2, params->exclude_nid_cells, params->num_exclude_nid_cells)) {
      for (int i = 0; i < LENGTH_SSS_NR; i++) {
        sum.r += d_sss[n][i] * sss_comp[i].r;
        sum.i += d_sss[n][i] * sss_comp[i].i;
      }
    }
    corr[n] = sum;
  }

  for (int idx = 0; idx < sizeofArray(phase_to_try); idx++) { // phase offset between PSS and SSS

    const float angle = M_PI / 3 / 15 * phase_to_try[idx];
    const c64_t rot = (c64_t){round(cos(angle) * INT16_MAX), round(sin(angle) * INT16_MAX)};
    for (int n = 0; n < nb_nid1; n++) { // all possible Nid1 values
      const int64_t metric = rot.r * corr[n].r - rot.i * corr[n].i;
      if (metric > max_metric) {
        max_metric = metric;
        Nid1 = nid1_start + n;
        res.phase = idx;
      }
#ifdef DEBUG_SSS_NR
      LOG_I(PHY,
            "(phase,Nid1) (%.02f,%d), metric  %ld/%ld = %ld, max %ld, phase_max %d \n",
            angle,
            nid1_start + n,
            metric,
            base_power,
            metric / base_power,
            max_metric / base_power,
            res.phase);
#endif
    }
    // A residual frequency offset can rotate the correct cell's SSS away from the first projection.
    if (!params->symbol_duration && max_metric / base_power >= SSS_METRIC_FLOOR_NR)
      break;
  }

  if (max_metric / base_power < SSS_METRIC_FLOOR_NR) {
    LOG_D(PHY,
          "Failed to detect SSS after PSS, metric of SSS %ld, threshold to consider SSS valid %d, detected PCI: %d\n",
          max_metric,
          SSS_METRIC_FLOOR_NR,
          res.nid_cell);
    res.success = false;
    return res;
  } else {
    res.nid_cell = Nid2 + NUMBER_PSS_SEQUENCE * Nid1;
    res.success = true;
  }

  LOG_D(PHY, "Nid2 %d Nid1 %d metric %ld, phase_max %d \n", Nid2, Nid1, max_metric, res.phase);
  const c32_t sig_sum = corr[Nid1 - nid1_start];
  const double phase = atan2(sig_sum.i, sig_sum.r);
  // PSS and SSS are separated by two ordinary OFDM symbols, including their cyclic prefixes.
  if (params->symbol_duration)
    res.freq_offset = lround(phase / (4 * M_PI * params->symbol_duration));
  else
    res.freq_offset = (int)(phase / M_PI / 4.3 * params->subcarrier_spacing);
  const double ffo_sss = (double)res.freq_offset / params->subcarrier_spacing;

  double ffo_pss = (double)pss->freq_offset / params->subcarrier_spacing;
  LOG_D(NR_PHY,
        "SSS detected, PCI: %d, ffo_pss %f (%.0f Hz), ffo_sss %f (%d Hz),  ffo_pss+ffo_sss %f (%.0f Hz)\n",
        res.nid_cell,
        ffo_pss,
        ffo_pss * params->subcarrier_spacing,
        ffo_sss,
        res.freq_offset,
        ffo_pss + ffo_sss,
        (ffo_pss + ffo_sss) * params->subcarrier_spacing);
  return res;
}

void sl_generate_sss(SL_NR_UE_INIT_PARAMS_t *sl_init_params, uint16_t slss_id, uint16_t scaling)
{
  int i = 0;
  int m0, m1;
  int n_sl_id1, n_sl_id2;
  int16_t *sl_sss = sl_init_params->sl_sss[slss_id];
  int16_t *sl_sss_for_sync = sl_init_params->sl_sss_for_sync[slss_id];

  int16_t x0[SL_NR_SSS_SEQUENCE_LENGTH], x1[SL_NR_SSS_SEQUENCE_LENGTH];
  const int x_initial[7] = {1, 0, 0, 0, 0, 0, 0};

  n_sl_id1 = slss_id % 336;
  n_sl_id2 = slss_id / 336;


#ifdef SL_DEBUG_INIT
  printf("SIDELINK: SSS Generation with slss_id:%d, N_SL_id1:%d, N_SL_id2:%d\n", slss_id, n_sl_id1, n_sl_id2);
#endif

  for (i = 0; i < 7; i++) {
    x0[i] = x_initial[i];
    x1[i] = x_initial[i];
  }

  for (i = 0; i < SL_NR_SSS_SEQUENCE_LENGTH - 7; i++) {
    x0[i + 7] = (x0[i + 4] + x0[i]) % 2;
    x1[i + 7] = (x1[i + 1] + x1[i]) % 2;
  }

  m0 = 15 * (n_sl_id1 / 112) + (5 * n_sl_id2);
  m1 = n_sl_id1 % 112;

  for (i = 0; i < SL_NR_SSS_SEQUENCE_LENGTH; i++) {
    sl_sss_for_sync[i] = (1 - 2 * x0[(i + m0) % SL_NR_SSS_SEQUENCE_LENGTH]) * (1 - 2 * x1[(i + m1) % SL_NR_SSS_SEQUENCE_LENGTH]);
    sl_sss[i] = sl_sss_for_sync[i] * scaling;

#ifdef SL_DEBUG_INIT_DATA
    printf("m0:%d, m1:%d, sl_sss_for_sync[%d]:%d, sl_sss[%d]:%d\n", m0, m1, i, sl_sss_for_sync[i], i, sl_sss[i]);
#endif
  }

#ifdef SL_DUMP_PSBCH_TX_SAMPLES
  LOG_M("sl_sss_seq.m", "sl_sss", (void *)sl_sss, SL_NR_SSS_SEQUENCE_LENGTH, 1, 0);
  LOG_M("sl_sss_forsync_seq.m", "sl_sss_for_sync", (void *)sl_sss_for_sync, SL_NR_SSS_SEQUENCE_LENGTH, 1, 0);
#endif
}
