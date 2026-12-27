/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/*!
 * \brief Implements PDCCH physical channel TX/RX procedures (36.211) and DCI encoding/decoding (36.212/36.213). Current LTE
 * compliance V8.6 2009-03.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>


#include "executables/softmodem-common.h"
#include "nr_transport_proto_ue.h"
#include "PHY/CODING/nrPolar_tools/nr_polar_dci_defs.h"
#include "PHY/phy_extern.h"
#include "PHY/CODING/coding_extern.h"
#include "PHY/nr_phy_common/inc/nr_phy_common.h"
#include "PHY/NR_REFSIG/nr_refsig.h"
#include "PHY/sse_intrin.h"
#include "common/utils/nr/nr_common.h"
#include <openair1/PHY/TOOLS/phy_scope_interface.h>
#include "PHY/NR_UE_ESTIMATION/nr_estimation.h"

#include "assertions.h"
#include "T.h"

// #define NR_PDCCH_DCI_DEBUG // activates NR_PDCCH_DCI_DEBUG logs
#ifdef NR_PDCCH_DCI_DEBUG
#define LOG_DDD(a, ...) printf("<-NR_PDCCH_DCI_DEBUG (%s)-> " a, __func__, ##__VA_ARGS__ )
#define LOG_DSYMB(b)                                                               \
  LOG_DDD("RB[c_rb %d] \t RE[re %d] => rxF_ext[%d]=(%d,%d)\t rxF[%d]=(%d,%d)\n" b, \
          c_rb,                                                                    \
          i,                                                                       \
          j,                                                                       \
          rxF_ext[j].r,                                                            \
          rxF_ext[j].i,                                                            \
          i,                                                                       \
          rxF[i].r,                                                                \
          rxF[i].i)
#else
#define LOG_DDD(a...)
#define LOG_DSYMB(a...)
#endif

#define NR_NBR_CORESET_ACT_BWP 3 // The number of CoreSets per BWP is limited to 3 (including initial CORESET: ControlResourceId 0)

#define RE_PER_RB 12
// after removing the 3 DMRS RE, the RB contains 9 RE with PDCCH
#define RE_PER_RB_OUT_DMRS 9

/// REG bundles of a PDCCH candidate, in ascending order
typedef struct {
  int nb; ///< number of REG bundles
  int idx[NR_MAX_PDCCH_AGG_LEVEL * NR_NB_REG_PER_CCE]; ///< REG bundle indices in the CORESET
} nr_pdcch_cand_bundles_t;

/** @brief REG bundles of a PDCCH candidate (TS 38.211 7.3.2.2)
 * @param reg_bundle_size_L_in REG bundle size L for an interleaved CORESET, 0 if not interleaved
 * @param bundles output: indices of the REG bundles of the candidate in the CORESET, in ascending order
 * @param B_rb output: number of RBs of a REG bundle in each CORESET symbol
 * @return number of REG bundles of the candidate */
static int nr_pdcch_candidate_bundles(int coreset_nbr_rb,
                                      int coreset_time_dur,
                                      int reg_bundle_size_L_in,
                                      int coreset_interleaver_size_R,
                                      int n_shift,
                                      int cce,
                                      int L,
                                      int bundles[],
                                      int *B_rb)
{
  const int N_regs = coreset_nbr_rb * coreset_time_dur;
  /* interleaving will be done only if reg_bundle_size_L != 0 */
  const bool interleaved = reg_bundle_size_L_in != 0;
  const int reg_bundle_size_L = interleaved ? reg_bundle_size_L_in : 6;
  const int coreset_C = interleaved ? N_regs / (coreset_interleaver_size_R * reg_bundle_size_L) : 0;
  const int num_bundles_per_cce = NR_NB_REG_PER_CCE / reg_bundle_size_L;
  *B_rb = reg_bundle_size_L / coreset_time_dur;
  const int nb_bundles = L * num_bundles_per_cce;
  for (int b = 0; b < nb_bundles; b++) {
    // f(j) for the bundle j = 6 n_CCE / L + b, with j = c R + r
    const int j = cce * num_bundles_per_cce + b;
    int f = j;
    if (interleaved)
      f = ((j % coreset_interleaver_size_R) * coreset_C + j / coreset_interleaver_size_R + n_shift) % (N_regs / reg_bundle_size_L);
    // insertion in ascending order
    int pos = b;
    while (pos > 0 && bundles[pos - 1] > f) {
      bundles[pos] = bundles[pos - 1];
      pos--;
    }
    bundles[pos] = f;
  }
  return nb_bundles;
}

/// PDCCH DMRS statistics of a candidate, summed from the per-RB statistics (see nr_pdcch_dmrs_rb_stats_t)
typedef struct {
  bool valid; ///< false if no statistics (PSCCH, wideband DMRS)
  float coh; ///< DMRS coherence: |sum of lag-1 correlations| / sum of pair energies, in [0, 1]
  float z; ///< coh * sqrt(number of pairs): ~Rayleigh with E[z^2] = 1 if the expected DMRS is absent
  float min_bundle_z; ///< smallest z over the REG bundles of the candidate
  float e_re; ///< mean DMRS energy per RE and RX antenna
  int n_pairs; ///< number of correlated DMRS pairs (over RBs, symbols and RX antennas)
} nr_pdcch_cand_dmrs_t;

/** @brief DMRS statistics of a PDCCH candidate
 *
 * The lag-1 correlations are summed coherently over the REG bundles, symbols and RX antennas. If the candidate
 * carries the DMRS expected by the UE, coh ~ SNR / (1 + SNR). If not (empty REGs, or PDCCH of another UE with a
 * different pdcch-DMRS-ScramblingID), the estimates have random phases: coh ~ 1 / sqrt(pairs), and
 * z = coh * sqrt(pairs) is ~Rayleigh with P(z > t) = exp(-t^2).
 *
 * @param dmrs_stats statistics of the CORESET RBs, one row of dmrs_stats_stride_per_symbol RBs per CORESET symbol
 * @param bundles REG bundles of the candidate, from nr_pdcch_candidate_bundles()
 * @param B_rb number of RBs of a REG bundle in each CORESET symbol */
static nr_pdcch_cand_dmrs_t nr_pdcch_candidate_dmrs(const nr_pdcch_dmrs_rb_stats_t *dmrs_stats,
                                                    int dmrs_stats_stride_per_symbol,
                                                    int coreset_time_dur,
                                                    int nb_antennas_rx,
                                                    const int *bundles,
                                                    int nb_bundles,
                                                    int B_rb)
{
  // a REG bundle spans B_rb RBs in all CORESET symbols, with 2 correlated pairs per RB and RX antenna
  const int pairs_per_bundle = 2 * B_rb * coreset_time_dur * nb_antennas_rx;
  float c_re = 0, c_im = 0, ep = 0, e = 0;
  float min_bundle_z = INFINITY;
  for (int b = 0; b < nb_bundles; b++) {
    float b_re = 0, b_im = 0, b_ep = 0;
    for (int symbol_idx = 0; symbol_idx < coreset_time_dur; symbol_idx++) {
      const nr_pdcch_dmrs_rb_stats_t *st = dmrs_stats + symbol_idx * dmrs_stats_stride_per_symbol + bundles[b] * B_rb;
      for (int rb = 0; rb < B_rb; rb++) {
        b_re += st[rb].c_re;
        b_im += st[rb].c_im;
        b_ep += st[rb].ep;
        e += st[rb].e;
      }
    }
    const float b_z = b_ep > 0 ? sqrtf(b_re * b_re + b_im * b_im) / b_ep * sqrtf(pairs_per_bundle) : 0;
    min_bundle_z = min(min_bundle_z, b_z);
    c_re += b_re;
    c_im += b_im;
    ep += b_ep;
  }
  const int n_pairs = pairs_per_bundle * nb_bundles;
  const float coh = ep > 0 ? sqrtf(c_re * c_re + c_im * c_im) / ep : 0;
  return (nr_pdcch_cand_dmrs_t){
      .valid = true,
      .coh = coh,
      .z = coh * sqrtf(n_pairs),
      .min_bundle_z = min_bundle_z,
      .e_re = e / (3 * B_rb * coreset_time_dur * nb_bundles * nb_antennas_rx),
      .n_pairs = n_pairs,
  };
}

