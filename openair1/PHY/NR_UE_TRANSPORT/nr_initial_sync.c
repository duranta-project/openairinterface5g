/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/*!
 * \brief Routines for initial UE synchronization procedure (PSS,SSS,PBCH and frame format detection)
 */
#include "PHY/defs_nr_UE.h"
#include "PHY/MODULATION/modulation_UE.h"
#include "nr_transport_proto_ue.h"
#include "PHY/NR_UE_ESTIMATION/nr_estimation.h"
#include "SCHED_NR_UE/defs.h"
#include "common/utils/nr/nr_common.h"

#include <math.h>

#include "PHY/NR_REFSIG/pss_nr.h"
#include "PHY/NR_REFSIG/sss_nr.h"
#include "PHY/NR_REFSIG/nr_refsig.h"
#include "PHY/MODULATION/nr_modulation.h"
#include "PHY/TOOLS/tools_defs.h"
#include "nr-uesoftmodem.h"
#include "nfapi/open-nFAPI/nfapi/public_inc/fapi_nr_ue_interface.h"

//#define DEBUG_INITIAL_SYNCH
#define DUMP_PBCH_CH_ESTIMATES 0

// structure used for multiple SSB detection
typedef struct NR_UE_SSB {
  uint i_ssb; // i_ssb between 0 and 7 (it corresponds to ssb_index only for Lmax=4,8)
  uint n_hf; // n_hf = 0,1 for Lmax =4 or n_hf = 0 for Lmax =8,64
  double metric; // metric to order SSB hypothesis
} NR_UE_SSB;

static int ssb_sort(const void *a, const void *b)
{
  return ((NR_UE_SSB *)b)->metric - ((NR_UE_SSB *)a)->metric;
}

// During initial sync use one channel estimate per group of four tones, each containing one DM-RS.
// Weight nearby pilots more heavily. Do not average across the SSS in the middle PBCH symbol.
static void estimate_pbch_channel(int symbol, int nid, const uint32_t *gold, const c16_t *rx, c16_t *ch)
{
  c16_t pilot[3 * NR_PBCH_NUM_RB];
  nr_pbch_dmrs_rx(symbol, gold, pilot, false);
  const int groups = symbol == 1 ? 2 : 1;
  const int count = 3 * (symbol == 1 ? 4 : NR_PBCH_NUM_RB);
  const int shift = nid % 4;
  for (int g = 0; g < groups; g++) {
    const int start = g * (NR_PBCH_NUM_RB - 4) * NR_NB_SC_PER_RB;
    c32_t ls[3 * NR_PBCH_NUM_RB];
    for (int i = 0; i < count; i++)
      ls[i] = c32x16maddShift(pilot[g * count + i], rx[start + 4 * i + shift], (c32_t){}, 6);

    // The triangular weights fall to zero four pilot spacings away. Their sum is at most 64,
    // so the weighted sum of the Q15 products shifted by six fits in a signed 32-bit component.
    for (int i = 0; i < count; i++) {
      c32_t sum = {};
      int scale = 0;
      for (int j = cmax(0, i - 4); j <= cmin(count - 1, i + 4); j++) {
        const int weight = cmax(0, 16 - abs(4 * (j - i) + shift - 2));
        sum.r += weight * ls[j].r;
        sum.i += weight * ls[j].i;
        scale += weight << 9;
      }
      const c16_t h = {saturate_int16((sum.r + (sum.r < 0 ? -scale / 2 : scale / 2)) / scale),
                       saturate_int16((sum.i + (sum.i < 0 ? -scale / 2 : scale / 2)) / scale)};
      ch[start / 4 + i] = h;
    }
  }
}

// Use the measured correlation between the two outer PBCH symbols to rotate and
// weight the other estimate. Unequal power or changing paths reduce its weight.
static c16_t pbch_symbol_weight(const c16_t *first, const c16_t *last)
{
  c64_t sum = {};
  int64_t power = 0;
  for (int k = 0; k < 3 * NR_PBCH_NUM_RB; k++) {
    sum = c64x16maddConjShift(first[k], last[k], sum, 0);
    power += (int64_t)first[k].r * first[k].r + (int64_t)first[k].i * first[k].i;
    power += (int64_t)last[k].r * last[k].r + (int64_t)last[k].i * last[k].i;
  }
  if (!power)
    return (c16_t){};
  // In Q14 the other symbol gets at most half the weight since 2 * |cross| <= total power.
  const double scale = 16384.0 / power;
  return (c16_t){lround(scale * sum.r), lround(scale * sum.i)};
}

