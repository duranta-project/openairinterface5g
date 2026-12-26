/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/*!
 * \brief Top-level routines for demodulating the PDSCH physical channel from 38-211, V15.2 2018-06
 */

#include "PHY/NR_REFSIG/ptrs_nr.h"
#include "PHY/NR_REFSIG/nr_refsig.h"
#include "common/platform_constants.h"
#include "nr_phy_common.h"
#include "nr_channel_compensation.h"
#include "nr_compute_llr.h"
#include "nr_layer_demapping.h"
#include "PHY/defs_nr_UE.h"
#include "nr_transport_proto_ue.h"
#include "T.h"
#include "bits.h"
#include "PHY/NR_REFSIG/dmrs_nr.h"
#include "common/utils/nr/nr_common.h"
#include "utils.h"
#include <complex.h>
#include "openair1/PHY/TOOLS/phy_scope_interface.h"
#include "nfapi/open-nFAPI/nfapi/public_inc/nfapi_nr_interface.h"
#include <stdint.h>

// #define DEBUG_HARQ(a...) printf(a)
#define DEBUG_HARQ(...)
//#define DEBUG_DLSCH_DEMOD
//#define DEBUG_PDSCH_RX

#define print_ints(s,x) printf("%s = %d %d %d %d\n",s,(x)[0],(x)[1],(x)[2],(x)[3])
#define print_shorts(s,x) printf("%s = [%d+j*%d, %d+j*%d, %d+j*%d, %d+j*%d]\n",s,(x)[0],(x)[1],(x)[2],(x)[3],(x)[4],(x)[5],(x)[6],(x)[7])

//==============================================================================================
// Pre-processing for LLR computation
//==============================================================================================

static void nr_dlsch_channel_level_median(uint32_t rx_size_symbol,
                                          c16_t dl_ch_estimates_ext[][rx_size_symbol],
                                          int32_t median[MAX_ANT][MAX_ANT],
                                          int n_tx,
                                          int n_rx,
                                          int length)
{
  for (int aatx = 0; aatx < n_tx; aatx++) {
    for (int aarx = 0; aarx < n_rx; aarx++) {
      int64_t max = median[aatx][aarx]; // initialize the med point for max
      int64_t min = median[aatx][aarx]; // initialize the med point for min
      simde__m128i *dl_ch128 = (simde__m128i *)dl_ch_estimates_ext[aatx * n_rx + aarx];

      const int length2 = length >> 2; // length = number of REs, hence length2=nb_REs*(32/128) in SIMD loop

      for (int ii = 0; ii < length2; ii++) {
        simde__m128i norm128D =
            simde_mm_srai_epi32(simde_mm_madd_epi16(*dl_ch128, *dl_ch128), 2); //[|H_0|²/4 |H_1|²/4 |H_2|²/4 |H_3|²/4]
        int32_t *tmp = (int32_t *)&norm128D;
        int64_t norm_pack = (int64_t)tmp[0] + tmp[1] + tmp[2] + tmp[3];

        if (norm_pack > max)
          max = norm_pack;
        if (norm_pack < min)
          min = norm_pack;
        dl_ch128+=1;
      }

      median[aatx][aarx] = (max + min) >> 1;
      LOG_D(PHY, "Channel level  median [%d][%d]: %d max = %ld min = %ld\n", aatx, aarx, median[aatx][aarx], max, min);
    }
  }
}

//==============================================================================================
// Extraction functions
//==============================================================================================