/** @return true if the DMRS statistics of the PDCCH candidates of this search space are computed
 * The DMRS must be sent only in the REG bundles of the PDCCH (precoderGranularity sameAsREG-bundle, value 0). */
static bool nr_pdcch_dmrs_stats_enabled(const fapi_nr_dl_config_dci_dl_pdu_rel15_t *rel15, int pscch_processing)
{
  return !pscch_processing && rel15->coreset.precoder_granularity == 0;
}

/** @param cand_bundles REG bundles of each candidate (from nr_pdcch_candidate_bundles()), unused for PSCCH
 *  @param B_rb number of RBs of a REG bundle in each CORESET symbol */
static void nr_pdcch_demapping_deinterleaving(uint32_t coreset_nbr_rb,
                                              c16_t *llr,
                                              c16_t *e_rx,
                                              uint8_t coreset_time_dur,
                                              uint8_t number_of_candidates,
                                              const nr_pdcch_cand_bundles_t *cand_bundles,
                                              int B_rb,
                                              int llr_stride_per_symbol,
                                              int pscch_processing)
{
  /*
   * Demapping of the PDCCH candidates from the LLRs of the CORESET (TS 38.211 7.3.2.2, 7.3.2.5)
   *
   * llr holds, for each CORESET symbol (stride llr_stride_per_symbol), the LLRs of the CORESET RBs in
   * frequency order, 9 per RB (DMRS REs removed). REGs are numbered time first: REG n is RB n / D in
   * symbol n % D, with D the CORESET duration. A REG bundle spans B_rb = L / D consecutive RBs in all
   * D symbols (L: REG bundle size); the bundles of a candidate are given by nr_pdcch_candidate_bundles().
   *
   * e_rx receives, for each candidate, its LLRs in the order of the PDCCH mapping (frequency first, then
   * time): for symbol 0, the RBs of the candidate's bundles in ascending bundle order, then symbol 1, ...
   *
   * Example: D = 2, L = 6 (B_rb = 3), candidate with bundles 1 and 4
   *   e_rx = [sym 0: RBs 3-5, RBs 12-14][sym 1: RBs 3-5, RBs 12-14]
   */
  int rb_count = 0;
  for (int c_id = 0; c_id < number_of_candidates; c_id++) {
    for (int symbol_idx = 0; symbol_idx < coreset_time_dur; symbol_idx++) {
      if (pscch_processing == 0) {
        const nr_pdcch_cand_bundles_t *cb = &cand_bundles[c_id];
        for (int b = 0; b < cb->nb; b++) { // loop over REG bundles
          c16_t *in = llr + cb->idx[b] * B_rb * RE_PER_RB_OUT_DMRS + symbol_idx * llr_stride_per_symbol;
          // loop over the RBs of the bundle
          memcpy(e_rx + RE_PER_RB_OUT_DMRS * rb_count, in, B_rb * RE_PER_RB_OUT_DMRS * sizeof(*e_rx));
          rb_count += B_rb;
        }
      } else { //this will need to be changed a bit when we scan for multiple SCI
        // DIAG: was llr+9*nrb (skipped sym0, read OOB)
        memcpy(e_rx, llr, coreset_nbr_rb * coreset_time_dur * RE_PER_RB_OUT_DMRS * sizeof(uint32_t));
      }
    }
  }
}

static void nr_pdcch_llr(uint32_t sz, c16_t *rxF, c16_t *llr)
{
  for (int i = 0; i < sz; i++) {
    // We clip the signal
    c16_t res;
    res.r = min(rxF->r, 31);
    res.r = max(-32, res.r);
    res.i = min(rxF->i, 31);
    res.i = max(-32, res.i);
    *llr++ = res;
    LOG_DDD("llr logs: rb=%d i=%d rxF:%d,%d => pdcch_llr:%d,%d\n", i / 18, i, rxF->r, rxF->i, llr->r, llr->i);
    rxF++;
  }
}

// This function will extract the mapped DM-RS PDCCH REs as per 38.211 Section 7.4.1.3.2 (Mapping to physical resources)
static void nr_pdcch_extract_rbs_single(uint32_t rxdataF_sz,
                                        c16_t rxdataF[][rxdataF_sz],
                                        int32_t est_size,
                                        c16_t dl_ch_estimates[][est_size],
                                        int arraySz,
                                        c16_t rxdataF_ext[][arraySz],
                                        c16_t dl_ch_estimates_ext[][arraySz],
                                        NR_DL_FRAME_PARMS *frame_parms,
                                        uint8_t *coreset_freq_dom,
                                        uint32_t rb_offset,
                                        uint32_t coreset_nbr_rb,
                                        uint32_t n_BWP_start,
                                        bool apply_coreset_bitmap)
{
  /*
   * This function is demapping DM-RS PDCCH RE
   * Implementing 38.211 Section 7.4.1.3.2 Mapping to physical resources
   * PDCCH DM-RS signals are mapped on RE a_k_l where:
   * k = 12*n + 4*kprime + 1
   * n=0,1,..
   * kprime=0,1,2
   * According to this equations, DM-RS PDCCH are mapped on k where k%12==1 || k%12==5 || k%12==9
   *
   */

  for (int aarx = 0; aarx < frame_parms->nb_antennas_rx; aarx++) {
    c16_t *dl_ch0 = dl_ch_estimates[aarx];
    c16_t *rxFbase = rxdataF[aarx];
    LOG_DDD("dl_ch0 = &dl_ch_estimates[aarx = (%d)][0]\n", aarx);

    c16_t *dl_ch0_ext = dl_ch_estimates_ext[aarx];
    c16_t *rxF_ext = rxdataF_ext[aarx];

    /*
     * The following for loop handles treatment of PDCCH contained in table rxdataF (in frequency domain).
     * rxdataF is FFT shifted: the first negative frequency of the carrier is at index 0 and the REs of the
     * whole carrier are contiguous, so the REs of a CORESET RB are found at RE_PER_RB * (c_rb + n_BWP_start).
     */

    /* DL CORESET allocation uses six-RB groups. The internal PSCCH
     * descriptor uses an SL-grid-relative start RB and contiguous RB count. */
    const int start = apply_coreset_bitmap ? rb_offset / 6 : rb_offset;
    const int size = apply_coreset_bitmap ? coreset_nbr_rb / 6 : coreset_nbr_rb;
    for (int rb_group = start; rb_group < start + size; rb_group++) {
      /* A DL CORESET uses the 45-bit frequencyDomainResources bitmap from
       * TS 38.331.  PSCCH currently reaches this shared extractor through a
       * compatibility structure whose first two bytes carry start-RB and
       * number-of-RBs directly, so bitmap filtering applies only to PDCCH. */
      if (apply_coreset_bitmap && (coreset_freq_dom[rb_group / 8] & (1 << (7 - (rb_group & 7)))) == 0) {
        continue;
      }
      const int rbs_per_group = apply_coreset_bitmap ? 6 : 1;
      for (int rb = 0; rb < rbs_per_group; rb++) {
        int c_rb = rb_group * rbs_per_group + rb;
        const c16_t *rxF = rxFbase + RE_PER_RB * (c_rb + n_BWP_start);

        const int valid_re[RE_PER_RB_OUT_DMRS] = {0, 2, 3, 4, 6, 7, 8, 10, 11};
        for (int i = 0; i < sizeofArray(valid_re); i++) {
          *rxF_ext++ = rxF[valid_re[i]];
          *dl_ch0_ext++ = dl_ch0[valid_re[i]];
        }
        dl_ch0 += RE_PER_RB;
      }
    }
  }
}

