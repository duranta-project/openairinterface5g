/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/*! \file PHY/CODING/nrLDPC_coding/nrLDPC_coding_segment/nrLDPC_coding_segment_decoder.c
 * \brief Top-level routines for decoding LDPC transport channels
 */

// [from gNB coding]
#include "nr_rate_matching.h"
#include "PHY/CODING/coding_extern.h"
#include "PHY/CODING/coding_defs.h"
#include "PHY/CODING/nrLDPC_coding/nrLDPC_coding_interface.h"
#include "PHY/CODING/nrLDPC_extern.h"
#include "defs.h"
#include "common/utils/LOG/log.h"

#include <stdalign.h>
#include <stdint.h>
#include <syscall.h>
#include <time.h>
// #define gNB_DEBUG_TRACE

#define OAI_LDPC_DECODER_MAX_NUM_LLR 27000 // 26112 // NR_LDPC_NCOL_BG1*NR_LDPC_ZMAX = 68*384
// #define DEBUG_CRC
#ifdef DEBUG_CRC
#define PRINT_CRC_CHECK(a) a
#else
#define PRINT_CRC_CHECK(a)
#endif

#include "nfapi/open-nFAPI/nfapi/public_inc/nfapi_interface.h"
#include "nfapi/open-nFAPI/nfapi/public_inc/nfapi_nr_interface.h"

/**
 * \typedef nrLDPC_decoding_parameters_t
 * \struct nrLDPC_decoding_parameters_s
 * \brief decoding parameter of transport blocks
 * \var decoderParms decoder parameters
 * \var Qm modulation order
 * \var Kc ratio between the number of columns in the parity check matrix and the lifting size
 * it is fixed for a given base graph while the lifting size is chosen to have a sufficient number of columns
 * \var rv_index
 * \var max_number_iterations maximum number of LDPC iterations
 * \var abort_decode pointer to decode abort flag
 * \var tbslbrm transport block size LBRM in bytes
 * \var A Transport block size (This is A from 38.212 V15.4.0 section 5.1)
 * \var K Code block size at decoder output
 * \var Z lifting size
 * \var F filler bits size
 * \var r segment index in TB
 * \var E input llr segment size
 * \var C number of segments
 * \var llr input llr segment array
 * \var d Pointers to code blocks before LDPC decoding (38.212 V15.4.0 section 5.3.2)
 * \var d_to_be_cleared
 * pointer to the flag used to clear d properly
 * when true, clear d after rate dematching
 * \var c Pointers to code blocks after LDPC decoding (38.212 V15.4.0 section 5.2.2)
 * \var decodeSuccess pointer to the flag indicating that the decoding of the segment was successful
 * \var ans pointer to task answer used by the thread pool to detect task completion
 * \var p_ts_deinterleave pointer to deinterleaving time stats
 * \var p_ts_rate_unmatch pointer to rate unmatching time stats
 * \var p_ts_ldpc_decode pointer to decoding time stats
 */
typedef struct nrLDPC_decoding_parameters_s {
  t_nrLDPC_dec_params decoderParms;

  int r;
  uint8_t Qm;

  uint8_t Kc;
  uint8_t rv_index;
  decode_abort_t *abort_decode;

  uint32_t tbslbrm;
  uint32_t A;
  uint32_t K;
  uint32_t Z;
  uint32_t F;

  uint32_t C;

  int E;
  short *llr;
  int16_t *d;
  bool d_to_be_cleared;
  uint8_t *c;
  bool *decodeSuccess;

  task_ans_t *ans;

  time_stats_t ts_deinterleave;
  time_stats_t ts_rate_unmatch;
  time_stats_t ts_seg_prep;
  time_stats_t ts_ldpc_decode;
} nrLDPC_decoding_parameters_t;


/* [uldec-prep-chunk] size (KiB) of the streaming staging chunk; 0 = original path */
static inline int uldec_prep_chunk_kb(void)
{
  static int cached = -1;
  if (cached < 0) {
    cached = 0;
    if (cached < 1)
      cached = 0;
  }
  return cached;
}