static c16_t average_pbch_channel(c16_t x, c16_t y, c16_t weight, int own)
{
  const c32_t z = c32x16maddShift(weight, y, (c32_t){own * x.r, own * x.i}, 0);
  return (c16_t){saturate_int16((z.r + 8192) >> 14), saturate_int16((z.i + 8192) >> 14)};
}

// PSS and SSS are two symbols apart. Two possible phase increments differ by pi.
// Only change the estimate when both odd PBCH symbols support the other increment.
static int resolve_sss_offset(const NR_DL_FRAME_PARMS *fp,
                              int nid,
                              int start,
                              const c16_t rx[][fp->ofdm_symbol_size],
                              const c16_t h[2][fp->nb_antennas_rx][3 * NR_PBCH_NUM_RB],
                              int offset)
{
  int16_t pss[LENGTH_PSS_NR];
  generate_pss_nr(nid % NUMBER_PSS_SEQUENCE, pss);
  c64_t cross[2] = {};
  for (int a = 0; a < fp->nb_antennas_rx; a++) {
    for (int i = 0; i < LENGTH_PSS_NR; i++) {
      const int k = PSS_SSS_SUB_CARRIER_START + i;
      for (int j = 0; j < 2; j++) {
        const c64_t z = c64x16maddConjShift(rx[a][start + k], h[j][a][k / 4], (c64_t){}, 0);
        cross[j].r += pss[i] * z.r;
        cross[j].i += pss[i] * z.i;
      }
    }
  }

  const double symbol_time = (fp->ofdm_symbol_size + fp->nb_prefix_samples) / (fp->samples_per_subframe * 1000.0);
  const double phase = 2 * M_PI * offset * symbol_time;
  if ((!cross[0].r && !cross[0].i) || cross[1].r * cos(3 * phase) + cross[1].i * sin(3 * phase) >= 0)
    return offset;
  const double delta = atan2(cross[0].i, cross[0].r) - phase;
  if (fabs(delta) <= M_PI / 2 || fabs(delta) >= 3 * M_PI / 2)
    return offset;
  return offset + lround(copysign(0.5 / symbol_time, delta));
}