static void nr_pdcch_channel_compensation(int arraySz,
                                          int sz2,
                                          c16_t rxdataF_ext[][sz2],
                                          c16_t dl_ch_estimates_ext[][sz2],
                                          c16_t rxdataF_comp[][arraySz],
                                          int antRx,
                                          uint8_t output_shift)
{
  for (int aarx = 0; aarx < antRx; aarx++) {
    // multiply by conjugated channel, this function require size in _m128i, else it doesn't process all samples
    mult_cpx_conj_vector(dl_ch_estimates_ext[aarx], rxdataF_ext[aarx], rxdataF_comp[aarx], arraySz, output_shift);
  }
}

static void nr_pdcch_detection_mrc(int nb_ant, int sz, c16_t rxdataF_comp[][sz])
{
  c16_t *rx0 = rxdataF_comp[0];
  // MRC on each re of rb
  // input always aligned and accepting tail padding to process all actual samples
  for (int a = 1; a < nb_ant; a++) {
    c16_t *rx = rxdataF_comp[a];
    for (int i = 0; i < sz; i += 4) {
      *(simde__m128i *)(rx0 + i) = simde_mm_adds_epi16(simde_mm_srai_epi16(*(simde__m128i *)(rx0 + i), 1),
                                                       simde_mm_srai_epi16(*(simde__m128i *)(rx + i), 1));
    }
  }
}

/* Produce LLRs from received PDCCH signal */
static void nr_rx_pdcch_symbol(PHY_VARS_NR_UE *ue,
                               const UE_nr_rxtx_proc_t *proc,
                               int symbol,
                               int ss_idx,
                               nr_phy_data_t *phy_data,
                               int llr_size_symbol,
                               c16_t rxdataF[ue->frame_parms.nb_antennas_rx][ue->frame_parms.ofdm_symbol_size],
                               c16_t llr[llr_size_symbol],
                               int pscch_processing,
                               nr_pdcch_dmrs_rb_stats_t *dmrs_stats)
{
  // PSCCH lives on the SL carrier, so chest + RE extraction must use the SL frame params.
  NR_DL_FRAME_PARMS *fp = pscch_processing ? &ue->SL_UE_PHY_PARAMS.sl_frame_params : &ue->frame_parms;
  NR_UE_PDCCH_CONFIG *phy_pdcch_config = &phy_data->phy_pdcch_config;
  fapi_nr_coreset_t *coreset = &phy_pdcch_config->pdcch_config[ss_idx].coreset;
  int32_t pdcch_est_size = ceil_mod(fp->ofdm_symbol_size + LTE_CE_FILTER_LENGTH, 16);
  __attribute__((aligned(16))) c16_t pdcch_dl_ch_estimates[fp->nb_antennas_rx][pdcch_est_size];
  int n_rb, cset_start;
  if (pscch_processing == 0) get_coreset_rballoc(coreset->frequency_domain_resource,&n_rb,&cset_start);
  else {
   cset_start = coreset->frequency_domain_resource[0];
   n_rb = coreset->frequency_domain_resource[1];
  }
  int rb_offset = cset_start + coreset->rb_offset;
  unsigned short scrambling_id = coreset->pdcch_dmrs_scrambling_id;
  int dmrs_ref = 0;
  if (coreset->CoreSetType == NFAPI_NR_CSET_CONFIG_PDCCH_CONFIG)
    dmrs_ref = phy_pdcch_config->pdcch_config[ss_idx].BWPStart;
  // generate pilot
  c16_t pilot[(n_rb + rb_offset + dmrs_ref) * 3] __attribute__((aligned(16)));
  // Note: pilot returned by the following function is already the complex conjugate of the transmitted DMRS
  const uint32_t *gold = nr_gold_pdcch(fp->N_RB_DL, fp->symbols_per_slot, scrambling_id, proc->nr_slot_rx, symbol);
  const int pilot_rb_offset = pscch_processing ? rb_offset + dmrs_ref : 0;
  const int pilot_n_rb = pscch_processing ? n_rb : n_rb + rb_offset + dmrs_ref;
  nr_pdcch_dmrs_ref(gold, pilot + pilot_rb_offset * 3, pilot_n_rb);
  nr_pdcch_channel_estimation(fp,
                              n_rb,
                              rb_offset,
                              dmrs_ref,
                              phy_pdcch_config->pdcch_config[ss_idx].BWPStart,
                              pdcch_est_size,
                              pdcch_dl_ch_estimates,
                              rxdataF,
                              pilot,
                              dmrs_stats);

  const int32_t rx_size = ceil_mod(fp->N_RB_DL * 12, 32);
  __attribute__((aligned(32))) c16_t rxdataF_ext[fp->nb_antennas_rx][rx_size];
  __attribute__((aligned(32))) c16_t pdcch_dl_ch_estimates_ext[fp->nb_antennas_rx][rx_size];

  nr_pdcch_extract_rbs_single(fp->ofdm_symbol_size,
                              rxdataF,
                              pdcch_est_size,
                              pdcch_dl_ch_estimates,
                              rx_size,
                              rxdataF_ext,
                              pdcch_dl_ch_estimates_ext,
                              fp,
                              coreset->frequency_domain_resource,
                              rb_offset, // coreset->rb_offset?
                              n_rb,
                              phy_pdcch_config->pdcch_config[ss_idx].BWPStart,
                              !pscch_processing);

  LOG_D(NR_PHY_DCI, "in channel level function (dl_ch_estimates_ext -> dl_ch_estimates_ext)\n");
  int avg[fp->nb_antennas_rx];
  nr_channel_level(rx_size, pdcch_dl_ch_estimates_ext, fp->nb_antennas_rx, avg, n_rb * RE_PER_RB_OUT_DMRS);
  int avgs = avg[0];
  for (int i = 1; i < fp->nb_antennas_rx; i++)
      avgs = cmax(avgs, avg[i]);
  const int log2_maxh = (log2_approx(avgs) / 2) + 5; //+frame_parms->nb_antennas_rx;
  int rx_comp_sz = ceil_mod(llr_size_symbol, 4);
  __attribute__((aligned(32))) c16_t rxdataF_comp[fp->nb_antennas_rx][rx_comp_sz];
  memset(rxdataF_comp, 0, sizeof(rxdataF_comp));
  nr_pdcch_channel_compensation(rx_comp_sz,
                                rx_size,
                                rxdataF_ext,
                                pdcch_dl_ch_estimates_ext,
                                rxdataF_comp,
                                fp->nb_antennas_rx,
                                log2_maxh); // log2_maxh+I0_shift

  if (fp->nb_antennas_rx > 1) {
    nr_pdcch_detection_mrc(fp->nb_antennas_rx, rx_comp_sz, rxdataF_comp);
  }
  UEscopeCopy(ue, pdcchRxdataF_comp, rxdataF_comp[0], sizeof(c16_t), 1, llr_size_symbol, 0);
  nr_pdcch_llr(llr_size_symbol, rxdataF_comp[0], llr);
}