static void nr_process_decode_segment(void *arg)
{
  nrLDPC_decoding_parameters_t *rdata = (nrLDPC_decoding_parameters_t *)arg;
  struct timespec prof_t0;
  clock_gettime(CLOCK_MONOTONIC, &prof_t0); /* [uldec-prof] whole-task timer */
  t_nrLDPC_dec_params *p_decoderParms = &rdata->decoderParms;
  const int K = rdata->K;
  const int Kprime = K - rdata->F;
  const int A = rdata->A;
  const int E = rdata->E;
  const int Qm = rdata->Qm;
  const int rv_index = rdata->rv_index;
  const uint8_t Kc = rdata->Kc;
  short *ulsch_llr = rdata->llr;
  int8_t llrProcBuf[OAI_LDPC_DECODER_MAX_NUM_LLR] __attribute__((aligned(32)));

  t_nrLDPC_time_stats procTime = {0};
  t_nrLDPC_time_stats *p_procTime = &procTime;

  ////////////////////////////////////////////////////////////////////////////////////////////
  ///////////////////////////////// nr_deinterleaving_ldpc ///////////////////////////////////
  //////////////////////////////////////////////////////////////////////////////////////////

  //////////////////////////// ulsch_llr =====> ulsch_harq->e //////////////////////////////

  start_meas(&rdata->ts_deinterleave);

  /// code blocks after bit selection in rate matching for LDPC code (38.212 V15.4.0 section 5.4.2.1)
  int16_t harq_e[E];

  nr_deinterleaving_ldpc(E, Qm, harq_e, ulsch_llr);

  //////////////////////////////////////////////////////////////////////////////////////////

  stop_meas(&rdata->ts_deinterleave);

  start_meas(&rdata->ts_rate_unmatch);

  //////////////////////////////////////////////////////////////////////////////////////////
  //////////////////////////////// nr_rate_matching_ldpc_rx ////////////////////////////////
  //////////////////////////////////////////////////////////////////////////////////////////

  ///////////////////////// ulsch_harq->e =====> ulsch_harq->d /////////////////////////

  if (nr_rate_matching_ldpc_rx(rdata->tbslbrm,
                               p_decoderParms->BG,
                               p_decoderParms->Z,
                               rdata->d,
                               harq_e,
                               rdata->C,
                               rv_index,
                               rdata->d_to_be_cleared,
                               E,
                               rdata->F,
                               K - rdata->F - 2 * (p_decoderParms->Z))
      == -1) {
    stop_meas(&rdata->ts_rate_unmatch);
    LOG_E(PHY,
          "nrLDPC_coding_segment_decoder.c: Problem in rate_matching BG %d, Z %d, C %d, rv_index %d, E %d, F %d, K%d, K-F-2*Z %d\n",
          p_decoderParms->BG,
          p_decoderParms->Z,
          rdata->C,
          rv_index,
          E,
          rdata->F,
          K,
          K - rdata->F - 2 * (p_decoderParms->Z));

    // Task completed
    completed_task_ans(rdata->ans);
    return;
  }
  stop_meas(&rdata->ts_rate_unmatch);

  p_decoderParms->crc_type = crcType(rdata->C, A);
  p_decoderParms->Kprime = lenWithCrc(rdata->C, A);

  // set first 2*Z_c bits to zeros

  int16_t z[68 * 384 + 16] __attribute__((aligned(16)));


  start_meas(&rdata->ts_seg_prep);
  int8_t l[68 * 384 + 16] __attribute__((aligned(16)));
  {
    static int fused_cached = -1;
    if (fused_cached < 0) {
      fused_cached = 0;
    }
    if (fused_cached) {
      /* [uldec-prep-fused] pack d straight into l: no 26 KB staging buffer */
      const int n_llr = Kc * rdata->Z;
      const int z2 = 2 * rdata->Z;
      int j = 0;
      /* punctured head -> 0 */
      memset(l, 0, (size_t)z2);
      /* [prep-prefetch] OAI_ULDEC_PREFETCH=1: hide the DRAM latency of the 26 KB
       * HARQ read (rdata->d) that dominates prep on the A100 cluster. */
      static int pf_on = -1;
      if (pf_on < 0) {
        pf_on = 0;
      }
      j = z2;
      for (; j + 16 <= Kprime; j += 16) {
        if (pf_on)
          __builtin_prefetch(rdata->d + (j - z2) + 512, 0, 1);
        simde__m128i lo = simde_mm_loadu_si128((simde__m128i *)(rdata->d + (j - z2)));
        simde__m128i hi = simde_mm_loadu_si128((simde__m128i *)(rdata->d + (j - z2) + 8));
        simde_mm_storeu_si128((simde__m128i *)(l + j), simde_mm_packs_epi16(lo, hi));
      }
      for (; j < Kprime; j++) {
        const int v = rdata->d[j - z2];
        l[j] = (int8_t)(v < -128 ? -128 : (v > 127 ? 127 : v));
      }
      /* filler -> +127 (neutral) */
      if (rdata->F > 0)
        memset(l + Kprime, 127, (size_t)rdata->F);
      j = K;
      for (; j + 16 <= n_llr; j += 16) {
        if (pf_on)
          __builtin_prefetch(rdata->d + (j - z2) + 512, 0, 1);
        simde__m128i lo = simde_mm_loadu_si128((simde__m128i *)(rdata->d + (j - z2)));
        simde__m128i hi = simde_mm_loadu_si128((simde__m128i *)(rdata->d + (j - z2) + 8));
        simde_mm_storeu_si128((simde__m128i *)(l + j), simde_mm_packs_epi16(lo, hi));
      }
      for (; j < n_llr; j++) {
        const int v = rdata->d[j - z2];
        l[j] = (int8_t)(v < -128 ? -128 : (v > 127 ? 127 : v));
      }
      memset(l + n_llr, 0, 16); /* keep the vectorised decoder's over-read defined */
    } else {
      memset(z, 0, 2 * rdata->Z * sizeof(*z));
      // set Filler bits
      memset(z + Kprime, 127, rdata->F * sizeof(*z));
      // Move coded bits before filler bits
      memcpy(z + 2 * rdata->Z, rdata->d, (Kprime - 2 * rdata->Z) * sizeof(*z));
      // skip filler bits
      memcpy(z + K, rdata->d + (K - 2 * rdata->Z), (Kc * rdata->Z - K) * sizeof(*z));
      // Saturate coded bits before decoding into 8 bits values
      simde__m128i *pv = (simde__m128i *)&z;
      simde__m128i *pl = (simde__m128i *)&l;
      for (int i = 0, jj = 0; jj < ((Kc * rdata->Z) >> 4) + 1; i += 2, jj++) {
        pl[jj] = simde_mm_packs_epi16(pv[i], pv[i + 1]);
      }
    }
  }
  stop_meas(&rdata->ts_seg_prep);
  //////////////////////////////////////////////////////////////////////////////////////////

  //////////////////////////////////////////////////////////////////////////////////////////
  ///////////////////////////////////// nrLDPC_decoder /////////////////////////////////////
  //////////////////////////////////////////////////////////////////////////////////////////

  ////////////////////////////////// pl =====> llrProcBuf //////////////////////////////////
  start_meas(&rdata->ts_ldpc_decode);
  int decodeIterations = LDPCdecoder(p_decoderParms, l, (uint8_t *)llrProcBuf, p_procTime, rdata->abort_decode);
  AssertFatal(rdata->c, "rdata->c is null, A %d, K %d\n", rdata->A, rdata->K);
  if (decodeIterations < p_decoderParms->numMaxIter) {
    memcpy(rdata->c, llrProcBuf, K >> 3);
    *rdata->decodeSuccess = true;
  } else {
    LOG_D(PHY, "Decoding failed: K %d, Z %d, rv_index %d\n", K, rdata->Z, rdata->rv_index);
    memset(rdata->c, 0, K >> 3);
    *rdata->decodeSuccess = false;
  }
  stop_meas(&rdata->ts_ldpc_decode);
  /* [uldec-prof] stage breakdown of one CB segment; OAI_ULDEC_PROF=1, every 200th.
   * deint/unmatch/prep are the 38.212 wrapper stages, decode includes the
   * result memcpy, rest is task bookkeeping (launch/answer/branch). */
  {
    static unsigned long uldec_prof_n = 0;
    if (0 && ((uldec_prof_n++ % 200) == 0)) {
      struct timespec prof_t1;
      clock_gettime(CLOCK_MONOTONIC, &prof_t1);
      const double d_deint = get_time_meas_us(&rdata->ts_deinterleave);
      const double d_unmatch = get_time_meas_us(&rdata->ts_rate_unmatch);
      const double d_prep = get_time_meas_us(&rdata->ts_seg_prep);
      const double d_dec = get_time_meas_us(&rdata->ts_ldpc_decode);
      const double tot = (prof_t1.tv_sec - prof_t0.tv_sec) * 1e6 + (prof_t1.tv_nsec - prof_t0.tv_nsec) / 1e3;
      fprintf(stderr,
              "[uldec-prof] Z=%-3d C=%-2d A=%-5d deint=%6.1f unmatch=%6.1f prep=%6.1f decode=%7.1f"
              " rest=%5.1f total=%7.1f us\n",
              rdata->Z,
              rdata->C,
              rdata->A,
              d_deint,
              d_unmatch,
              d_prep,
              d_dec,
              tot - d_deint - d_unmatch - d_prep - d_dec,
              tot);
    }
  }
  /* [dbg-off] uldec-prof print block removed */

  // Task completed
  completed_task_ans(rdata->ans);
}