static bool detect_pbch(int *sss_offset,
                        const UE_nr_rxtx_proc_t *proc,
                        const NR_DL_FRAME_PARMS *frame_parms,
                        int Nid_cell,
                        int pbch_initial_symbol,
                        int ssb_start_subcarrier,
                        int *half_frame_bit,
                        int *ssb_index,
                        int *symbol_offset,
                        fapiPbch_t *result,
                        const c16_t rxdataF[NR_N_SYMBOLS_SSB][frame_parms->nb_antennas_rx][frame_parms->ofdm_symbol_size])
{
  const int N_L = (frame_parms->Lmax == 4) ? 4 : 8;
  const int N_hf = (frame_parms->Lmax == 4) ? 2 : 1;
  NR_UE_SSB best_ssb[N_L * N_hf];
  NR_UE_SSB *current_ssb = best_ssb;
  // loops over possible pbch dmrs cases to retrieve best estimated i_ssb (and n_hf for Lmax=4) for multiple ssb detection
  for (int hf = 0; hf < N_hf; hf++) {
    for (int l = 0; l < N_L; l++) {
      // computing correlation between received DMRS symbols and transmitted sequence for current i_ssb and n_hf
      cd_t cumul = {0};
      for (int i = pbch_initial_symbol; i < pbch_initial_symbol + 3; i++) {
        c32_t meas = nr_pbch_dmrs_correlation(frame_parms,
                                              i,
                                              i - pbch_initial_symbol,
                                              Nid_cell,
                                              ssb_start_subcarrier,
                                              nr_gold_pbch(frame_parms->Lmax, Nid_cell, hf, l),
                                              rxdataF[i]);
        csum(cumul, cumul, meas);
      }
      *current_ssb = (NR_UE_SSB){.i_ssb = l, .n_hf = hf, .metric = squaredMod(cumul)};
      current_ssb++;
    }
  }
  qsort(best_ssb, N_L * N_hf, sizeof(NR_UE_SSB), ssb_sort);

  const int nb_ant = frame_parms->nb_antennas_rx;
  const int estimateSz = frame_parms->ofdm_symbol_size;
  for (NR_UE_SSB *ssb = best_ssb; ssb < best_ssb + N_L * N_hf; ssb++) {
    // computing channel estimation for selected best ssb
    int16_t pbch_e_rx[NR_POLAR_PBCH_E];
    c16_t h[2][nb_ant][3 * NR_PBCH_NUM_RB];

    // Retain the uncombined estimates for resolve_sss_offset().
    c16_t weight[nb_ant];
    int self_weight[nb_ant];
    const uint32_t *gold = NULL;
    if (sss_offset) {
      gold = nr_gold_pbch(frame_parms->Lmax, Nid_cell, ssb->n_hf, ssb->i_ssb);
      for (int a = 0; a < nb_ant; a++) {
        for (int j = 0; j < 2; j++)
          estimate_pbch_channel(2 * j, Nid_cell, gold, rxdataF[pbch_initial_symbol + 2 * j][a] + ssb_start_subcarrier, h[j][a]);
        weight[a] = pbch_symbol_weight(h[0][a], h[1][a]);
        self_weight[a] = 16384 - lround(hypot(weight[a].r, weight[a].i));
      }
    }

    uint8_t log2_maxh = 0;
    for (int i = pbch_initial_symbol; i < pbch_initial_symbol + 3; i++) {
      __attribute__((aligned(32))) c16_t dl_ch_estimates[nb_ant][estimateSz];
      if (sss_offset)
        memset(dl_ch_estimates, 0, sizeof(dl_ch_estimates));
      for (int aarx = 0; aarx < nb_ant; aarx++) {
        if (sss_offset) {
          const int symbol = i - pbch_initial_symbol;
          c16_t middle[3 * NR_PBCH_NUM_RB] = {};
          if (symbol == 1)
            estimate_pbch_channel(symbol, Nid_cell, gold, rxdataF[i][aarx] + ssb_start_subcarrier, middle);
          const int j = symbol / 2;
          const c16_t rotation = j ? weight[aarx] : c16conj(weight[aarx]);
          for (int k = 0; k < 3 * NR_PBCH_NUM_RB; k++) {
            const c16_t h_avg =
                symbol == 1 ? middle[k] : average_pbch_channel(h[j][aarx][k], h[1 - j][aarx][k], rotation, self_weight[aarx]);
            for (int t = 0; t < 4; t++)
              dl_ch_estimates[aarx][4 * k + t] = h_avg;
          }
          continue;
        }
        nr_pbch_channel_estimation(frame_parms,
                                   NULL,
                                   dl_ch_estimates[aarx],
                                   proc,
                                   i - pbch_initial_symbol,
                                   ssb->i_ssb,
                                   ssb->n_hf,
                                   ssb_start_subcarrier,
                                   rxdataF[i][aarx],
                                   false,
                                   Nid_cell);
      }
      if (DUMP_PBCH_CH_ESTIMATES) {
        char varName[30] = "";
        snprintf(varName, sizeof(varName), "pbch_ch_estimates_symbol_%d", i);
        LOG_MM("pbch_ch_estimates", varName, dl_ch_estimates, nb_ant * estimateSz, 1, 1);
      }
      nr_generate_pbch_llr(NULL,
                           proc,
                           frame_parms,
                           i,
                           ssb->i_ssb,
                           Nid_cell,
                           ssb_start_subcarrier,
                           rxdataF[i],
                           dl_ch_estimates,
                           pbch_e_rx,
                           &log2_maxh);
    }

    if (0
        == nr_pbch_decode(NULL,
                          frame_parms,
                          proc,
                          ssb->i_ssb,
                          Nid_cell,
                          pbch_e_rx,
                          half_frame_bit,
                          ssb_index,
                          symbol_offset,
                          result)) {
      if (sss_offset)
        *sss_offset = resolve_sss_offset(frame_parms, Nid_cell, ssb_start_subcarrier, rxdataF[0], h, *sss_offset);
      LOG_A(PHY, "Initial sync: pbch decoded sucessfully, ssb index %d\n", *ssb_index);
      return true;
    }
  }

  LOG_W(PHY, "Initial sync: pbch not decoded, ssb index %d\n", frame_parms->ssb_index);
  return false;
}