static bool is_start_symbol_in_ss(const fapi_nr_dl_config_dci_dl_pdu_rel15_t *ss, const int symbol, const int nb_symb_slot)
{
  return ((ss->coreset.StartSymbolBitmap >> (nb_symb_slot - 1 - symbol)) & 1);
}

static int get_pdcch_mon_occasions_slot(const fapi_nr_dl_config_dci_dl_pdu_rel15_t *ss,
                                        int nb_symb_slot,
                                        uint8_t start_symb[nb_symb_slot])
{
  int sum = 0;
  for (int s = 0; s < nb_symb_slot; s++) {
    if (is_start_symbol_in_ss(ss, s, nb_symb_slot)) {
      if (start_symb != NULL)
        start_symb[sum] = s;
      sum++;
    }
  }

  return sum;
}

int get_max_pdcch_monOcc(const NR_UE_PDCCH_CONFIG *phy_pdcch_config, int nb_symb_slot)
{
  int monOcc = 0;
  for (int ss = 0; ss < phy_pdcch_config->nb_search_space; ss++) {
    monOcc = max(monOcc, get_pdcch_mon_occasions_slot(&phy_pdcch_config->pdcch_config[ss], nb_symb_slot, NULL));
  }
  return monOcc;
}

void set_first_last_pdcch_symb(const NR_UE_PDCCH_CONFIG *phy_pdcch_config, int nb_symb_slot, int *first_symb, int *last_symb)
{
  *first_symb = nb_symb_slot; // max first pdcch symbol
  *last_symb = 0; // min last pdcch symbol
  for (int ss = 0; ss < phy_pdcch_config->nb_search_space; ss++) {
    for (int symb = 0; symb < nb_symb_slot; symb++) {
      if (is_start_symbol_in_ss(&phy_pdcch_config->pdcch_config[ss], symb, nb_symb_slot)) {
        const int duration = phy_pdcch_config->pdcch_config[ss].coreset.duration;
        *first_symb = min(*first_symb, symb);
        *last_symb = max(*last_symb, symb + duration - 1);
      }
    }
  }
}

/* Generates PDCCH LLRs from received symbol for each Search-Space */
void nr_pdcch_generate_llr(PHY_VARS_NR_UE *ue,
                           const UE_nr_rxtx_proc_t *proc,
                           int symbol,
                           nr_phy_data_t *phy_data,
                           int llr_size_symbol,
                           int num_monitoring_occ,
                           int max_symb,
                           c16_t rxdataF[ue->frame_parms.nb_antennas_rx][ue->frame_parms.ofdm_symbol_size],
                           c16_t pdcch_llr[phy_data->phy_pdcch_config.nb_search_space][num_monitoring_occ][max_symb * llr_size_symbol],
	                   int pscch_processing,
                           nr_pdcch_dmrs_rb_stats_t *dmrs_stats)
{
  const int max_rb = llr_size_symbol / RE_PER_RB_OUT_DMRS;
  const NR_UE_PDCCH_CONFIG *phy_pdcch_config = &phy_data->phy_pdcch_config;

  // Loop over search spaces
  for (int ss_idx = 0; ss_idx < phy_pdcch_config->nb_search_space; ss_idx++) {
    uint8_t start_symb[NR_SYMBOLS_PER_SLOT] = {0};
    const int num_monOcc = get_pdcch_mon_occasions_slot(&phy_pdcch_config->pdcch_config[ss_idx],
                                                        ue->frame_parms.symbols_per_slot,
                                                        start_symb);
    // Loop over monitoring occations within the slot in this ss
    for (int occ = 0; occ < num_monOcc; occ++) {
      const int first_symb = start_symb[occ];
      const int last_symb = first_symb + phy_pdcch_config->pdcch_config[ss_idx].coreset.duration;
      // Decode PDCCH and generate LLR for each ss in this OFDM symbol
      if ((symbol >= first_symb) && (symbol < last_symb)) {
        const int rel_symb_monOcc = symbol - first_symb;
        nr_pdcch_dmrs_rb_stats_t *st = NULL;
        if (dmrs_stats && nr_pdcch_dmrs_stats_enabled(&phy_pdcch_config->pdcch_config[ss_idx], pscch_processing))
          st = dmrs_stats + ((ss_idx * num_monitoring_occ + occ) * max_symb + rel_symb_monOcc) * max_rb;
        nr_rx_pdcch_symbol(ue,
                           proc,
                           symbol,
                           ss_idx,
                           phy_data,
                           llr_size_symbol,
                           rxdataF,
                           &pdcch_llr[ss_idx][occ][rel_symb_monOcc * llr_size_symbol],
			   pscch_processing,
                           st);
      }
    }
  }
}

void nr_pdcch_unscrambling(c16_t *e_rx,
                           uint16_t scrambling_RNTI,
                           uint32_t length,
                           uint16_t pdcch_DMRS_scrambling_id,
                           int16_t *z2)
{
  uint32_t rnti = (uint32_t) scrambling_RNTI;
  uint16_t n_id = pdcch_DMRS_scrambling_id;
  uint32_t *seq = gold_cache(((rnti << 16) + n_id) % (1U << 31), length / 32); // this is c_init in 38.211 v15.1.0 Section 7.3.2.3
  LOG_D(NR_PHY_DCI, "PDCCH Unscrambling: scrambling_RNTI %x\n", rnti);
  int16_t *ptr = &e_rx[0].r;
  for (int i = 0; i < length; i++) {
    if (seq[i / 32] & (1UL << (i % 32)))
      z2[i] = -ptr[i];
    else
      z2[i] = ptr[i];
  }
}

/** @brief Unscramble and polar-decode one PDCCH/PSCCH candidate
 * @param e_size rate matching output length E: L*108 for PDCCH, L*18 for PSCCH
 * @param polar_msg_type NR_POLAR_DCI_MESSAGE_TYPE or NR_POLAR_SCI_MESSAGE_TYPE
 * @param rel if not NULL, agreement of the decoded codeword with the LLRs on CRC match (see polar_decoder_int16_rel())
 * @return the decoded CRC, to be compared against the expected RNTI */
static uint32_t nr_pdcch_decode_candidate(c16_t *e_rx,
                                          fapi_nr_dl_config_dci_dl_pdu_rel15_t *rel15,
                                          int L,
                                          int payload_size,
                                          int e_size,
                                          int8_t polar_msg_type,
                                          uint64_t payload[2],
                                          polar_decoder_rel_t *rel)
{
  int16_t tmp_e[16 * 108];
  nr_pdcch_unscrambling(e_rx, rel15->coreset.scrambling_rnti, e_size, rel15->coreset.pdcch_dmrs_scrambling_id, tmp_e);
  return polar_decoder_int16_rel(tmp_e, payload, 1, polar_msg_type, payload_size, L, rel);
}