static void nr_dlsch_extract_rbs(uint32_t rxdataF_sz,
                                 c16_t rxdataF[][rxdataF_sz],
                                 uint32_t rx_size_symbol,
                                 uint32_t pdsch_est_size,
                                 int32_t dl_ch_estimates[][pdsch_est_size],
                                 c16_t rxdataF_ext[][rx_size_symbol],
                                 c16_t dl_ch_estimates_ext[][rx_size_symbol],
                                 unsigned char symbol,
                                 uint8_t pilots,
                                 const fapi_nr_dl_config_dlsch_pdu_rel15_t *dlsch_config,
                                 const freq_alloc_bitmap_t *freq_alloc,
                                 uint8_t Nl,
                                 NR_DL_FRAME_PARMS *fp,
                                 uint32_t csi_res_bitmap,
                                 int chest_time_type,
                                 uint16_t rnti,
                                 bool is_ptrs)
{
  int config_type = dlsch_config->dmrsConfigType;
  int n_dmrs_cdm_groups = dlsch_config->n_dmrs_cdm_groups;
  if (config_type == NFAPI_NR_DMRS_TYPE1)
    AssertFatal(n_dmrs_cdm_groups == 1
                || n_dmrs_cdm_groups == 2,
                "n_dmrs_cdm_groups %d is illegal\n",
                n_dmrs_cdm_groups);
  else
    AssertFatal(n_dmrs_cdm_groups == 1
                || n_dmrs_cdm_groups == 2 
                || n_dmrs_cdm_groups == 3,
                "n_dmrs_cdm_groups %d is illegal\n",
                n_dmrs_cdm_groups);

  uint32_t dmrs_rb_bitmap = 0;
  if (pilots) {
    dmrs_rb_bitmap = 0xfff; // all REs taken by dmrs
    if (config_type == NFAPI_NR_DMRS_TYPE1 && n_dmrs_cdm_groups == 1)
      dmrs_rb_bitmap = 0x555; // alternating REs starting from 0
    if (config_type == NFAPI_NR_DMRS_TYPE2 && n_dmrs_cdm_groups == 1)
      dmrs_rb_bitmap = 0xc3;  // REs 0,1 and 6,7
    if (config_type == NFAPI_NR_DMRS_TYPE2 && n_dmrs_cdm_groups == 2)
      dmrs_rb_bitmap = 0x3cf;  // REs 0,1,2,3 and 6,7,8,9
  }

  // csi_res_bitmap LS 16 bits for even RBs, MS 16 bits for odd RBs
  uint32_t csi_res_even = csi_res_bitmap & 0xfff;
  uint32_t csi_res_odd = (csi_res_bitmap >> 16) & 0xfff;
  AssertFatal((dmrs_rb_bitmap & csi_res_even) == 0, "DMRS RE overlapping with CSI RE, it shouldn't happen\n");
  AssertFatal((dmrs_rb_bitmap & csi_res_odd) == 0, "DMRS RE overlapping with CSI RE, it shouldn't happen\n");
  uint32_t dmrs_csi_overlap_even = csi_res_even | dmrs_rb_bitmap;
  uint32_t dmrs_csi_overlap_odd = csi_res_odd | dmrs_rb_bitmap;
  int8_t validDmrsEst;
  if (chest_time_type == 0)
    validDmrsEst = get_valid_dmrs_idx_for_channel_est(dlsch_config->dlDmrsSymbPos, symbol);
  else
    validDmrsEst = get_next_dmrs_symbol_in_slot(dlsch_config->dlDmrsSymbPos, 0, 14); // get first dmrs symbol index

  const uint k_rb_ref = is_ptrs ? get_ptrs_k_RB(freq_alloc->num_rbs, dlsch_config->PTRSFreqDensity, rnti) : 0;
  const uint k_ptrs = dlsch_config->PTRSFreqDensity;
  const uint k_re_ref = dlsch_config->PTRSReOffset;
  int pos = 0;
  int block_start, block_end;
  int offset = 0;
  while (find_next_rb_block(freq_alloc->bitmap, dlsch_config->BWPSize, &pos, &block_start, &block_end)) {
    int start_rb = block_start + dlsch_config->BWPStart;
    int nb_rb = block_end - block_start + 1;
    const int start_re = start_rb * NR_NB_SC_PER_RB;
    for (int aarx = 0; aarx < fp->nb_antennas_rx; aarx++) {
      c16_t *rxF_ext = rxdataF_ext[aarx] + offset;
      c16_t *rxF = &rxdataF[aarx][symbol * fp->ofdm_symbol_size];
      for (int l = 0; l < Nl; l++) {
        int32_t *dl_ch0 = &dl_ch_estimates[(l * fp->nb_antennas_rx) + aarx][validDmrsEst * fp->ofdm_symbol_size];
        c16_t *dl_ch0_ext = dl_ch_estimates_ext[(l * fp->nb_antennas_rx) + aarx] + offset;
        if (!is_ptrs && pilots == 0 && csi_res_bitmap == 0) { // data symbol only
          if (l == 0)
            memcpy(rxF_ext, &rxF[start_re], nb_rb * NR_NB_SC_PER_RB * sizeof(int32_t));
          memcpy(dl_ch0_ext, dl_ch0, nb_rb * NR_NB_SC_PER_RB * sizeof(int32_t));
        } else {
          int j = 0;
          int k = start_re;
          for (int rb = start_rb; rb < start_rb + nb_rb; rb++) {
            const uint start_rb_alloc = freq_alloc->first_rb + dlsch_config->BWPStart;
            uint16_t ptrs_re_map = is_ptrs ? get_ptrs_re_bitmap(rb - start_rb_alloc, k_re_ref, k_ptrs, k_rb_ref) : 0;
            uint32_t overlap_map = (ptrs_re_map & 0xfff) | (rb % 2 ? dmrs_csi_overlap_odd : dmrs_csi_overlap_even);
            for (int re = 0; re < NR_NB_SC_PER_RB; re++) {
              if (((overlap_map >> re) & 0x01) == 0) {
                // DATA RE
                if (l == 0)
                  rxF_ext[j] = rxF[k];
                dl_ch0_ext[j] = *(c16_t *)(dl_ch0 + re);
                j++;
              }
              k++;
            }
            dl_ch0 += 12;
          }
        }
      }
    }
    offset += nb_rb * NR_NB_SC_PER_RB;
  }
}

// Descramble this symbol's codeword LLR slice in place (+-1 sequence, int16 mullo: bit-exact with
// the whole-codeword unscrambling pass it replaces).
static void nr_dlsch_descramble_symbol(int16_t *llr, const int16_t *scramble, int n)
{
  int i = 0;
  for (; i + 16 <= n; i += 16) {
    simde__m256i v = simde_mm256_loadu_si256((const simde__m256i *)&llr[i]);
    simde__m256i q = simde_mm256_loadu_si256((const simde__m256i *)&scramble[i]);
    simde_mm256_storeu_si256((simde__m256i *)&llr[i], simde_mm256_mullo_epi16(v, q));
  }
  for (; i < n; i++)
    llr[i] = llr[i] * scramble[i];
}

// REs of the symbol the CSI-RS for rate matching occupy, per RB (build_csi_overlap_bitmap)
static uint32_t pdsch_csi_bitmap(const fapi_nr_dl_config_dlsch_pdu_rel15_t *dlsch_config, int symbol)
{
  uint32_t bitmap = 0;
  for (int i = 0; i < dlsch_config->numCsiRsForRateMatching; i++) {
    const fapi_nr_dl_config_csirs_pdu_rel15_t *c = &dlsch_config->csiRsForRateMatching[i];
    bitmap |= build_csi_overlap_bitmap(c->row, c->symb_l0, c->symb_l1, c->freq_density, c->freq_domain, symbol);
  }
  return bitmap;
}