bool nr_pbch_detection(const UE_nr_rxtx_proc_t *proc,
                       const NR_DL_FRAME_PARMS *frame_parms,
                       int Nid_cell,
                       int pbch_initial_symbol,
                       int ssb_start_subcarrier,
                       int *half_frame_bit,
                       int *ssb_index,
                       int *symbol_offset,
                       fapiPbch_t *result,
                       const c16_t rxdataF[NR_N_SYMBOLS_SSB][frame_parms->nb_antennas_rx][frame_parms->ofdm_symbol_size])
{
  return detect_pbch(NULL,
                     proc,
                     frame_parms,
                     Nid_cell,
                     pbch_initial_symbol,
                     ssb_start_subcarrier,
                     half_frame_bit,
                     ssb_index,
                     symbol_offset,
                     result,
                     rxdataF);
}

static void compensate_freq_offset(c16_t **x, const int nb_antennas_rx, const int x_len, const int offset, const int sampling_rate)
{
  double s_time = 1.0 / sampling_rate; // sampling time
  double off_angle = -2 * M_PI * s_time * (offset); // offset rotation angle compensation per sample

  for (int n = 0; n < x_len; n++) {
    for (int ar = 0; ar < nb_antennas_rx; ar++) {
      const double re = x[ar][n].r;
      const double im = x[ar][n].i;
      x[ar][n].r = (short)(round(re * cos(n * off_angle) - im * sin(n * off_angle)));
      x[ar][n].i = (short)(round(re * sin(n * off_angle) + im * cos(n * off_angle)));
    }
  }
}

/* rxdataF should be 16 bytes aligned */
static void generate_table(nr_ssb_search_params_t *params,
                           c16_t timeshift_symbol_rotation[params->ofdm_symbol_size],
                           c16_t symbol_rotation[224])
{
  init_timeshift_rotation(params->ofdm_symbol_size,
                          params->N_RB_DL * NR_NB_SC_PER_RB,
                          params->nb_prefix_samples,
                          params->ofdm_offset_divisor,
                          timeshift_symbol_rotation);
  perform_symbol_rotation(params->symbols_per_slot * params->slots_per_frame / 10,
                          params->numerology_index,
                          params->dl_CarrierFreq,
                          symbol_rotation);
}

static void do_time_to_freq(nr_ssb_search_params_t *params, uint32_t sample_offset)
{
  c16_t timeshift_symbol_rotation[params->ofdm_symbol_size];
  c16_t symbol_rotation[224];
  generate_table(params, timeshift_symbol_rotation, symbol_rotation);

  c16_t(*rxdataF)[params->nb_antennas_rx][params->ofdm_symbol_size] =
      (c16_t(*)[params->nb_antennas_rx][params->ofdm_symbol_size])params->rxdataF;
  dft_size_idx_t dftsize = get_dft(params->ofdm_symbol_size);

  for (int symb = 0; symb < NR_N_SYMBOLS_SSB; symb++) {
    // For Sidelink 16 frames worth of samples is processed to find SSB, for 5G-NR 2.
    unsigned int rx_offset = sample_offset + params->nb_prefix_samples;
    rx_offset += symb * (params->nb_prefix_samples + params->ofdm_symbol_size);
    // use OFDM symbol from within 1/8th of the CP to avoid ISI
    rx_offset -= params->nb_prefix_samples / params->ofdm_offset_divisor;
    for (unsigned char aa = 0; aa < params->nb_antennas_rx; aa++) {
      c16_t *rxF = rxdataF[symb][aa];
      // OFDM Demod + FFT-shift (same buffer as dft() + fftshift_inplace(), shift done by the DFT stores)
      const int nbins = params->N_RB_DL * NR_NB_SC_PER_RB;
      dft_pruned(dftsize,
                 (int16_t *)&params->rxdata[aa][rx_offset],
                 (int16_t *)rxF,
                 params->ofdm_symbol_size - nbins / 2,
                 nbins,
                 DFT_PRUNE_PACKED);
      // Phase compensation
      apply_nr_rotation_symbol_fftshifted_RX(params->symbols_per_slot,
                                             params->slots_per_subframe,
                                             timeshift_symbol_rotation,
                                             rxF,
                                             symbol_rotation,
                                             params->N_RB_DL,
                                             0,
                                             symb);
    }
  }
}

/*
 * Common SSB search function used by both initial sync and neighbor cell search
 */