/// L1-internal data of a DCI decoded in this slot (same index as dci_ind->dci_list), for the repetition check only
typedef struct {
  const fapi_nr_coreset_t *coreset; ///< CORESET of the PDCCH reception
  uint8_t start_symbol; ///< first symbol of the monitoring occasion
  uint8_t L; ///< aggregation level
} nr_decoded_dci_t;

/// same CORESET: same resources and CCE-to-REG mapping, so that CCE indices refer to the same REGs
static bool nr_same_coreset(const fapi_nr_coreset_t *a, const fapi_nr_coreset_t *b)
{
  return a == b
         || (!memcmp(a->frequency_domain_resource, b->frequency_domain_resource, sizeof(a->frequency_domain_resource))
             && a->rb_offset == b->rb_offset && a->duration == b->duration && a->CceRegMappingType == b->CceRegMappingType
             && a->RegBundleSize == b->RegBundleSize && a->InterleaverSize == b->InterleaverSize && a->ShiftIndex == b->ShiftIndex);
}

/** @brief Whether a PDCCH candidate repeats a DCI already decoded in this slot
 * A PDCCH occupies its CCEs (TS 38.211 7.3.2.2), and CCE indices count within one CORESET and monitoring occasion
 * (TS 38.213 10.1). A candidate with the same RNTI and payload size whose CCEs overlap those of a decoded DCI in the
 * same CORESET and monitoring occasion is the same PDCCH found again at another aggregation level or in another search
 * space. A candidate on other CCEs is a different PDCCH, e.g. DCI 0_1 and 1_1 of equal size in the same slot. */
static bool nr_dci_candidate_already_decoded(const fapi_nr_dci_indication_t *dci_ind,
                                             const nr_decoded_dci_t *decoded,
                                             rnti_t rnti,
                                             int payload_size,
                                             const fapi_nr_coreset_t *coreset,
                                             int start_symbol,
                                             int first_cce,
                                             int L)
{
  for (int i = 0; i < dci_ind->number_of_dcis; i++) {
    const fapi_nr_dci_indication_pdu_t *found = &dci_ind->dci_list[i];
    if (found->rnti == rnti && found->payloadSize == payload_size && decoded[i].start_symbol == start_symbol
        && nr_same_coreset(decoded[i].coreset, coreset) && first_cce < found->n_CCE + decoded[i].L && found->n_CCE < first_cce + L)
      return true;
  }
  return false;
}

/* Candidates with mostly zero LLRs are not decoded
 *
 * The PDCCH LLRs are (y h*) >> log2_maxh, with a shift sized for the REs carrying signal. In an empty RE, y and the
 * channel estimate h are both noise: their product is ~1/SNR of a signal-level LLR and rounds to 0 at high SNR
 * (~50% zeros in an empty AL4 candidate at 20 dB in dlsim, all zeros without noise). The decoder is free to choose
 * the bits of zero LLRs, so a word decoded from mostly zero LLRs passes the CRC by chance as often as one decoded from
 * noise (~2^-24), but fits the other LLRs like a genuine one. A genuine PDCCH has few zero LLRs (dlsim AL4: median 2%,
 * max 7% near the decoding limit, none at 20 dB); up to ~20% zeros, words decoded from noise fit the LLRs no better. */
#define PDCCH_MAX_ZERO_LLR_PERCENT 20

/// @return number of zero LLRs among the n_re REs (2 LLRs each) of a candidate
static int nr_pdcch_zero_llrs(const c16_t *e_rx, int n_re)
{
  int zeros = 0;
  for (int i = 0; i < n_re; i++)
    zeros += (e_rx[i].r == 0) + (e_rx[i].i == 0);
  return zeros;
}

/* Decoder check: DCIs decoded from noise are rejected
 *
 * A candidate not carrying the expected codeword decodes to the codeword closest to noise, which passes the 24-bit
 * CRC with probability ~2^-24 per decoding and RNTI. Its agreement with the LLRs, rho = num / den from
 * polar_decoder_int16_rel(), is lower than for a genuine DCI, and depends on the code rate K / n (K = A + 24,
 * n = min(E, N)). Threshold (1.55 - 0.55 K/n) sqrt(K/n), measured offline with OAI's polar decoder (A = 24, 40, 60 bits,
 * AL2 to AL16, LLRs with up to 20% zeros):
 * - words decoded from noise (Gaussian, or saturated with random signs as another UE's PDCCH) above it: 4e-4 overall,
 *   3e-3 in the worst case (A = 24, AL2)
 * - genuine DCIs below it, AWGN and Rayleigh fading per CCE, where the DCI BLER is 0.5% to 5%: <= 0.06%
 * AL1 is not checked: with E = 108 < N = 128, words decoded from noise reach rho 0.89 to 0.99 for A = 12 to 30. */
/// @return true if the DCI is rejected, thr: threshold used (0: not checked)
static bool nr_pdcch_dci_from_noise(const polar_decoder_rel_t *rel, int L, int payload_size, float *thr)
{
  *thr = 0;
  if (!rel->valid || L < 2 || rel->n == 0)
    return false;
  const float Rn = (float)(payload_size + 24) / rel->n;
  *thr = (1.55f - 0.55f * Rn) * sqrtf(Rn);
  return rel->num < *thr * rel->den;
}

/* DMRS presence check: candidates without the expected DMRS are not decoded
 *
 * A candidate is classified as without DMRS if its z (see nr_pdcch_candidate_dmrs()) is below a threshold t,
 * the smaller of:
 * - a fraction of the z expected for a genuine PDCCH, from a moving average of the coherence of the candidates
 *   carrying accepted DCIs (scale free: no dependency on gain, received power or CORESET occupancy)
 * - a fraction of the z of a genuine PDCCH at the lowest SNR where a DCI with this aggregation level can still be
 *   decoded, so that a DCI received in a fade but still decodable is not skipped
 * No decision is taken without history, or if t < PDCCH_DMRS_ABSENT_TMIN (too few empty candidates rejected:
 * 1 - exp(-0.81) = 56% at t = 0.9). With 1 RX antenna this leaves out only AL16.
 * The DMRS is 1/4 of the PDCCH REs and has no coding gain, so it cannot separate a genuine PDCCH near the
 * decoding limit from noise: in practice decisions are taken for low aggregation levels at good SNR.
 * Simulated (Rayleigh fading per slot and per RB, 1-2 RX antennas): ~75% of empty candidates rejected, decodable
 * DCIs rejected <= 0.13% at 5 dB average SNR, <= 0.01% at 20 dB.
 *
 * One candidate in PDCCH_DMRS_AUDIT_PERIOD classified without DMRS is decoded anyway to monitor the
 * classification: a DCI found there is counted (audited_with_dci) and logged. */