// data REs of the symbol in the allocation: without DMRS, PTRS (ptrs_re_per_symbol) and CSI-RS REs
static uint32_t pdsch_nb_re(const fapi_nr_dl_config_dlsch_pdu_rel15_t *dlsch_config,
                            const freq_alloc_bitmap_t *freq_alloc,
                            int symbol,
                            uint32_t csi_res_bitmap,
                            uint ptrs_re_per_symbol)
{
  const int nb_rb_pdsch = freq_alloc->num_rbs;
  const uint8_t pilots = (dlsch_config->dlDmrsSymbPos >> symbol) & 1;
  uint32_t nb_re_pdsch =
      pilots == 1 ? (dlsch_config->dmrsConfigType == NFAPI_NR_DMRS_TYPE1 ? nb_rb_pdsch * (12 - 6 * dlsch_config->n_dmrs_cdm_groups)
                                                                         : nb_rb_pdsch * (12 - 4 * dlsch_config->n_dmrs_cdm_groups))
                  : nb_rb_pdsch * 12;
  nb_re_pdsch -= ptrs_re_per_symbol;
  // Subtract CSI-RS REs from PDSCH RE count
  if (csi_res_bitmap != 0) {
    uint32_t csi_re_count = 0;
    uint32_t csi_res_even = csi_res_bitmap & 0xfff;
    uint32_t csi_res_odd = (csi_res_bitmap >> 16) & 0xfff;
    uint32_t count_even = count_bits(&csi_res_even, 1);
    uint32_t count_odd = count_bits(&csi_res_odd, 1);
    int start = freq_alloc->first_rb + dlsch_config->BWPStart;
    int end = freq_alloc->last_rb + 1;
    for (int rb = start; rb < end; rb++) {
      if ((freq_alloc->bitmap[rb / 32] >> (rb % 32)) & 0x01)
        csi_re_count += (rb % 2 == 0) ? count_even : count_odd;
    }
    nb_re_pdsch = (nb_re_pdsch > csi_re_count) ? (nb_re_pdsch - csi_re_count) : 0;
    if (csi_re_count > 0)
      LOG_D(NR_PHY, "[CSI OVERLAP] symbol %d: %d CSI-RS REs skipped, %d data REs extracted\n", symbol, csi_re_count, nb_re_pdsch);
  }
  return nb_re_pdsch;
}

// Output shift of the LLRs (log2_maxh) from the extracted channel estimates of the first data symbol
static int32_t pdsch_log2_maxh(const UE_nr_rxtx_proc_t *proc,
                               const NR_UE_DLSCH_t *dlsch,
                               nr_mimo_rx_t mimo_rx,
                               bool window,
                               int nbRx,
                               uint32_t rx_size_symbol,
                               c16_t dl_ch_estimates_ext[][rx_size_symbol],
                               uint32_t nb_re_pdsch)
{
  const int nl = dlsch->cw_info.Nl;
  c16_t(*chFext)[nbRx][rx_size_symbol] = (void *)dl_ch_estimates_ext;
  int32_t avg[nl][nbRx];
  for (int i = 0; i < nl; i++)
    nr_channel_level(rx_size_symbol, chFext[i], nbRx, avg[i], nb_re_pdsch);
  int avgs = 0;
  int32_t median[MAX_ANT][MAX_ANT];
  for (int l = 0; l < nl; l++)
    for (int aarx = 0; aarx < nbRx; aarx++) {
      avgs = cmax(avgs, avg[l][aarx]);
      LOG_D(PHY, "avg_%d_%d Power per SC is %d\n", aarx, l, avg[l][aarx]);
      median[l][aarx] = avg[l][aarx];
    }

  if (nl > 1) {
    nr_dlsch_channel_level_median(rx_size_symbol, dl_ch_estimates_ext, median, nl, nbRx, nb_re_pdsch);
    for (int l = 0; l < nl; l++) {
      for (int aarx = 0; aarx < nbRx; aarx++) {
        avgs = cmax(avgs, median[l][aarx]);
      }
    }
  }
  // Output shift: half channel energy (log2|h|^2/2) + MRC antenna gain.
  // Single-layer adds +1 guard bit (raw peak); multi-layer uses median so no guard needed.
  // Multi-layer receivers (ML, L-best and the MMSE = L-best at L = 1; 3 and 4 layers are deflated to 2): the
  // input level is capped (nr_2layer_log2_maxh) so a hot input cannot overflow the quadratic metrics, and the
  // offset is mod-order-dependent (nr_ml_llr_maxh_off) so the LLRs don't saturate at low mod orders.
  int32_t log2_maxh;
  if (nl == 1)
    log2_maxh = (log2_approx(avgs) >> 1) + 1 + log2_approx(nbRx >> 1);
  else
    log2_maxh = nr_2layer_log2_maxh(avgs, dlsch->cw_info.qamModOrder, mimo_rx == NR_MIMO_RX_MMSE)
                + nr_ml_llr_maxh_off(dlsch->cw_info.qamModOrder, window) + nr_deflation_maxh_off(nl, dlsch->cw_info.qamModOrder)
                + log2_approx(nbRx >> 1);
  LOG_D(PHY, "[DLSCH] AbsSubframe %d.%d log2_maxh = %d (%d)\n", proc->frame_rx % 1024, proc->nr_slot_rx, log2_maxh, avgs);
#if T_TRACER
  T(T_UE_PHY_PDSCH_ENERGY,
    T_INT(proc->gNB_id),
    T_INT(proc->frame_rx % 1024),
    T_INT(proc->nr_slot_rx),
    T_INT(avg[0][0]), // layer 0, antenna 0
    T_INT(nbRx > 1 ? avg[0][1] : 0), // layer 0, antenna 1
    T_INT(nl > 1 ? avg[1][0] : 0), // layer 1, antenna 0
    T_INT(nl > 1 && nbRx > 1 ? avg[1][1] : 0)); // layer 1, antenna 1
#endif
  return log2_maxh;
}

/* Main Function */