bool nr_search_ssb_common(nr_ssb_search_params_t *params)
{
  if (params->target_nid_cell < -1 || params->target_nid_cell >= NUMBER_PSS_SEQUENCE * NUMBER_SSS_SEQUENCE)
    return false;

  const uint32_t pssTime_sz = params->ofdm_symbol_size;
  c16_t(*pssTime)[pssTime_sz] = (c16_t(*)[pssTime_sz])params->pssTime;

  // Perform PSS search
  pss_search_t p_pss = (pss_search_t){.rxdata = params->rxdata,
                                      .nb_antennas_rx = params->nb_antennas_rx,
                                      .rxdata_length = params->rxdata_size,
                                      .ofdm_symbol_size = params->ofdm_symbol_size,
                                      .nb_prefix_samples = params->nb_prefix_samples,
                                      .subcarrier_spacing = params->subcarrier_spacing,
                                      .fo_flag = params->fo_flag,
                                      .target_Nid_cell = params->target_nid_cell,
                                      .pssTime = (c16_t *)pssTime};
  nr_pss_info_t pss_info = pss_search_time_nr(&p_pss);

  // This is the frequency offset that will be applied in the compensation,
  // and it takes into account the values already applied previously during the loop.
  int f_off_to_comp = 0;

  for (int p = 0; p < NUMBER_PSS_SEQUENCE; p++) {
    pss_detection_result_t *pss_res = &pss_info.pss_elem_info[p];
    if (!pss_res->success)
      continue;

    int freq_offset_pss = pss_res->freq_offset;
    int sync_pos = pss_res->pos;

    const int ssb_time_offset = sync_pos - params->nb_prefix_samples;

#ifdef DEBUG_INITIAL_SYNCH
    LOG_I(PHY, "Initial sync : Estimated PSS position %d, Nid2 %d, ssb time offset %d\n", sync_pos, p, ssb_time_offset);
#endif

    // Check that SSB fits within buffer
    if (ssb_time_offset + NR_N_SYMBOLS_SSB * (params->ofdm_symbol_size + params->nb_prefix_samples) >= params->rxdata_size) {
      LOG_D(PHY,
            "SSB extends beyond buffer boundary (sync_pos %d, ssb_time_offset %d, buffer_size %d)\n",
            sync_pos,
            ssb_time_offset,
            params->rxdata_size);
      return false;
    }

    // Apply frequency offset compensation if requested
    if (params->apply_freq_offset && freq_offset_pss != 0) {
      f_off_to_comp += freq_offset_pss;
      compensate_freq_offset(params->rxdata, params->nb_antennas_rx, params->rxdata_size, f_off_to_comp, params->sampling_rate);
      f_off_to_comp *= -1;
    }

    // Extract SSB symbols to frequency domain
    // Symbol ordering: 0=PSS, 1=PBCH, 2=SSS, 3=PBCH
    do_time_to_freq(params, ssb_time_offset);

    // Perform SSS detection
    const int symbol_samples = params->ofdm_symbol_size + params->nb_prefix_samples;
    nr_sss_params_t p_sss = {.nb_antennas_rx = params->nb_antennas_rx,
                             .samples_per_slot_wCP = params->samples_per_slot_wCP,
                             .ofdm_symbol_size = params->ofdm_symbol_size,
                             .ssb_start_subcarrier = params->ssb_start_subcarrier,
                             .subcarrier_spacing = params->subcarrier_spacing,
                             .exclude_nid_cells = params->exclude_nid_cells,
                             .num_exclude_nid_cells = params->num_exclude_nid_cells,
                             .symbol_duration = params->apply_freq_offset ? symbol_samples / (double)params->sampling_rate : 0};

    c16_t(*rxdataF)[params->nb_antennas_rx][params->ofdm_symbol_size] =
        (c16_t(*)[params->nb_antennas_rx][params->ofdm_symbol_size])params->rxdataF;
    params->sss_res = rx_sss_nr(&p_sss, pss_res, params->apply_freq_offset ? params->target_nid_cell : -1, rxdataF);

    if (!params->sss_res.success || params->sss_res.nid_cell < 0) {
      continue;
    }

    params->pss_res = *pss_res;
    return true;
  }

  return false;
}