#define PDCCH_DMRS_HIST_MIN 8 // accepted DCIs before using the history
#define PDCCH_DMRS_HIST_ALPHA (1.0f / 16) // moving average weight
#define PDCCH_DMRS_ABSENT_FRACTION 0.3f // threshold as a fraction of the z expected from the history
#define PDCCH_DMRS_ABSENT_LIMIT_FRACTION 0.5f // threshold as a fraction of the z at the decoding limit
#define PDCCH_DMRS_ABSENT_TMIN 0.9f // below, too few empty candidates rejected: no decision
#define PDCCH_DMRS_AUDIT_PERIOD 64 // one candidate classified without DMRS out of this number is decoded anyway
// SNR per RE (dB, 1 RX antenna, AWGN) at which the polar decoder reaches ~1% BLER, for AL 1, 2, 4, 8, 16
static const float pdcch_snr_limit_db[5] = {3.0f, 0.0f, -3.0f, -6.0f, -9.0f};

/// @return true if the candidate is classified as not carrying the expected DMRS, thr: threshold used (0: no decision)
static bool nr_pdcch_dmrs_absent(const nr_ue_pdcch_dmrs_check_t *chk, const nr_pdcch_cand_dmrs_t *cd, int L, int nb_antennas_rx, float *thr)
{
  *thr = 0;
  if (!cd->valid || chk->n_coh < PDCCH_DMRS_HIST_MIN)
    return false;
  const float sqrt_pairs = sqrtf(cd->n_pairs);
  const float z_hist = chk->coh * sqrt_pairs;
  // coherence at the decoding limit: SNR / (1 + SNR) per RX antenna (MRC gain lowers the SNR needed per antenna)
  const int al_idx = L >= 16 ? 4 : L >= 8 ? 3 : L >= 4 ? 2 : L >= 2 ? 1 : 0;
  const float snr_lim = powf(10.0f, pdcch_snr_limit_db[al_idx] / 10) / nb_antennas_rx;
  const float z_lim = snr_lim / (1 + snr_lim) * sqrt_pairs;
  const float t = min(PDCCH_DMRS_ABSENT_FRACTION * z_hist, PDCCH_DMRS_ABSENT_LIMIT_FRACTION * z_lim);
  if (t < PDCCH_DMRS_ABSENT_TMIN)
    return false;
  *thr = t;
  return cd->z < t;
}

/// Updates the moving average of the DMRS coherence with a candidate carrying an accepted DCI
static void nr_pdcch_dmrs_hist_update(nr_ue_pdcch_dmrs_check_t *chk, const nr_pdcch_cand_dmrs_t *cd)
{
  if (!cd->valid)
    return;
  // plain average until the moving average window is filled
  const float a = chk->n_coh < 1.0f / PDCCH_DMRS_HIST_ALPHA ? 1.0f / (chk->n_coh + 1) : PDCCH_DMRS_HIST_ALPHA;
  chk->coh += a * (cd->coh - chk->coh);
  if (chk->n_coh < UINT32_MAX)
    chk->n_coh++;
}

static void nr_dci_decoding_procedure(const UE_nr_rxtx_proc_t *proc,
                                      c16_t *pdcch_e_rx,
                                      fapi_nr_dl_config_dci_dl_pdu_rel15_t *rel15,
                                      const nr_pdcch_cand_bundles_t *cand_bundles,
                                      int B_rb,
                                      const nr_pdcch_dmrs_rb_stats_t *dmrs_stats,
                                      int dmrs_stats_stride_per_symbol,
                                      int nb_antennas_rx,
                                      nr_ue_pdcch_dmrs_check_t *chk,
                                      fapi_nr_dci_indication_t *dci_ind,
                                      nr_decoded_dci_t *decoded,
                                      int start_symbol)
{
  int e_rx_cand_idx = 0;

  for (int j = 0; j < rel15->number_of_candidates; j++) {
    int CCEind = rel15->CCE[j];
    int L = rel15->L[j];

    nr_pdcch_cand_dmrs_t cand_dmrs = {.valid = false};
    float dmrs_thr = 0;
    bool dmrs_absent = false, audit = false;
    if (dmrs_stats) {
      cand_dmrs = nr_pdcch_candidate_dmrs(dmrs_stats,
                                          dmrs_stats_stride_per_symbol,
                                          rel15->coreset.duration,
                                          nb_antennas_rx,
                                          cand_bundles[j].idx,
                                          cand_bundles[j].nb,
                                          B_rb);
      dmrs_absent = nr_pdcch_dmrs_absent(chk, &cand_dmrs, L, nb_antennas_rx, &dmrs_thr);
      chk->scored++;
      if (dmrs_absent) {
        audit = chk->absent % PDCCH_DMRS_AUDIT_PERIOD == 0;
        chk->absent++;
        if (audit)
          chk->audited++;
      }
      LOG_D(NR_PHY_DCI,
            "%4i.%2i PDCCH DMRS candidate %d CCE %d L %d: coh %.3f z %.2f (min bundle %.2f, pairs %d) E/RE %.0f, thr %.2f%s\n",
            proc->frame_rx,
            proc->nr_slot_rx,
            j,
            CCEind,
            L,
            cand_dmrs.coh,
            cand_dmrs.z,
            cand_dmrs.min_bundle_z,
            cand_dmrs.n_pairs,
            cand_dmrs.e_re,
            dmrs_thr,
            dmrs_absent ? (audit ? " -> no DMRS, audit" : " -> no DMRS, skipped") : "");
    }
    if (dmrs_absent && !audit) {
      e_rx_cand_idx += RE_PER_RB_OUT_DMRS * L * 6;
      continue;
    }
    const int n_llr = L * 108;
    const int zero_llrs = nr_pdcch_zero_llrs(&pdcch_e_rx[e_rx_cand_idx], n_llr / 2);
    if (100 * zero_llrs > PDCCH_MAX_ZERO_LLR_PERCENT * n_llr) {
      LOG_D(NR_PHY_DCI,
            "%4i.%2i PDCCH candidate %d CCE %d L %d not decoded: %d zero LLRs out of %d\n",
            proc->frame_rx,
            proc->nr_slot_rx,
            j,
            CCEind,
            L,
            zero_llrs,
            n_llr);
      e_rx_cand_idx += RE_PER_RB_OUT_DMRS * L * 6;
      continue;
    }

    // Loop over possible DCI lengths
    
    for (int k = 0; k < rel15->num_dci_options; k++) {
      int dci_length = rel15->dci_length_options[k];
      if (nr_dci_candidate_already_decoded(dci_ind, decoded, rel15->rnti, dci_length, &rel15->coreset, start_symbol, CCEind, L))
        continue;
      uint64_t dci_estimation[2] = {0};
      LOG_D(NR_PHY_DCI,
            "%4i.%2i Trying DCI candidate %d of %d number of candidates, CCE %d (%d), L %d, length %d, format %d\n",
            proc->frame_rx,
            proc->nr_slot_rx,
            j,
            rel15->number_of_candidates,
            CCEind,
            e_rx_cand_idx,
            L,
            dci_length,
            rel15->dci_format_options[k]);

      rnti_t n_rnti = rel15->rnti;
      polar_decoder_rel_t rel = {.crc_ref = n_rnti};
      const uint32_t crc = nr_pdcch_decode_candidate(&pdcch_e_rx[e_rx_cand_idx],
                                                     rel15,
                                                     L,
                                                     dci_length,
                                                     L * 108,
                                                     NR_POLAR_DCI_MESSAGE_TYPE,
                                                     dci_estimation,
                                                     &rel);

      float rho_thr = 0;
      bool from_noise = false;
      if (crc == n_rnti) {
        from_noise = nr_pdcch_dci_from_noise(&rel, L, dci_length, &rho_thr);
        if (rho_thr > 0)
          chk->dci_checked++;
      }
      if (from_noise) {
        chk->dci_rejected++;
        LOG_D(NR_PHY_DCI,
              "%4i.%2i Rejecting DCI (rnti %x format %d) decoded in candidate CCE %d L %d: decoder rho %.3f < %.3f (K/n %.2f), "
              "DMRS coh %.3f z %.2f, zero LLRs %d/%d\n",
              proc->frame_rx,
              proc->nr_slot_rx,
              n_rnti,
              rel15->dci_format_options[k],
              CCEind,
              L,
              rel.den ? (float)rel.num / rel.den : 0.f,
              rho_thr,
              (float)(dci_length + 24) / rel.n,
              cand_dmrs.coh,
              cand_dmrs.z,
              zero_llrs,
              n_llr);
      } else if (crc == n_rnti) {
        LOG_D(NR_PHY_DCI,
              "(%i.%i) Received DCI indication (rnti %x,dci format %d,n_CCE %d,L %d,payloadSize %d,payload %llx), DMRS coh %.3f "
              "z %.2f, zero LLRs %d/%d, decoder rho %.3f (K/n %.2f)\n",
              proc->frame_rx,
              proc->nr_slot_rx,
              n_rnti,
              rel15->dci_format_options[k],
              CCEind,
              L,
              dci_length,
              *(unsigned long long *)dci_estimation,
              cand_dmrs.coh,
              cand_dmrs.z,
              zero_llrs,
              n_llr,
              rel.den ? (float)rel.num / rel.den : 0.f,
              (float)(dci_length + 24) / rel.n);
        AssertFatal(dci_ind->number_of_dcis < sizeofArray(dci_ind->dci_list), "Fix allocation\n");
        fapi_nr_dci_indication_pdu_t *dci = dci_ind->dci_list + dci_ind->number_of_dcis;
        int n_rb, cset_start;
        get_coreset_rballoc(rel15->coreset.frequency_domain_resource, &n_rb, &cset_start);
        *dci = (fapi_nr_dci_indication_pdu_t){
            .rnti = n_rnti,
            .n_CCE = CCEind,
            // TS 38.213 9.2.1: number of CCEs in the CORESET of the PDCCH reception (not the aggregation level),
            // used for the PUCCH resource index r_PUCCH = floor(2 n_CCE,0 / N_CCE) + 2 delta_PRI
            .N_CCE = n_rb * rel15->coreset.duration / NR_NB_REG_PER_CCE,
            .dci_format = rel15->dci_format_options[k],
            .ss_type = rel15->ss_type_options[k],
            .coreset_type = rel15->coreset.CoreSetType,
        };

        dci->cset_start = rel15->BWPStart + cset_start + rel15->coreset.rb_offset;
        dci->payloadSize = dci_length;
        memcpy(dci->payloadBits, dci_estimation, (dci_length + 7) / 8);
        decoded[dci_ind->number_of_dcis] = (nr_decoded_dci_t){.coreset = &rel15->coreset, .start_symbol = start_symbol, .L = L};
        dci_ind->number_of_dcis++;
        if (dmrs_absent) {
          // audited candidate: this DCI would have been missed
          chk->audited_with_dci++;
          LOG_D(NR_PHY_DCI,
                "%4i.%2i DCI (rnti %x format %d) decoded in candidate CCE %d L %d classified without DMRS: coh %.3f z %.2f thr %.2f\n",
                proc->frame_rx,
                proc->nr_slot_rx,
                n_rnti,
                rel15->dci_format_options[k],
                CCEind,
                L,
                cand_dmrs.coh,
                cand_dmrs.z,
                dmrs_thr);
        } else {
          nr_pdcch_dmrs_hist_update(chk, &cand_dmrs);
        }
        break;    // If DCI is found, no need to check for remaining DCI lengths
      } else {
        LOG_D(NR_PHY_DCI,
              "(%i.%i) Decoded crc %x does not match rnti %x for DCI format %d\n",
              proc->frame_rx,
              proc->nr_slot_rx,
              crc,
              n_rnti,
              rel15->dci_format_options[k]);
      }
    }
    e_rx_cand_idx += RE_PER_RB_OUT_DMRS * L * 6; // e_rx index for next candidate (L CCEs, 6 REGs per CCE and 9 REs per REG )
  }
}