uint32_t nr_rx_pdsch(PHY_VARS_NR_UE *ue,
                     const UE_nr_rxtx_proc_t *proc,
                     NR_UE_DLSCH_t *dlsch,
                     const freq_alloc_bitmap_t *freq_alloc,
                     fapi_nr_dl_config_dlsch_pdu_rel15_t *dlsch_config,
                     NR_DL_UE_HARQ_t *dlsch_harq,
                     unsigned char symbol,
                     bool first_symbol_flag,
                     unsigned char harq_pid,
                     uint32_t pdsch_est_size,
                     int32_t dl_ch_estimates[][pdsch_est_size],
                     int16_t *llr,
                     c16_t (*rxdataF)[ue->frame_parms.samples_per_slot_wCP],
                     int32_t *log2_maxh,
                     uint32_t pdsch_buf_size_max,
                     int nbRx,
                     int max_layers,
                     c16_t rxdataF_comp[][pdsch_buf_size_max],
                     c16_t dl_ch_mag[][pdsch_buf_size_max],
                     c16_t dl_ch_magb[][pdsch_buf_size_max],
                     c16_t dl_ch_magr[][pdsch_buf_size_max],
                     c16_t ptrs_phase,
                     uint ptrs_re_per_symbol,
                     uint32_t nvar,
                     pdsch_scope_req_t *scope_req,
                     c16_t rho_dl[][pdsch_buf_size_max],
                     uint16_t is_ptrs,
                     const int16_t *scramble)
{
  NR_DL_FRAME_PARMS *fp = &ue->frame_parms;
  const int nl = dlsch->cw_info.Nl;
  const int matrixSz = nbRx * nl;
  const uint32_t rx_size_symbol = ceil_mod(freq_alloc->num_rbs * NR_NB_SC_PER_RB, 16);
  __attribute__((aligned(64))) c16_t dl_ch_estimates_ext[matrixSz][rx_size_symbol];

  // Multi-layer detector of the L-best family (--pdsch-mimo-receiver; mmse = L = 1), as on the gNB. 3 and 4 layers are
  // deflated to 2 per target layer.
  const nr_mimo_rx_t mimo_rx = nr_mimo_rx_resolve(ue->pdsch_mimo_rx, dlsch->cw_info.qamModOrder, nbRx, nl);
  const int lbest = nr_mimo_rx_lbest(mimo_rx, ue->pdsch_mimo_hires);
  const bool window = lbest == NR_LBEST_WINDOW || lbest == NR_LBEST_WINDOW_HIRES;

  // Reinterpret flat dl_ch_estimates_ext as [nl][nbRx][rx_size_symbol]
  c16_t(*chFext)[nbRx][rx_size_symbol] = (void *)dl_ch_estimates_ext;

  c16_t *p_rxComp[nl];
  for (int l = 0; l < nl; l++)
    p_rxComp[l] = rxdataF_comp[l];

  const int frame = proc->frame_rx;
  const int nr_slot_rx = proc->nr_slot_rx;
  uint8_t slot = 0;

  uint32_t nb_re_pdsch = 0; // overwritten with the real RE count below
  DevAssert(dlsch_harq);

  if(symbol > fp->symbols_per_slot >> 1)
    slot = 1;

  uint8_t pilots = (dlsch_config->dlDmrsSymbPos >> symbol) & 1;

  // rho = full nl x nl Gram (H^H H), read by the 2-layer receivers
  const bool need_rho = (nl == 2);

  int nb_rb_pdsch = freq_alloc->num_rbs;
  const uint32_t csi_res_bitmap = pdsch_csi_bitmap(dlsch_config, symbol);
  LOG_D(PHY, "%d.%d symbol %d csi overlap bitmap %d\n", frame, nr_slot_rx, symbol, csi_res_bitmap);

  nb_re_pdsch = pdsch_nb_re(dlsch_config, freq_alloc, symbol, csi_res_bitmap, ptrs_re_per_symbol);

  if (nb_re_pdsch == 0) {
    // Symbol fully occupied by DMRS with no multiplexed data (e.g. DMRS Type 1 with
    // n_dmrs_cdm_groups == 2): a normal condition, not an error. Nothing to compute here.
    return 0;
  }

  //----------------------------------------------------------
  //--------------------- RBs extraction ---------------------
  //----------------------------------------------------------
  const bool meas_enabled = cpumeas(CPUMEAS_GETSTATE);

  start_meas_nr_ue_phy(ue, DLSCH_EXTRACT_RBS_STATS);
  __attribute__((aligned(64))) c16_t rxdataF_ext[nbRx][rx_size_symbol];
  memset(rxdataF_ext, 0, sizeof(rxdataF_ext));

  nr_dlsch_extract_rbs(fp->samples_per_slot_wCP,
                       rxdataF,
                       rx_size_symbol,
                       pdsch_est_size,
                       dl_ch_estimates,
                       rxdataF_ext,
                       dl_ch_estimates_ext,
                       symbol,
                       pilots,
                       dlsch_config,
                       freq_alloc,
                       nl,
                       fp,
                       csi_res_bitmap,
                       ue->chest_time,
                       dlsch->rnti,
                       is_ptrs);
  stop_meas_nr_ue_phy(ue, DLSCH_EXTRACT_RBS_STATS);
  if (scope_req->copy_chanest_to_scope) {
    size_t size = sizeof(c16_t) * nb_rb_pdsch * NR_NB_SC_PER_RB;
    int copy_index = symbol - dlsch_config->start_symbol;
    int offset = copy_index * size;
    UEscopeCopyUnsafe(ue, pdschChanEstimates, dl_ch_estimates_ext[0], size, offset, copy_index);
  }
  if (meas_enabled) {
    LOG_D(PHY,
          "[AbsSFN %u.%d] Slot%d Symbol %d: Pilot/Data extraction %5.2f \n",
          frame,
          nr_slot_rx,
          slot,
          symbol,
          ue->phy_cpu_stats.cpu_time_stats[DLSCH_EXTRACT_RBS_STATS].p_time / (1000.0));
  }
  if (ue->phy_sim_pdsch_rxdataF_ext)
    memcpy(ue->phy_sim_pdsch_rxdataF_ext + symbol * sizeof(rxdataF_ext), rxdataF_ext, sizeof(rxdataF_ext));

  if (scope_req->copy_rxdataF_to_scope) {
    size_t size = sizeof(c16_t) * nb_re_pdsch;
    int copy_index = symbol - dlsch_config->start_symbol;
    UEscopeCopyUnsafe(ue, pdschRxdataF, rxdataF_ext[0], size, scope_req->scope_rxdataF_offset, copy_index);
    scope_req->scope_rxdataF_offset += size;
  }

  //----------------------------------------------------------
  //--------------------- Channel Level Calc. ----------------
  //----------------------------------------------------------
  start_meas_nr_ue_phy(ue, DLSCH_CHANNEL_LEVEL_STATS);
  if (first_symbol_flag)
    *log2_maxh = pdsch_log2_maxh(proc, dlsch, mimo_rx, window, nbRx, rx_size_symbol, dl_ch_estimates_ext, nb_re_pdsch);
  stop_meas_nr_ue_phy(ue, DLSCH_CHANNEL_LEVEL_STATS);
  if (meas_enabled) {
    LOG_D(PHY,
          "[AbsSFN %u.%d] Slot%d Symbol %d first_symbol_flag %d: Channel Level  %5.2f \n",
          frame,
          nr_slot_rx,
          slot,
          symbol,
          first_symbol_flag,
          ue->phy_cpu_stats.cpu_time_stats[DLSCH_CHANNEL_LEVEL_STATS].p_time / (1000.0));
  }

  //----------------------------------------------------------
  //--------------------- channel compensation ---------------
  //----------------------------------------------------------
  // Fused single-layer inner RX (OAI_FUSE): skip the standalone MRC compensation here;
  // nr_inner_rx_1layer in the LLR block below does MRC+LLR tiled in L1 (no rxComp/mag round-trip,
  // PTRS CPE applied inline). Not while the scope taps the compensated symbol: the fused path never
  // materializes rxdataF_comp (so under OAI_FUSE the dlsim rxF_comp debug dump is stale too).
  static int fuse_env = -1;
  if (fuse_env < 0) {
    const char *e = getenv("OAI_FUSE");
    fuse_env = e ? atoi(e) : 0;
  }
  const bool fuse_1layer = fuse_env && (nl == 1) && !scope_req->copy_rxdataF_comp_to_scope;
  // Fused 2-layer detector (MRC + Gram + detector, nr_inner_rx_2layer_fused): in FP16 for 64/256QAM on CPUs running
  // the detector in FP16 (no int16 compensation), int16 with OAI_FUSE (not L = 1)
  const bool fuse_2layer_ml = (nl == 2) && nr_inner_rx_2layer_fused(fuse_env, dlsch->cw_info.qamModOrder, nb_re_pdsch, lbest)
                              && !scope_req->copy_rxdataF_comp_to_scope;

  start_meas_nr_ue_phy(ue, DLSCH_CHANNEL_COMPENSATION_STATS);
  uint8_t qam_orders[nl];
  for (int qam_idx = 0; qam_idx < nl; qam_idx++)
    qam_orders[qam_idx] = dlsch->cw_info.qamModOrder;
  // 3 and 4 layers: the deflation starts from the extracted symbols, only the scope and the T tracer read the compensated
  // ones (the dlsim rxF_comp dump is stale)
  bool need_comp = nl <= 2 || scope_req->copy_rxdataF_comp_to_scope;
#if T_TRACER
  need_comp |= T_ACTIVE(T_UE_PHY_PDSCH_IQ) != 0;
#endif
  if (!fuse_1layer && !fuse_2layer_ml && need_comp)
    nr_channel_compensation(rx_size_symbol,
                            pdsch_buf_size_max,
                            nbRx,
                            nl,
                            rxdataF_ext,
                            chFext,
                            dl_ch_mag,
                            dl_ch_magb,
                            dl_ch_magr,
                            p_rxComp,
                            need_rho ? (c16_t(*)[nl][pdsch_buf_size_max])rho_dl : NULL,
                            ptrs_phase,
                            qam_orders,
                            0, // symbol already baked into p_rxComp
                            *log2_maxh);
  stop_meas_nr_ue_phy(ue, DLSCH_CHANNEL_COMPENSATION_STATS);
  if (meas_enabled) {
    LOG_D(PHY,
          "[AbsSFN %u.%d] Slot%d Symbol %d log2_maxh %d Channel Comp  %5.2f \n",
          frame,
          nr_slot_rx,
          slot,
          symbol,
          *log2_maxh,
          ue->phy_cpu_stats.cpu_time_stats[DLSCH_CHANNEL_COMPENSATION_STATS].p_time / (1000.0));
  }
  // Please keep it: useful for debugging
#ifdef DEBUG_PDSCH_RX
  char filename[50];
  snprintf(filename, 50, "rxdataF0_symb_%d_nr_slot_rx_%d.m", symbol, nr_slot_rx);
  write_output(filename, "rxdataF0", &rxdataF[0][symbol * fp->ofdm_symbol_size], fp->ofdm_symbol_size, 1, 1);
  snprintf(filename, 50, "dl_ch_estimates0_symb_%d_nr_slot_rx_%d.m", symbol, nr_slot_rx);
  write_output(filename, "dl_ch_estimates0", &dl_ch_estimates[0][symbol * fp->ofdm_symbol_size], fp->ofdm_symbol_size, 1, 1);
  snprintf(filename, 50, "rxdataF_ext0_symb_%d_nr_slot_rx_%d.m", symbol, nr_slot_rx);
  write_output(filename, "rxdataF_ext0", &rxdataF_ext[0][0], rx_size_symbol, 1, 1);
  snprintf(filename, 50, "dl_ch_estimates_ext0_symb_%d_nr_slot_rx_%d.m", symbol, nr_slot_rx);
  write_output(filename, "dl_ch_estimates_ext0", &dl_ch_estimates_ext[0][0], rx_size_symbol, 1, 1);
  snprintf(filename, 50, "rxdataF_comp00_symb_%d_nr_slot_rx_%d.m", symbol, nr_slot_rx);
  write_output(filename, "rxdataF_comp00", rxdataF_comp[0], pdsch_buf_size_max, 1, 1);
#endif

  const uint8_t qamModOrder = dlsch->cw_info.qamModOrder;
  /* LLR computation and layer demapping per symbol: channel compensation has
   * already filled rxdataF_comp/dl_ch_mag* for this symbol; consume them now
   * while the data is still hot in cache, then write directly into llr. */
  start_meas_nr_ue_phy(ue, DLSCH_LLR_LAYER_DEMAP_STATS);
  // Single layer, or the 2-layer L-best family: the detector set shared with the gNB. nr_inner_rx writes this
  // symbol's layer-demapped, descrambled codeword straight into llr (fused kernels, else LLR on the compensated
  // stream). rho_dl is [nl*nl][rx_size_symbol]: index 0 / 1 / nl / nl + 1 = rho[0][0] / [0][1] / [1][0] / [1][1].
  if (nl <= 2) {
    // padded to 16 REs: the SIMD ML LLR kernels write whole groups of REs
    __attribute__((aligned(32))) int16_t sym_llr[nl][ceil_mod(nb_re_pdsch, 16) * qamModOrder];
    int16_t *p_symllr[nl];
    c16_t *mag_a[nl], *mag_b[nl], *mag_c[nl];
    for (int l = 0; l < nl; l++) {
      p_symllr[l] = sym_llr[l];
      mag_a[l] = dl_ch_mag[l];
      mag_b[l] = dl_ch_magb[l];
      mag_c[l] = dl_ch_magr[l];
    }
    start_meas_nr_ue_phy(ue, DLSCH_LLR_STATS);
    nr_inner_rx(nb_re_pdsch,
                rx_size_symbol,
                nbRx,
                nl,
                qamModOrder,
                rxdataF_ext,
                chFext,
                ptrs_phase,
                p_rxComp,
                mag_a,
                mag_b,
                mag_c,
                nl == 2 ? rho_dl[0] : NULL,
                nl == 2 ? rho_dl[1] : NULL,
                nl == 2 ? rho_dl[nl] : NULL,
                nl == 2 ? rho_dl[nl + 1] : NULL,
                *log2_maxh,
                fuse_1layer || fuse_2layer_ml,
                lbest,
                nl == 2 ? nr_2layer_seed_lambda(nvar, *log2_maxh) : 0,
                p_symllr,
                scramble,
                llr);
    stop_meas_nr_ue_phy(ue, DLSCH_LLR_STATS);
  } else {
    // 3 and 4 layers: LLR into per-layer buffers (the kernels write whole groups of 16 REs), then demapped into llr
    __attribute__((aligned(32))) int16_t sym_llr[nl][ceil_mod(nb_re_pdsch, 16) * qamModOrder];
    int16_t *p_symllr[nl];
    for (int l = 0; l < nl; l++)
      p_symllr[l] = sym_llr[l];
    start_meas_nr_ue_phy(ue, DLSCH_LLR_STATS);
    nr_compute_deflated_llr(nl,
                            nbRx,
                            nb_re_pdsch,
                            rx_size_symbol,
                            rxdataF_ext[0],
                            chFext[0][0],
                            ptrs_phase,
                            *log2_maxh,
                            qam_orders,
                            lbest,
                            nr_2layer_seed_lambda(nvar, *log2_maxh),
                            p_symllr);
    stop_meas_nr_ue_phy(ue, DLSCH_LLR_STATS);

    start_meas_nr_ue_phy(ue, DLSCH_LAYER_DEMAPPING);
    nr_layer_demapping(nl, qamModOrder, nb_re_pdsch, p_symllr, llr);
    nr_dlsch_descramble_symbol(llr, scramble, nl * nb_re_pdsch * qamModOrder);
    stop_meas_nr_ue_phy(ue, DLSCH_LAYER_DEMAPPING);
  }
  stop_meas_nr_ue_phy(ue, DLSCH_LLR_LAYER_DEMAP_STATS);

  // rxdataF_comp is 1-symbol-wide like rxdataF_ext above, so only copy to scope when the
  // try-lock succeeded; without it, skip rather than show stale data, same as pdschRxdataF.
  if (scope_req->copy_rxdataF_comp_to_scope) {
    UEscopeCopyUnsafe(ue,
                      pdschRxdataF_comp,
                      rxdataF_comp[0],
                      nb_re_pdsch * sizeof(c16_t),
                      scope_req->scope_rxdataF_comp_offset,
                      symbol);
    scope_req->scope_rxdataF_comp_offset += nb_re_pdsch * sizeof(c16_t);
  }

  if (meas_enabled) {
    LOG_D(PHY,
          "[AbsSFN %u.%d] Slot%d Symbol %d: LLR Computation %5.2f us Layer Demapping %5.2f us\n",
          frame,
          nr_slot_rx,
          slot,
          symbol,
          ue->phy_cpu_stats.cpu_time_stats[DLSCH_LLR_STATS].p_time / (1000.0),
          ue->phy_cpu_stats.cpu_time_stats[DLSCH_LAYER_DEMAPPING].p_time / (1000.0));
  }

#if T_TRACER
  T(T_UE_PHY_PDSCH_IQ,
    T_INT(proc->gNB_id),
    T_INT(frame % 1024),
    T_INT(nr_slot_rx),
    T_INT(nb_rb_pdsch),
    T_INT(fp->N_RB_DL),
    T_INT(fp->symbols_per_slot),
    T_BUFFER(rxdataF_comp[0], nb_re_pdsch * sizeof(c16_t)));
#endif

  if (ue->phy_sim_pdsch_rxdataF_comp) {
    for (int a = 0; a < nbRx; a++) {
      memcpy((c16_t *)ue->phy_sim_pdsch_dl_ch_estimates + pdsch_est_size * a, dl_ch_estimates, pdsch_est_size * sizeof(c16_t));
    }
    for (int l = 0; l < nl; l++) {
      /* Reproduce the [symbol][layer][re] layout that dlsim expects in phy_sim_pdsch_rxdataF_comp. */
      size_t byte_offset = (size_t)(symbol * max_layers + l) * pdsch_buf_size_max * sizeof(c16_t);
      memcpy((char *)ue->phy_sim_pdsch_rxdataF_comp + byte_offset, rxdataF_comp[l], sizeof(c16_t) * pdsch_buf_size_max);
    }
  }
  if (ue->phy_sim_pdsch_dl_ch_estimates_ext)
    memcpy(ue->phy_sim_pdsch_dl_ch_estimates_ext + symbol * sizeof(dl_ch_estimates_ext),
           dl_ch_estimates_ext,
           sizeof(dl_ch_estimates_ext));
  return nb_re_pdsch;
}