static void nr_scan_ssb(void *arg)
{
  /*   Initial synchronisation
   *
   *                                 1 radio frame = 10 ms
   *     <--------------------------------------------------------------------------->
   *     -----------------------------------------------------------------------------
   *     |                                 Received UE data buffer                    |
   *     ----------------------------------------------------------------------------
   *                     --------------------------
   *     <-------------->| pss | pbch | sss | pbch |
   *                     --------------------------
   *          sync_pos            SS/PBCH block
   */

  nr_ue_ssb_scan_t *ssbInfo = (nr_ue_ssb_scan_t *)arg;
  c16_t **rxdata = ssbInfo->rxdata;
  const NR_DL_FRAME_PARMS *fp = ssbInfo->fp;

  // Generate PSS time signal for this GSCN.
  __attribute__((aligned(32))) c16_t pssTime[NUMBER_PSS_SEQUENCE][fp->ofdm_symbol_size];
  for (int nid2 = 0; nid2 < NUMBER_PSS_SEQUENCE; nid2++)
    generate_pss_nr_time(fp->ofdm_symbol_size, fp->first_carrier_offset, nid2, ssbInfo->gscnInfo.ssbFirstSC, pssTime[nid2]);

  __attribute__((aligned(32))) c16_t rxdataF[NR_N_SYMBOLS_SSB][fp->nb_antennas_rx][fp->ofdm_symbol_size];

  // initial sync performed on two successive frames, if pbch passes on first frame, no need to process second frame
  // only one frame is used for simulation tools
  if (ssbInfo->freqOffset)
    compensate_freq_offset(rxdata, fp->nb_antennas_rx, ssbInfo->rxdata_sz, ssbInfo->freqOffset, fp->samples_per_subframe * 1000);

  nr_ssb_search_params_t search_params = {
      .dl_CarrierFreq = fp->dl_CarrierFreq,
      .sampling_rate = fp->samples_per_subframe * 1000,
      .slots_per_frame = fp->slots_per_frame,
      .slots_per_subframe = fp->slots_per_subframe,
      .numerology_index = fp->numerology_index,
      .ofdm_symbol_size = fp->ofdm_symbol_size,
      .ofdm_offset_divisor = fp->ofdm_offset_divisor,
      .nb_antennas_rx = fp->nb_antennas_rx,
      .symbols_per_slot = fp->symbols_per_slot,
      .N_RB_DL = fp->N_RB_DL,
      .rxdata_size = ssbInfo->rxdata_sz,
      .rxdata = rxdata,
      .nb_prefix_samples = fp->nb_prefix_samples,
      .nb_prefix_samples0 = fp->nb_prefix_samples0,
      .ssb_start_subcarrier = ssbInfo->gscnInfo.ssbFirstSC,
      .subcarrier_spacing = fp->subcarrier_spacing,
      .samples_per_slot_wCP = fp->samples_per_slot_wCP,
      .target_nid_cell = ssbInfo->targetNidCell,
      .exclude_nid_cells = NULL, // No exclusion for initial sync
      .num_exclude_nid_cells = 0,
      .apply_freq_offset = ssbInfo->foFlag,
      .fo_flag = ssbInfo->foFlag,
      .rxdataF = rxdataF,
      .pssTime = pssTime,
  };

  ssbInfo->syncRes.cell_detected = nr_search_ssb_common(&search_params);

  ssbInfo->pssCorrAvgPower = search_params.pss_res.avg;
  ssbInfo->pssCorrPeakPower = search_params.pss_res.peak;
  ssbInfo->ssbOffset = search_params.pss_res.pos - search_params.nb_prefix_samples;
  ssbInfo->nidCell = search_params.sss_res.nid_cell;

#ifdef DEBUG_INITIAL_SYNCH
  LOG_I(PHY,
        "TDD Normal prefix: sss detection result; %d, CellId %d metric %d, phase %d, measured offset %d\n",
        ssbInfo->syncRes.cell_detected,
        ssbInfo->nidCell,
        sss_metric,
        sss_phase,
        ssbInfo->syncRes.rx_offset);
#endif

  if (ssbInfo->syncRes.cell_detected) { // we got sss channel
    ssbInfo->syncRes.cell_detected = detect_pbch(ssbInfo->foFlag ? &search_params.sss_res.freq_offset : NULL,
                                                 ssbInfo->proc,
                                                 ssbInfo->fp,
                                                 ssbInfo->nidCell,
                                                 1,
                                                 ssbInfo->gscnInfo.ssbFirstSC,
                                                 &ssbInfo->halfFrameBit,
                                                 &ssbInfo->ssbIndex,
                                                 &ssbInfo->symbolOffset,
                                                 &ssbInfo->pbchResult,
                                                 rxdataF); // start pbch detection at first symbol after pss
    if (ssbInfo->syncRes.cell_detected) {
      ssbInfo->freqOffset += search_params.pss_res.freq_offset + search_params.sss_res.freq_offset;
      uint32_t rsrp_avg = nr_ue_calculate_ssb_rsrp(ssbInfo->fp, rxdataF[2], ssbInfo->gscnInfo.ssbFirstSC);
      int rsrp_db_per_re = 10 * log10(rsrp_avg);
      ssbInfo->adjust_rxgain = TARGET_RX_POWER - rsrp_db_per_re;
      LOG_I(PHY, "pbch rx ok. rsrp:%d dB/RE, adjust_rxgain:%d dB\n", rsrp_db_per_re, ssbInfo->adjust_rxgain);
    }
  }
  completed_task_ans(ssbInfo->ans);
}