static void nr_sci_decoding_procedure(const UE_nr_rxtx_proc_t *proc,
                                      c16_t *pdcch_e_rx,
                                      fapi_nr_dl_config_dci_dl_pdu_rel15_t *rel15,
                                      sl_nr_sci_indication_t *sci_ind,
                                      uint16_t sl_subch_index)
{
  int e_rx_cand_idx = 0;

  for (int j = 0; j < rel15->number_of_candidates; j++) {
    int CCEind = rel15->CCE[j];
    int L = rel15->L[j];

    // Loop over possible SCI lengths
    for (int k = 0; k < rel15->num_dci_options; k++) {
      int dci_length = rel15->dci_length_options[k];
      uint64_t dci_estimation[2] = {0};
      LOG_D(NR_PHY_DCI,
            "%4i.%2i Trying SCI candidate %d of %d number of candidates, CCE %d (%d), L %d, length %d, format %d\n",
            proc->frame_rx,
            proc->nr_slot_rx,
            j,
            rel15->number_of_candidates,
            CCEind,
            e_rx_cand_idx,
            L,
            dci_length,
            rel15->dci_format_options[k]);

      const uint32_t crc = nr_pdcch_decode_candidate(&pdcch_e_rx[e_rx_cand_idx],
                                                     rel15,
                                                     L,
                                                     dci_length,
                                                     L * 18,
                                                     NR_POLAR_SCI_MESSAGE_TYPE,
                                                     dci_estimation,
                                                     NULL);

      rnti_t n_rnti = rel15->rnti;
      if (crc == n_rnti) {
        LOG_D(NR_PHY_DCI,
              "(%i.%i) Received SCI indication (rnti %x,dci format %d,n_CCE %d,payloadSize %d,payload %llx)\n",
              proc->frame_rx,
              proc->nr_slot_rx,
              n_rnti,
              rel15->dci_format_options[k],
              CCEind,
              dci_length,
              *(unsigned long long *)dci_estimation);
        sl_nr_sci_indication_pdu_t *sci = &sci_ind->sci_pdu[sci_ind->number_of_SCIs];
        *sci = (sl_nr_sci_indication_pdu_t){
            .sci_format_type = SL_SCI_FORMAT_1A_ON_PSCCH,
            .subch_index = sl_subch_index,
            .pscch_rsrp = 0,
            .sci_payloadlen =  dci_length,
            .Nid = nr_sl_sci1_nid(dci_estimation[0], dci_length)
        };
        memcpy(sci->sci_payloadBits,&dci_estimation,8);
        sci_ind->number_of_SCIs++;
        break;    // If SCI is found, no need to check for remaining DCI lengths
      } else {
        LOG_D(NR_PHY_DCI,
              "(%i.%i) Decoded crc %x does not match rnti %x for DCI format %d\n",
              proc->frame_rx,
              proc->nr_slot_rx,
              crc,
              n_rnti,
              rel15->dci_format_options[k]);
      }
    }
    e_rx_cand_idx += RE_PER_RB_OUT_DMRS * L * 6; // e_rx index for next candidate (L CCEs, 6 REGs per CCE and 9 REs per REG )
  }
}