// Allocation REs (channel-estimate indices) that nr_dlsch_extract_rbs keeps on the symbol of a contiguous allocation, in
// its order (without DMRS, PTRS and CSI-RS REs); returns their count, or 0 when it keeps them all (the identity)
static int pdsch_data_re_map(const fapi_nr_dl_config_dlsch_pdu_rel15_t *dlsch_config,
                             const freq_alloc_bitmap_t *freq_alloc,
                             int symbol,
                             uint32_t csi_res_bitmap,
                             bool is_ptrs,
                             uint16_t rnti,
                             uint16_t *map)
{
  const bool pilots = (dlsch_config->dlDmrsSymbPos >> symbol) & 1;
  if (!is_ptrs && !pilots && csi_res_bitmap == 0)
    return 0;
  const int config_type = dlsch_config->dmrsConfigType, n_cdm = dlsch_config->n_dmrs_cdm_groups;
  uint32_t dmrs_rb_bitmap = 0;
  if (pilots) {
    dmrs_rb_bitmap = 0xfff;
    if (config_type == NFAPI_NR_DMRS_TYPE1 && n_cdm == 1)
      dmrs_rb_bitmap = 0x555;
    if (config_type == NFAPI_NR_DMRS_TYPE2 && n_cdm == 1)
      dmrs_rb_bitmap = 0xc3;
    if (config_type == NFAPI_NR_DMRS_TYPE2 && n_cdm == 2)
      dmrs_rb_bitmap = 0x3cf;
  }
  const uint32_t overlap_even = (csi_res_bitmap & 0xfff) | dmrs_rb_bitmap;
  const uint32_t overlap_odd = ((csi_res_bitmap >> 16) & 0xfff) | dmrs_rb_bitmap;
  const uint k_rb_ref = is_ptrs ? get_ptrs_k_RB(freq_alloc->num_rbs, dlsch_config->PTRSFreqDensity, rnti) : 0;
  const int start_rb = freq_alloc->first_rb + dlsch_config->BWPStart;
  int n = 0;
  for (int rb = start_rb; rb < start_rb + freq_alloc->num_rbs; rb++) {
    const uint16_t ptrs_re_map =
        is_ptrs ? get_ptrs_re_bitmap(rb - start_rb, dlsch_config->PTRSReOffset, dlsch_config->PTRSFreqDensity, k_rb_ref) : 0;
    const uint32_t overlap_map = (ptrs_re_map & 0xfff) | (rb % 2 ? overlap_odd : overlap_even);
    for (int re = 0; re < NR_NB_SC_PER_RB; re++)
      if (!((overlap_map >> re) & 1))
        map[n++] = (rb - start_rb) * NR_NB_SC_PER_RB + re;
  }
  return n;
}