nr_initial_sync_t nr_initial_sync(UE_nr_rxtx_proc_t *proc,
                                  PHY_VARS_NR_UE *ue,
                                  int input_sz,
                                  c16_t **input,
                                  nr_gscn_info_t gscnInfo[MAX_GSCN_BAND],
                                  int numGscn)
{
  NR_DL_FRAME_PARMS *fp = &ue->frame_parms;

  // Perform SSB scanning in parallel. One GSCN per thread.
  LOG_I(NR_PHY,
        "Starting cell search with center freq: %ld, bandwidth: %d. Scanning for %d number of GSCN.\n",
        fp->dl_CarrierFreq,
        fp->N_RB_DL,
        numGscn);
  DevAssert(numGscn);
  task_ans_t ans;
  init_task_ans(&ans, numGscn);
  nr_ue_ssb_scan_t ssb_info[numGscn];
  for (int s = 0; s < numGscn; s++) {
    nr_ue_ssb_scan_t *ssbInfo = &ssb_info[s];
    *ssbInfo = (nr_ue_ssb_scan_t){.gscnInfo = gscnInfo[s],
                                  .fp = &ue->frame_parms,
                                  .proc = proc,
                                  .syncRes.cell_detected = false,
                                  .foFlag = ue->UE_fo_compensation,
                                  .freqOffset = ue->initial_fo,
                                  .targetNidCell = ue->target_Nid_cell};
    ssbInfo->rxdata = malloc16_clear(fp->nb_antennas_rx * sizeof(c16_t *));
    for (int ant = 0; ant < fp->nb_antennas_rx; ant++) {
      ssbInfo->rxdata[ant] = malloc16(sizeof(c16_t) * input_sz);
      memcpy(ssbInfo->rxdata[ant], input[ant], sizeof(c16_t) * input_sz);
      ssbInfo->rxdata_sz = input_sz;
    }
    LOG_I(NR_PHY,
          "Scanning GSCN: %d, with SSB offset: %d, SSB Freq: %lf\n",
          ssbInfo->gscnInfo.gscn,
          ssbInfo->gscnInfo.ssbFirstSC,
          ssbInfo->gscnInfo.ssRef);
    ssbInfo->ans = &ans;
    task_t t = {.func = nr_scan_ssb, .args = ssbInfo};
    pushTpool(&get_nrUE_params()->Tpool, t);
  }

  // Collect the scan results
  nr_ue_ssb_scan_t *res = NULL;
  join_task_ans(&ans);
  for (int i = 0; i < numGscn; i++) {
    nr_ue_ssb_scan_t *ssbInfo = &ssb_info[i];
    if (ssbInfo->syncRes.cell_detected) {
      LOG_I(NR_PHY,
            "UE: %d Cell Detected with GSCN: %d, SSB SC offset: %d, SSB Ref: %lf, PSS Corr peak: %d dB, PSS Corr Average: %d\n",
            ue->Mod_id,
            ssbInfo->gscnInfo.gscn,
            ssbInfo->gscnInfo.ssbFirstSC,
            ssbInfo->gscnInfo.ssRef,
            ssbInfo->pssCorrPeakPower,
            ssbInfo->pssCorrAvgPower);
      // take the first cell detected
      if (!res)
        res = ssbInfo;
    }
    for (int ant = 0; ant < fp->nb_antennas_rx; ant++) {
      free(ssbInfo->rxdata[ant]);
    }
    free(ssbInfo->rxdata);
    ssbInfo->rxdata = NULL;
  }

  // Set globals based on detected cell
  if (res) {
    fp->Nid_cell = res->nidCell;
    fp->ssb_start_subcarrier = res->gscnInfo.ssbFirstSC;
    fp->half_frame_bit = res->halfFrameBit;
    fp->ssb_index = res->ssbIndex;
    ue->symbol_offset = res->symbolOffset;
    ue->common_vars.freq_offset = res->freqOffset;
    ue->adjust_rxgain = res->adjust_rxgain;
  }

  // In initial sync, we indicate PBCH to MAC after the scan is complete.
  if (ue->if_inst && ue->if_inst->dl_indication) {
    fapi_nr_rx_indication_t rx_ind;
    rx_ind.number_pdus = 0;
    nr_fill_rx_indication(&rx_ind, FAPI_NR_RX_PDU_TYPE_SSB, ue, 0, 0, NULL, proc, res ? (void *)&res->pbchResult : NULL);
    nr_downlink_indication_t dl_indication = (nr_downlink_indication_t){
        .gNB_index = proc->gNB_id,
        .module_id = ue->Mod_id,
        .cc_id = ue->CC_id,
        .hfn = proc->hfn_rx,
        .frame = proc->frame_rx,
        .slot = proc->nr_slot_rx,
        .rx_ind = &rx_ind,
    };
    ue->if_inst->dl_indication(&dl_indication);
  }

  LOG_D(PHY, "nr_initial sync ue RB_DL %d\n", fp->N_RB_DL);

  if (res) {
    // sync at symbol ue->symbol_offset
    // computing the offset wrt the beginning of the frame
    int mu = fp->numerology_index;
    // number of symbols with different prefix length
    // every 7*(1<<mu) symbols there is a different prefix length (38.211 5.3.1)
    int n_symb_prefix0 = (res->symbolOffset / (7 * (1 << mu))) + 1;
    const int sync_pos_frame = n_symb_prefix0 * (fp->ofdm_symbol_size + fp->nb_prefix_samples0)
                               + (res->symbolOffset - n_symb_prefix0) * (fp->ofdm_symbol_size + fp->nb_prefix_samples);

    res->syncRes.rx_offset = res->ssbOffset - sync_pos_frame;

    LOG_I(PHY, "[UE%d] In synch, rx_offset %d samples\n", ue->Mod_id, res->syncRes.rx_offset);
    LOG_I(PHY, "[UE %d] Measured Carrier Frequency offset %d Hz\n", ue->Mod_id, res->freqOffset);
    LOG_A(PHY, "Initial sync successful, PCI: %d\n", fp->Nid_cell);
    return res->syncRes;
  } else {
#ifdef DEBUG_INITIAL_SYNC
    LOG_I(PHY,"[UE%d] Initial sync : PBCH not ok\n",ue->Mod_id);
    LOG_I(PHY, "[UE%d] Initial sync : Estimated PSS position %d, Nid2 %d\n", ue->Mod_id, sync_pos, ue->common_vars.nid2);
    LOG_I(PHY,"[UE%d] Initial sync : Estimated Nid_cell %d, Frame_type %d\n",ue->Mod_id,
          fp->Nid_cell,fp->frame_type);
    LOG_I(PHY, "[UE%d] Initial sync failed : Estimated power: %d dB\n", ue->Mod_id, ue->measurements.rx_power_avg_dB[0]);
#endif
    // gain control
    // we are not synched, so we cannot use rssi measurement (which is based on channel estimates)
    int rx_power = 0;

    // do a measurement on the best guess of the PSS
    // for (aarx=0; aarx<frame_parms->nb_antennas_rx; aarx++)
    //  rx_power += signal_energy(&ue->common_vars.rxdata[aarx][sync_pos2],
    //			frame_parms->ofdm_symbol_size+frame_parms->nb_prefix_samples);

    /*
    // do a measurement on the full frame
    for (aarx=0; aarx<frame_parms->nb_antennas_rx; aarx++)
    rx_power += signal_energy(&ue->common_vars.rxdata[aarx][0],
    frame_parms->samples_per_subframe*10);
    */

    // we might add a low-pass filter here later
    ue->measurements.rx_power_avg[0] = rx_power / fp->nb_antennas_rx;
    ue->measurements.rx_power_avg_dB[0] = dB_fixed(ue->measurements.rx_power_avg[0]);
    return (nr_initial_sync_t){.cell_detected = false};
  }
}