/* Decode DCI from LLRs for each Search-Space and send to MAC */
void nr_pdcch_dci_indication(const UE_nr_rxtx_proc_t *proc,
                             int llr_size,
                             int max_monOcc,
                             PHY_VARS_NR_UE *ue,
                             nr_phy_data_t *phy_data,
                             c16_t llr[phy_data->phy_pdcch_config.nb_search_space][max_monOcc][llr_size],
                             int sci_indication,
                             int max_symb,
                             const nr_pdcch_dmrs_rb_stats_t *dmrs_stats)
{
  const int max_rb = llr_size / max_symb / RE_PER_RB_OUT_DMRS;
  NR_UE_PDCCH_CONFIG *phy_pdcch_config = &phy_data->phy_pdcch_config;

  fapi_nr_dci_indication_t dci_ind = {.SFN = proc->frame_rx, .slot = proc->nr_slot_rx};
  nr_decoded_dci_t decoded[sizeofArray(dci_ind.dci_list)];
  sl_nr_sci_indication_t sci_ind = {.sfn = proc->frame_rx, .slot = proc->nr_slot_rx};
  

  for (int ss_idx = 0; ss_idx < phy_pdcch_config->nb_search_space; ss_idx++) {
    fapi_nr_dl_config_dci_dl_pdu_rel15_t *rel15 = &phy_pdcch_config->pdcch_config[ss_idx];
    uint8_t start_symb[NR_SYMBOLS_PER_SLOT] = {0};
    const int num_monitoring_occ = get_pdcch_mon_occasions_slot(rel15, ue->frame_parms.symbols_per_slot, start_symb);
    const int llr_stride = llr_size / rel15->coreset.duration;
    int n_rb, cset_start;
    if (!sci_indication) {
      get_coreset_rballoc(rel15->coreset.frequency_domain_resource, &n_rb, &cset_start);
    } else {
      cset_start = rel15->coreset.frequency_domain_resource[0]; // DIAG: was swapped (n_rb<-[0])
      n_rb = rel15->coreset.frequency_domain_resource[1];
    }
    // REG bundles of the candidates, the same in all monitoring occasions
    nr_pdcch_cand_bundles_t cand_bundles[rel15->number_of_candidates + 1];
    int B_rb = 0;
    for (int c = 0; c < rel15->number_of_candidates && !sci_indication; c++)
      cand_bundles[c].nb = nr_pdcch_candidate_bundles(n_rb,
                                                      rel15->coreset.duration,
                                                      rel15->coreset.RegBundleSize,
                                                      rel15->coreset.InterleaverSize,
                                                      rel15->coreset.ShiftIndex,
                                                      rel15->CCE[c],
                                                      rel15->L[c],
                                                      cand_bundles[c].idx,
                                                      &B_rb);
    for (int m = 0; m < num_monitoring_occ; m++) {
      /// PDCCH/DCI e-sequence (input to rate matching).
      c16_t pdcch_e_rx[NR_MAX_PDCCH_SIZE];

      nr_pdcch_demapping_deinterleaving(n_rb,
                                        llr[ss_idx][m],
                                        pdcch_e_rx,
                                        rel15->coreset.duration,
                                        rel15->number_of_candidates,
                                        cand_bundles,
                                        B_rb,
                                        llr_stride,
                                        sci_indication);

      if (sci_indication) {
        nr_sci_decoding_procedure(proc, pdcch_e_rx, rel15, &sci_ind, ss_idx);
      } else {
        const nr_pdcch_dmrs_rb_stats_t *st = NULL;
        if (dmrs_stats && nr_pdcch_dmrs_stats_enabled(rel15, sci_indication))
          st = dmrs_stats + (ss_idx * max_monOcc + m) * max_symb * max_rb;
        nr_dci_decoding_procedure(proc,
                                  pdcch_e_rx,
                                  rel15,
                                  cand_bundles,
                                  B_rb,
                                  st,
                                  max_rb,
                                  ue->frame_parms.nb_antennas_rx,
                                  &ue->pdcch_dmrs_check,
                                  &dci_ind,
                                  decoded,
                                  start_symb[m]);
      }
    }
  }


  for (int i = 0; i < (sci_indication? sci_ind.number_of_SCIs : dci_ind.number_of_dcis); i++) {
    LOG_D(PHY,
          "Frame.slot: %d.%d: DCI %i of %d total DCIs found --> %s %x : format %d\n",
          proc->frame_rx,
          proc->nr_slot_rx,
          i + 1,
          sci_indication ? sci_ind.number_of_SCIs : dci_ind.number_of_dcis,
          sci_indication ? "Nid" : "RNTI",
          sci_indication ? sci_ind.sci_pdu[i].Nid : dci_ind.dci_list[i].rnti,
          sci_indication ? sci_ind.sci_pdu[i].sci_format_type : dci_ind.dci_list[i].dci_format);
  }

  const nr_ue_pdcch_dmrs_check_t *chk = &ue->pdcch_dmrs_check;
  if (!sci_indication && proc->frame_rx % 256 == 0 && proc->nr_slot_rx == 0)
    LOG_D(NR_PHY_DCI,
          "PDCCH DMRS check: %lu candidates scored, %lu without DMRS (not decoded), %lu audited, %lu audited with a DCI, genuine coh %.3f\n",
          (unsigned long)chk->scored,
          (unsigned long)chk->absent,
          (unsigned long)chk->audited,
          (unsigned long)chk->audited_with_dci,
          chk->coh);
  if (!sci_indication && proc->frame_rx % 256 == 0 && proc->nr_slot_rx == 0)
    LOG_D(NR_PHY_DCI,
          "PDCCH decoder check: %lu DCIs checked, %lu rejected\n",
          (unsigned long)chk->dci_checked,
          (unsigned long)chk->dci_rejected);

  /* Send to MAC */
  if (sci_indication) {
    nr_sidelink_indication_t sl_indication = {.module_id = ue->Mod_id,
                                              .hfn_rx = proc->hfn_rx,
                                              .frame_rx = proc->frame_rx,
                                              .slot_rx = proc->nr_slot_rx,
                                              .hfn_tx = proc->hfn_tx,
                                              .frame_tx = proc->frame_tx,
                                              .slot_tx = proc->nr_slot_tx,
                                              .slot_type = SIDELINK_SLOT_TYPE_RX,
                                              .sci_ind = &sci_ind,
                                              .phy_data = phy_data};
    ue->if_inst->sl_indication(&sl_indication);
  }
  else {
    nr_downlink_indication_t dl_indication = (nr_downlink_indication_t){.gNB_index = proc->gNB_id,
                                                                        .module_id = ue->Mod_id,
                                                                        .cc_id = ue->CC_id,
                                                                        .hfn = proc->hfn_rx,
                                                                        .frame = proc->frame_rx,
                                                                        .slot = proc->nr_slot_rx,
                                                                        .phy_data = phy_data,
                                                                        .dci_ind = &dci_ind};
    ue->if_inst->dl_indication(&dl_indication);
  }
  phy_pdcch_config->nb_search_space = 0;
  
}