/* [uldec-inline] C == 1 has nothing to parallelise: pushing one task to the UL pool
 * only adds a wake-up and a join.  Run it on the caller instead, like [pusch-inline]. */
static inline int uldec_inline_enabled(void)
{
  static int cached = -1;
  if (cached < 0) {
    cached = 1;
  }
  return cached;
}

int nrLDPC_prepare_TB_decoding(nrLDPC_slot_decoding_parameters_t *nrLDPC_slot_decoding_parameters,
                               int pusch_id,
                               thread_info_tm_t *t_info)
{
  nrLDPC_TB_decoding_parameters_t *nrLDPC_TB_decoding_parameters = &nrLDPC_slot_decoding_parameters->TBs[pusch_id];

  /* [uldec-cb] One line per TB gives the real code-block geometry, so the decode
   * timing can be compared against ldpctest (Zc=384 costs 200-300us there).
   * ul-dec tasks are pushed per segment => the probe's n is the code-block count.
   * Enable with OAI_ULDEC_CB=1; every 50th TB only, to keep the slot timing clean. */
  {
    static unsigned long uldec_cb_n = 0;
    if (0 && ((uldec_cb_n % 50) == 0))
      printf("[uldec-cb] tb=%-6lu A(TBS_bytes)=%-5d C=%-2d Zc=%-3d K=%-5d BG=%d E=%-5d Qm=%d\n",
             uldec_cb_n,
             nrLDPC_TB_decoding_parameters->A,
             nrLDPC_TB_decoding_parameters->C,
             nrLDPC_TB_decoding_parameters->Z,
             nrLDPC_TB_decoding_parameters->K,
             nrLDPC_TB_decoding_parameters->BG,
             nrLDPC_TB_decoding_parameters->E,
             nrLDPC_TB_decoding_parameters->Qm);
    uldec_cb_n++;
  }

  *nrLDPC_TB_decoding_parameters->processedSegments = 0;
  t_nrLDPC_dec_params decParams = {.check_crc = check_crc};
  decParams.BG = nrLDPC_TB_decoding_parameters->BG;
  decParams.Z = nrLDPC_TB_decoding_parameters->Z;
  decParams.numMaxIter = nrLDPC_TB_decoding_parameters->max_ldpc_iterations;
  decParams.outMode = nrLDPC_outMode_BIT;

  for (int r = 0; r < nrLDPC_TB_decoding_parameters->C; r++) {
    nrLDPC_decoding_parameters_t *rdata = &((nrLDPC_decoding_parameters_t *)t_info->buf)[t_info->len];
    DevAssert(t_info->len < t_info->cap);
    rdata->ans = t_info->ans;
    t_info->len += 1;
    int llr_offset;
    if (r < nrLDPC_TB_decoding_parameters->first_rE2) {
      decParams.R = nrLDPC_TB_decoding_parameters->R;
      rdata->E = nrLDPC_TB_decoding_parameters->E;
      llr_offset = r * rdata->E;
    } else {
      decParams.R = nrLDPC_TB_decoding_parameters->R2;
      rdata->E = nrLDPC_TB_decoding_parameters->E2;
      llr_offset = nrLDPC_TB_decoding_parameters->first_rE2 * nrLDPC_TB_decoding_parameters->E
                   + (r - nrLDPC_TB_decoding_parameters->first_rE2) * rdata->E;
    }
    rdata->r = r;
    rdata->decoderParms = decParams;
    rdata->Kc = decParams.BG == 2 ? 52 : 68;
    rdata->C = nrLDPC_TB_decoding_parameters->C;
    rdata->A = nrLDPC_TB_decoding_parameters->A;
    rdata->Qm = nrLDPC_TB_decoding_parameters->Qm;
    rdata->K = nrLDPC_TB_decoding_parameters->K;
    rdata->Z = nrLDPC_TB_decoding_parameters->Z;
    rdata->F = nrLDPC_TB_decoding_parameters->F;
    rdata->rv_index = nrLDPC_TB_decoding_parameters->rv_index;
    rdata->tbslbrm = nrLDPC_TB_decoding_parameters->tbslbrm;
    rdata->abort_decode = nrLDPC_TB_decoding_parameters->abort_decode;
    rdata->d = nrLDPC_TB_decoding_parameters->d + r * rdata->Kc * rdata->Z;
    rdata->d_to_be_cleared = nrLDPC_TB_decoding_parameters->d_to_be_cleared;
    rdata->c = nrLDPC_TB_decoding_parameters->c + r * (rdata->K >> 3);
    AssertFatal(rdata->c != NULL,
                "rdata->c is null, r %d, K %d, A %d, rv_index %d, TB_decoding_parameters->c %p\n",
                r,
                rdata->K,
                rdata->A,
                rdata->rv_index,
                nrLDPC_TB_decoding_parameters->c);
    rdata->llr = nrLDPC_TB_decoding_parameters->llr + llr_offset; // rdata->Kc*rdata->Z;
    rdata->decodeSuccess = &nrLDPC_TB_decoding_parameters->decodeSuccess[r];
    memset(&rdata->ts_deinterleave, 0, sizeof(rdata->ts_deinterleave));
    memset(&rdata->ts_rate_unmatch, 0, sizeof(rdata->ts_rate_unmatch));
    memset(&rdata->ts_seg_prep, 0, sizeof(rdata->ts_seg_prep));
    memset(&rdata->ts_ldpc_decode, 0, sizeof(rdata->ts_ldpc_decode));
    reset_meas(&rdata->ts_deinterleave);
    reset_meas(&rdata->ts_rate_unmatch);
    reset_meas(&rdata->ts_seg_prep);
    reset_meas(&rdata->ts_ldpc_decode);
    task_t t = {.func = &nr_process_decode_segment, .args = rdata};
    /* [uldec-inline] Run a segment on the caller (the L1 RX thread) instead of the pool
     * when C == 1 (nothing to parallelise: a push+join only adds a wake-up), or for the
     * LAST segment of a multi-block TB -- same "the caller would just sit in
     * join_task_ans()" argument as [pusch-inline] / [fep-inline].  With C segments over
     * W workers the wall time is ceil(C/W) rounds either way, but the inlined segment
     * runs for free in parallel with the pushed ones. */
    const int last = (r == nrLDPC_TB_decoding_parameters->C - 1);
    if ((nrLDPC_TB_decoding_parameters->C == 1 || last) && uldec_inline_enabled()) {
      static unsigned long n_inline = 0;
      if (0 && ((n_inline % 50) == 0))
        fprintf(stderr, "[uldec-inline] tb=%lu C=%d r=%d A=%d K=%d Z=%d -> inline\n",
                n_inline, nrLDPC_TB_decoding_parameters->C, r,
                nrLDPC_TB_decoding_parameters->A,
                nrLDPC_TB_decoding_parameters->K, nrLDPC_TB_decoding_parameters->Z);
      n_inline++;
      nr_process_decode_segment(rdata);
    } else {
      pushTpool_tag(nrLDPC_slot_decoding_parameters->threadPool, t, "ul-dec");
    }

    LOG_D(PHY, "Added a block to decode, in pipe: %d, rdata->c %p\n", r, rdata->c);
  }
  return nrLDPC_TB_decoding_parameters->C;
}