/* PDSCH inner RX of the slot on the inner-RX offload module (nr_inner_rx_offload.h), as the CPU path of
 * nr_ue_pdsch_procedures() would run it symbol by symbol with nr_rx_pdsch(): 1 or 2 layers on a contiguous allocation,
 * all data symbols in one batch. The output shift is the CPU path's (the first data symbol's channel level); the RX of
 * each symbol is gathered into the module's staging (rxdataF is per slot on the UE), the channel estimates staged once
 * per DMRS symbol, the descrambling bits packed from the codeword's Gold sequence. Returns 0 when the module wrote the
 * codeword LLRs, 1 when it does not take this PDSCH, -1 when its run failed (the CPU path then runs). */
int nr_pdsch_irx_offload(PHY_VARS_NR_UE *ue,
                         const UE_nr_rxtx_proc_t *proc,
                         const NR_UE_DLSCH_t *dlsch,
                         const freq_alloc_bitmap_t *freq_alloc,
                         const fapi_nr_dl_config_dlsch_pdu_rel15_t *dlsch_config,
                         uint32_t pdsch_est_size,
                         int32_t dl_ch_estimates[][pdsch_est_size],
                         c16_t (*rxdataF)[ue->frame_parms.samples_per_slot_wCP],
                         int16_t *llr,
                         const c16_t *cpe,
                         uint16_t ptrs_symb_pos,
                         uint ptrs_re_symbol,
                         uint32_t nvar,
                         int first_symbol_with_data)
{
  const nr_irx_interface_t *irx = &ue->irx;
  const NR_DL_FRAME_PARMS *fp = &ue->frame_parms;
  const int nl = dlsch->cw_info.Nl, qm = dlsch->cw_info.qamModOrder, nbRx = fp->nb_antennas_rx;
  const nr_mimo_rx_t mimo_rx = nr_mimo_rx_resolve(ue->pdsch_mimo_rx, qm, nbRx, nl);
  const int nb_rb = freq_alloc->num_rbs, nb_re_alloc = nb_rb * NR_NB_SC_PER_RB;
  if (!irx->run || nl > 2 || nbRx > NR_IRX_MAX_RX || freq_alloc->last_rb - freq_alloc->first_rb + 1 != nb_rb
      || !irx->supported(nl, nbRx, qm, nr_irx_detector(mimo_rx)))
    return 1;
  nr_irx_ctx_t *ctx = irx->acquire();
  if (!ctx)
    return 1;

  // the CPU path's output shift: the channel level of the first data symbol's extracted estimates
  const uint32_t rx_size_symbol = ceil_mod(nb_re_alloc, 16);
  const int symb0 = first_symbol_with_data;
  const bool ptrs0 = IS_BIT_SET(ptrs_symb_pos, symb0);
  const uint32_t csi0 = pdsch_csi_bitmap(dlsch_config, symb0);
  int32_t log2_maxh;
  {
    __attribute__((aligned(64))) c16_t rx_ext[nbRx][rx_size_symbol];
    __attribute__((aligned(64))) c16_t ch_ext[nl * nbRx][rx_size_symbol];
    memset(rx_ext, 0, sizeof(rx_ext));
    nr_dlsch_extract_rbs(fp->samples_per_slot_wCP,
                         rxdataF,
                         rx_size_symbol,
                         pdsch_est_size,
                         dl_ch_estimates,
                         rx_ext,
                         ch_ext,
                         symb0,
                         (dlsch_config->dlDmrsSymbPos >> symb0) & 1,
                         dlsch_config,
                         freq_alloc,
                         nl,
                         (NR_DL_FRAME_PARMS *)fp,
                         csi0,
                         ue->chest_time,
                         dlsch->rnti,
                         ptrs0);
    const int lbest = nr_mimo_rx_lbest(mimo_rx, ue->pdsch_mimo_hires);
    log2_maxh = pdsch_log2_maxh(proc,
                                dlsch,
                                mimo_rx,
                                lbest == NR_LBEST_WINDOW || lbest == NR_LBEST_WINDOW_HIRES,
                                nbRx,
                                rx_size_symbol,
                                ch_ext,
                                pdsch_nb_re(dlsch_config, freq_alloc, symb0, csi0, ptrs0 ? ptrs_re_symbol : 0));
  }

  const int start_re = (freq_alloc->first_rb + dlsch_config->BWPStart) * NR_NB_SC_PER_RB;
  nr_irx_sym_t sym[NR_IRX_MAX_SYM];
  int ch_symbol[NR_IRX_MAX_CH], nb_ch = 0, n = 0;
  uint32_t bit0 = 0;
  int ret = 0;
  for (int m = dlsch_config->start_symbol; m < dlsch_config->start_symbol + dlsch_config->number_symbols; m++) {
    const bool ptrs = IS_BIT_SET(ptrs_symb_pos, m);
    const uint32_t csi = pdsch_csi_bitmap(dlsch_config, m);
    const uint32_t len = pdsch_nb_re(dlsch_config, freq_alloc, m, csi, ptrs ? ptrs_re_symbol : 0);
    if (len == 0) // DMRS only
      continue;
    uint16_t *re_map = irx->staging(ctx, n, NR_IRX_STAGING_REMAP);
    const int nb_map = pdsch_data_re_map(dlsch_config, freq_alloc, m, csi, ptrs, dlsch->rnti, re_map);
    if ((nb_map ? (uint32_t)nb_map : (uint32_t)nb_re_alloc) != len) { // the RE count and the extraction disagree
      ret = 1;
      break;
    }
    // the channel estimate of the symbol: staged once per DMRS symbol, [layer][rx]
    const int dmrs = ue->chest_time == 0 ? get_valid_dmrs_idx_for_channel_est(dlsch_config->dlDmrsSymbPos, m)
                                         : get_next_dmrs_symbol_in_slot(dlsch_config->dlDmrsSymbPos, 0, 14);
    int c = 0;
    while (c < nb_ch && ch_symbol[c] != dmrs)
      c++;
    if (c == nb_ch) {
      if (nb_ch == NR_IRX_MAX_CH) {
        ret = 1;
        break;
      }
      ch_symbol[nb_ch++] = dmrs;
      c16_t *ch = irx->staging(ctx, c, NR_IRX_STAGING_CH);
      for (int r = 0; r < nl * nbRx; r++)
        memcpy(ch + (size_t)r * rx_size_symbol,
               (const c16_t *)dl_ch_estimates[r] + dmrs * fp->ofdm_symbol_size,
               sizeof(*ch) * nb_re_alloc);
    }
    // the data REs of each antenna, gathered into the RX staging
    c16_t *rx = irx->staging(ctx, n, NR_IRX_STAGING_RX);
    for (int a = 0; a < nbRx; a++) {
      const c16_t *src = rxdataF[a] + m * fp->ofdm_symbol_size + start_re;
      c16_t *dst = rx + (size_t)a * rx_size_symbol;
      if (!nb_map)
        memcpy(dst, src, sizeof(*dst) * len);
      else
        for (uint32_t i = 0; i < len; i++)
          dst[i] = src[re_map[i]];
    }
    sym[n++] = (nr_irx_sym_t){.rxF = rx,
                              .chF = irx->staging(ctx, c, NR_IRX_STAGING_CH),
                              .re_map = nb_map ? re_map : NULL,
                              .scramble = irx->staging(ctx, 0, NR_IRX_STAGING_SCRAMBLE),
                              .scramble_offset = bit0,
                              .llr_cw = llr + bit0,
                              .length = len,
                              .stride = rx_size_symbol,
                              .ch_stride = rx_size_symbol,
                              .cpe = cpe[m]};
    bit0 += len * nl * qm;
  }
  if (ret == 0 && n > 0) {
    // packed Gold sequence of the codeword (nr_codeword_unscrambling_init, q = 0), bit n = codeword bit n
    const uint32_t nb_words = (bit0 + 31) / 32;
    memcpy(irx->staging(ctx, 0, NR_IRX_STAGING_SCRAMBLE),
           gold_cache((dlsch->rnti << 15) + dlsch_config->dlDataScramblingId, nb_words),
           sizeof(uint32_t) * nb_words);
    const nr_irx_params_t p = {.nb_layers = nl,
                               .nb_rx = nbRx,
                               .mod_order = qm,
                               .detector = nr_irx_detector(mimo_rx),
                               .output_shift = log2_maxh,
                               .lambda = nl == 2 ? nr_2layer_seed_lambda(nvar, log2_maxh) : 0};
    ret = irx->run(ctx, sym, n, &p) == 0 ? 0 : -1;
  }
  irx->release(ctx);
  return ret;
}