int32_t nrLDPC_coding_init(void)
{
  return 0;
}

int32_t nrLDPC_coding_shutdown(void)
{
  return 0;
}

/* [bounds] Upper bound for the code blocks per slot: MAX_UL_PDUS_PER_SLOT (8) x the
 * largest number of segments one transport block can have (68 at 273 PRB, MCS 27). */
#define NR_LDPC_MAX_SEGMENTS_PER_SLOT 256

int32_t nrLDPC_coding_decoder(nrLDPC_slot_decoding_parameters_t *nrLDPC_slot_decoding_parameters)
{
  int nbSegments = 0;
  for (int pusch_id = 0; pusch_id < nrLDPC_slot_decoding_parameters->nb_TBs; pusch_id++) {
    nrLDPC_TB_decoding_parameters_t *nrLDPC_TB_decoding_parameters = &nrLDPC_slot_decoding_parameters->TBs[pusch_id];
    nbSegments += nrLDPC_TB_decoding_parameters->C;
  }
  /* [bounds] arr[] below is a VLA sized by C values that come off the UL indication.
   * A zero count would leave join_task_ans() waiting for a completion that never
   * comes, a wild count would move the stack pointer out of the thread stack; both
   * showed up as a L1 RX thread crash in init_task_ans().  Reject instead. */
  if (nbSegments <= 0 || nbSegments > NR_LDPC_MAX_SEGMENTS_PER_SLOT) {
    LOG_E(PHY, "%4d.%2d UL decode: %d segments in %d TB(s), skipped\n",
          nrLDPC_slot_decoding_parameters->frame,
          nrLDPC_slot_decoding_parameters->slot,
          nbSegments,
          nrLDPC_slot_decoding_parameters->nb_TBs);
    return -1;
  }
  nrLDPC_decoding_parameters_t arr[nbSegments];
  task_ans_t ans;
  init_task_ans(&ans, nbSegments);
  thread_info_tm_t t_info = {.buf = (uint8_t *)arr, .len = 0, .cap = nbSegments, .ans = &ans};

  for (int pusch_id = 0; pusch_id < nrLDPC_slot_decoding_parameters->nb_TBs; pusch_id++) {
    (void)nrLDPC_prepare_TB_decoding(nrLDPC_slot_decoding_parameters, pusch_id, &t_info);
  }

  // Execute thread pool tasks
  join_task_ans(t_info.ans);

  size_t r_t_info = 0;
  for (int pusch_id = 0; pusch_id < nrLDPC_slot_decoding_parameters->nb_TBs; pusch_id++) {
    nrLDPC_TB_decoding_parameters_t *nrLDPC_TB_decoding_parameters = &nrLDPC_slot_decoding_parameters->TBs[pusch_id];
    *nrLDPC_TB_decoding_parameters->processedSegments = 0;
    for (int r = 0; r < nrLDPC_TB_decoding_parameters->C; r++) {
      if (nrLDPC_TB_decoding_parameters->decodeSuccess[r])
        *nrLDPC_TB_decoding_parameters->processedSegments = *nrLDPC_TB_decoding_parameters->processedSegments + 1;

      nrLDPC_decoding_parameters_t *rdata = &((nrLDPC_decoding_parameters_t *)t_info.buf)[r_t_info];
      r_t_info += 1;
      merge_meas(&nrLDPC_TB_decoding_parameters->ts_deinterleave, &rdata->ts_deinterleave);
      merge_meas(&nrLDPC_TB_decoding_parameters->ts_rate_unmatch, &rdata->ts_rate_unmatch);
      merge_meas(&nrLDPC_TB_decoding_parameters->ts_seg_prep, &rdata->ts_seg_prep);
      merge_meas(&nrLDPC_TB_decoding_parameters->ts_ldpc_decode, &rdata->ts_ldpc_decode);
    }
  }
  return 0;
}
