/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/*! 
 * \brief Defines the optimized LDPC encoder
 */

#include <stdlib.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "assertions.h"
#include "common/utils/LOG/log.h"
#include "time_meas.h"
#include "openair1/PHY/CODING/nrLDPC_defs.h"
#include "PHY/sse_intrin.h"
#include "openair1/PHY/CODING/nrLDPC_extern.h"

#include "ldpc_encode_parity_check.c"
#include "ldpc_generate_coefficient.c"

int LDPCencoder(uint8_t **input, uint8_t *output, encoder_implemparams_t *impp)
{
  //set_log(PHY, 4);

  int Zc = impp->Zc;
  int Kb = impp->Kb;
  short block_length = impp->K;
  short BG = impp->BG;

  int ncols=0;
  //Table of possible lifting sizes
  char temp;
  int simd_size;
  unsigned int macro_segment, macro_segment_end;

  
  macro_segment = impp->first_seg;
  macro_segment_end = (impp->n_segments > impp->first_seg + 8) ? impp->first_seg + 8 : impp->n_segments;
  ///printf("macro_segment: %d\n", macro_segment);
  ///printf("macro_segment_end: %d\n", macro_segment_end );

  //determine number of bits in codeword
  if (BG==1)
    {
      ncols=22; //info bits
    }
    else if (BG==2)
    {
      ncols=10; // info bits
    }

#ifdef DEBUG_LDPC
  LOG_D(PHY,"ldpc_encoder_optim_8seg: BG %d, Zc %d, Kb %d, block_length %d, segments %d\n",BG,Zc,Kb,block_length,impp->n_segments);
  LOG_D(PHY,"ldpc_encoder_optim_8seg: PDU (seg 0) %x %x %x %x\n",input[0][0],input[0][1],input[0][2],input[0][3]);
#endif

  AssertFatal(Zc > 0, "no valid Zc found for block length %d\n", block_length);
  if ((Zc&31) > 0) simd_size = 16;
#ifdef __AVX512F__
  else if ((BG==1) && Zc==384) simd_size =64;
#endif
  else simd_size=32;
  unsigned char cc[22*Zc] __attribute__((aligned(64))); //padded input, unpacked, max size
  unsigned char dd[46*Zc] __attribute__((aligned(64))); //coded parity part output, unpacked, max size

  // unpack input
  memset(cc,0,sizeof(cc));
  memset(dd,0,sizeof(dd));

  if(impp->tinput != NULL) start_meas(impp->tinput);
  //interleave up to 8 transport-block segements at a time

  unsigned int i_byte = 0;

#if defined(__riscv_vector)
  /* [ldpc-unpack-rvv] runtime switch for A/B (default: use the RVV path) */
  if (!getenv("OAI_ENC_UNPACK_SCALAR") || !atoi(getenv("OAI_ENC_UNPACK_SCALAR")))
  /* [ldpc-unpack-rvv] input unpacking is a bit-matrix transpose of 8 bit streams:
   *   bit s of cc[k] = bit k of segment (macro_segment+s), MSB-first inside a byte,
   *   bit-for-bit equivalent to the scalar tail loop 128>>(i&7).
   *
   * Key observation: the 8 bit planes of one output byte are exactly one input byte
   * of each segment, so two vid-generated period-8 constant vectors lay out vl output
   * bytes in one shot:
   *   vbyte = lane/8      -> which input byte after base this lane uses
   *   vsh   = 7-(lane%8)  -> right shift within that byte
   * Per segment this costs 1 x 32-byte load plus gather/srl/and/sll/or (5 vector ops);
   * the old version used u8m1 (vl=32) and still stored 8 scalar bytes per segment into
   * tmp[8], roughly 10x slower.
   *
   * Correctness boundary: the loop stride is a multiple of 8 (bit k only lines up with
   * byte k/8) and every gather index is < vl/8, so the load reads only vl/8 bytes and
   * lanes that were not loaded are never selected.  The tail (block_length % step) is
   * left to the SIMDe / scalar loop, so the semantics are unchanged. */
  {
    size_t lvmax = __riscv_vsetvlmax_e8m8();
    size_t step = lvmax & ~(size_t)7;
    /* [vl-fix] The LMUL=8 vrgather below only returns the first 32 source
     * elements on the A100 (VLEN=1024): standalone probe shows step=1024 and
     * step=512 produce garbage from source byte 32 onwards (3072 resp. 2062 of
     * 8448 bytes wrong), while step<=256 is byte-exact.  VLEN=256 (X100) never
     * hit it because its VLMAX is 256.  Cap the window at 32 source bytes. */
    if (step > 256)
      step = 256;
    for (; i_byte + step <= (unsigned int)block_length; i_byte += step) {
      const size_t vl = step;
      const vuint8m8_t vid   = __riscv_vid_v_u8m8(vl);
      const vuint8m8_t vbyte = __riscv_vsrl_vx_u8m8(vid, 3, vl);
      const vuint8m8_t vsh   = __riscv_vrsub_vx_u8m8(
                                   __riscv_vand_vx_u8m8(vid, 7, vl), 7, vl);
      vuint8m8_t acc = __riscv_vmv_v_x_u8m8(0, vl);
      for (int j = macro_segment; j < macro_segment_end; j++) {
        vuint8m8_t v = __riscv_vle8_v_u8m8(input[j] + (i_byte >> 3), vl / 8);
        v = __riscv_vrgather_vv_u8m8(v, vbyte, vl);
        v = __riscv_vand_vx_u8m8(__riscv_vsrl_vv_u8m8(v, vsh, vl), 1, vl);
        v = __riscv_vsll_vx_u8m8(v, (unsigned int)(j - macro_segment), vl);
        acc = __riscv_vor_vv_u8m8(acc, v, vl);
      }
      __riscv_vse8_v_u8m8((unsigned char *)cc + i_byte, acc, vl);
    }
  }
#endif

#if defined(__AVX512F__) && defined(__AVX512BW__) && defined(__AVX512VBMI__)
  const __m512i masks5[8] = { _mm512_set1_epi8(0x1), _mm512_set1_epi8(0x2),
                              _mm512_set1_epi8(0x4), _mm512_set1_epi8(0x8),
                              _mm512_set1_epi8(0x10), _mm512_set1_epi8(0x20),
                              _mm512_set1_epi8(0x40), _mm512_set1_epi8(0x80)};
  const __m512i zero512 = _mm512_setzero_si512();
  const uint8_t perm[64]__attribute__((aligned(64))) = {7,6,5,4,3,2,1,0,         15,14,13,12,11,10,9,8,
                                                        23,22,21,20,19,18,17,16, 31,30,29,28,27,26,25,24,
                                                        39,38,37,36,35,34,33,32, 47,46,45,44,43,42,41,40,
                                                        55,54,53,52,51,50,49,48, 63,62,61,60,59,58,57,56};
  register __m512i c512;

  for (; i_byte < ((block_length >> 6) << 6); i_byte += 64) {
    unsigned int i = i_byte >> 6;
    c512 = _mm512_mask_blend_epi8(((uint64_t *)&input[macro_segment][0])[i], zero512, masks5[0]);
    for (int j = macro_segment + 1; j < macro_segment_end; j++) {
      c512 = _mm512_or_si512(c512, _mm512_mask_blend_epi8(((uint64_t *)&input[j][0])[i], zero512, masks5[j - macro_segment]));
    }
    c512 = _mm512_permutexvar_epi8(*(__m512i*)perm, c512);
    ((__m512i *)cc)[i] = c512;
  }
#endif

#ifndef __aarch64__
  simde__m256i shufmask = simde_mm256_set_epi64x(0x0303030303030303, 0x0202020202020202,0x0101010101010101, 0x0000000000000000);
  simde__m256i andmask  = simde_mm256_set1_epi64x(0x0102040810204080);  // every 8 bits -> 8 bytes, pattern repeats.
  simde__m256i zero256   = simde_mm256_setzero_si256();
  simde__m256i masks[8];
  register simde__m256i c256;
  masks[0] = simde_mm256_set1_epi8(0x1);
  masks[1] = simde_mm256_set1_epi8(0x2);
  masks[2] = simde_mm256_set1_epi8(0x4);
  masks[3] = simde_mm256_set1_epi8(0x8);
  masks[4] = simde_mm256_set1_epi8(0x10);
  masks[5] = simde_mm256_set1_epi8(0x20);
  masks[6] = simde_mm256_set1_epi8(0x40);
  masks[7] = simde_mm256_set1_epi8(0x80);

  for (; i_byte < ((block_length >> 5 ) << 5); i_byte += 32) {
    unsigned int i = i_byte >> 5;
    c256 = simde_mm256_and_si256(simde_mm256_cmpeq_epi8(simde_mm256_andnot_si256(simde_mm256_shuffle_epi8(simde_mm256_set1_epi32(((uint32_t*)input[macro_segment])[i]), shufmask),andmask),zero256),masks[0]);
    for (int j=macro_segment+1; j < macro_segment_end; j++) {    
      c256 = simde_mm256_or_si256(simde_mm256_and_si256(simde_mm256_cmpeq_epi8(simde_mm256_andnot_si256(simde_mm256_shuffle_epi8(simde_mm256_set1_epi32(((uint32_t*)input[j])[i]), shufmask),andmask),zero256),masks[j-macro_segment]),c256);
    }
    ((simde__m256i *)cc)[i] = c256;
  }
#endif

#ifdef __aarch64__
  simde__m128i shufmask = simde_mm_set_epi64x(0x0101010101010101, 0x0000000000000000);
  simde__m128i andmask  = simde_mm_set1_epi64x(0x0102040810204080);  // every 8 bits -> 8 bytes, pattern repeats.
  simde__m128i zero128   = simde_mm_setzero_si128();
  simde__m128i masks[8];
  register simde__m128i c128;
  masks[0] = simde_mm_set1_epi8(0x1);
  masks[1] = simde_mm_set1_epi8(0x2);
  masks[2] = simde_mm_set1_epi8(0x4);
  masks[3] = simde_mm_set1_epi8(0x8);
  masks[4] = simde_mm_set1_epi8(0x10);
  masks[5] = simde_mm_set1_epi8(0x20);
  masks[6] = simde_mm_set1_epi8(0x40);
  masks[7] = simde_mm_set1_epi8(0x80);

  for (; i_byte < ((block_length >> 4 ) << 4); i_byte += 16) {
    unsigned int i = i_byte >> 4;
    c128 = simde_mm_and_si128(simde_mm_cmpeq_epi8(simde_mm_andnot_si128(simde_mm_shuffle_epi8(simde_mm_set1_epi16(((uint16_t*)input[macro_segment])[i]), shufmask),andmask),zero128),masks[0]);
    for (int j=macro_segment+1; j < macro_segment_end; j++) {    
      c128 = simde_mm_or_si128(simde_mm_and_si128(simde_mm_cmpeq_epi8(simde_mm_andnot_si128(simde_mm_shuffle_epi8(simde_mm_set1_epi32(((uint16_t*)input[j])[i]), shufmask),andmask),zero128),masks[j-macro_segment]),c128);
    }
    ((simde__m128i *)cc)[i] = c128;
  }
#endif

  for (; i_byte < block_length; i_byte++) {
    unsigned int i = i_byte;
    for (int j = macro_segment; j < macro_segment_end; j++) {

      temp = (input[j][i/8]&(128>>(i&7)))>>(7-(i&7));
      cc[i] |= (temp << (j-macro_segment));
    }
  }

  if(impp->tinput != NULL) stop_meas(impp->tinput);

  /* [enc-fix] cc_par is what the parity stage gets; by default it is cc itself,
   * OAI_ENC_PC_COPY=1 hands it a private copy (isolates input-mutating parity
   * backends).  OAI_ENC_CHECK/REPAIR validate the unpack BEFORE the parity. */
  unsigned char *cc_par = cc;
  {
    const char *ck = getenv("OAI_ENC_CHECK");
    const char *rp = getenv("OAI_ENC_REPAIR");
    const char *cp = getenv("OAI_ENC_PC_COPY");
    if ((ck && atoi(ck)) || (rp && atoi(rp))) {
      int bad = 0, first = -1;
      for (unsigned int k = 0; k < block_length; k++) {
        unsigned char want = 0;
        for (int j = macro_segment; j < macro_segment_end; j++) {
          unsigned char t2 = (input[j][k / 8] & (128 >> (k & 7))) >> (7 - (k & 7));
          want = (unsigned char)(want | (t2 << (j - macro_segment)));
        }
        if (cc[k] != want) {
          if (first < 0)
            first = (int)k;
          bad++;
          if (rp && atoi(rp))
            cc[k] = want;
        }
      }
      printf("[enc-check] PRE  cc mismatches=%d first=%d (bl=%u repair=%d)\n", bad, first,
             block_length, (rp && atoi(rp)) ? 1 : 0);
      fflush(stdout);
    }
    if (cp && atoi(cp)) {
      unsigned char *tmp = (unsigned char *)malloc(block_length);
      if (tmp) {
        memcpy(tmp, cc, block_length);
        cc_par = tmp;
      }
    }
  }

  /* The vectorised parity backend is valid for every lifting size (it is already used
   * at Zc=88, which is not a multiple of 16); the 176/72 cliff only decides whether the
   * O(Kb*Zc^2) reference backend runs, and that one costs 1-6 ms per code block versus
   * ~10 us.  RISC-V only; other targets keep the upstream thresholds. */
#if defined(__riscv)
  const int zc_fast_bg1 = 56;
  const int zc_fast_bg2 = 56;
#else
  const int zc_fast_bg1 = 176;
  const int zc_fast_bg2 = 72;
#endif
  uint8_t *dpar = output + block_length - 2 * Zc;
  if ((BG == 1 && Zc >= zc_fast_bg1) || (BG == 2 && Zc >= zc_fast_bg2)) {
    //parity check part
    /* [ldpc-out] parity is written straight into the output buffer, so the
     * parity memcpy at the end disappears (README section 9.2).  Room: the
     * encoder writes nrows*Zc bytes from block_length-2*Zc, i.e.
     * (Kb+nrows-2)*Zc <= 68*Zc, inside the interface's 68*Zc output buffer.
     * All three backends store unaligned (vse8 / storeu), so no alignment
     * requirement is added; block_length-2*Zc is a multiple of 16 when Zc is. */
    DevAssert((block_length - 2 * Zc) % 16 == 0);
    if(impp->tparity != NULL) start_meas(impp->tparity);
    encode_parity_check_part_optim(cc_par, dpar, BG, Zc, simd_size, ncols, impp->tinput_memcpy);
    if(impp->tparity != NULL) stop_meas(impp->tparity);
  } else {
    if (encode_parity_check_part_idx(cc_par, dpar, BG, Zc, Kb, block_length) != 0) {
      printf("Problem with encoder\n");
      return(-1);
    }
  }
  /* [enc-parity-selftest] OAI_ENC_PARITY_SELFTEST=1: recompute the parity
   * with the original reference implementation on this very input and
   * memcmp() it against what the production path just produced. */
  {
    static int parity_selftest = -1;
    if (parity_selftest < 0)
      parity_selftest = getenv("OAI_ENC_PARITY_SELFTEST") ? 1 : 0;
    if (parity_selftest) {
      const int st_nrows = (BG == 1) ? 46 : 42;
      const int st_rate = (BG == 1) ? 3 : 5;
      const int st_nopunc = (int)((st_nrows - 2) * Zc + block_length - block_length * st_rate) / Zc;
      const size_t st_bytes = (size_t)(st_nrows - st_nopunc) * Zc;
      unsigned char *ref_d = malloc(48 * 384);
      unsigned char *cct = malloc(24 * 384);
      int bad = -1;
      if (ref_d != NULL && cct != NULL) {
        memset(ref_d, 0, st_bytes);
        memcpy(cct, cc_par, block_length);
        encode_parity_check_part_orig(cct, ref_d, BG, Zc, Kb, block_length);
        bad = memcmp(ref_d, dpar, st_bytes) ? 1 : 0;
      }
      static unsigned long long st_calls, st_bad;
      static struct timespec st_t0;
      struct timespec st_now;
      st_calls++;
      st_bad += (bad > 0);
      clock_gettime(CLOCK_MONOTONIC, &st_now);
      if (st_t0.tv_sec == 0) {
        st_t0 = st_now;
      } else if (st_now.tv_sec > st_t0.tv_sec) {
        fprintf(stderr,
                "[enc-parity-selftest] BG%d Zc%-3d Kb%-2d calls=%llu mismatch=%llu\n",
                BG, Zc, Kb, st_calls, st_bad);
        st_calls = st_bad = 0;
        st_t0 = st_now;
      }
      free(ref_d);
      free(cct);
    }
  }
  if (impp->toutput != NULL)
    start_meas(impp->toutput);
  /* [enc-check] verify (and optionally repair) the unpacked input against the
   * scalar reference semantics: bit (j-macro_segment) of cc[k] ==
   * ((input[j][k/8] & (128>>(k&7))) >> (7-(k&7))) */
  {
    const char *ck = getenv("OAI_ENC_CHECK");
    const char *rp = getenv("OAI_ENC_REPAIR");
    if ((ck && atoi(ck)) || (rp && atoi(rp))) {
      int bad = 0, first = -1;
      for (unsigned int k = 0; k < block_length; k++) {
        unsigned char want = 0;
        for (int j = macro_segment; j < macro_segment_end; j++) {
          unsigned char temp = (input[j][k / 8] & (128 >> (k & 7))) >> (7 - (k & 7));
          want = (unsigned char)(want | (temp << (j - macro_segment)));
        }
        if (cc[k] != want) {
          if (first < 0)
            first = (int)k;
          bad++;
          if (rp && atoi(rp))
            cc[k] = want;
        }
      }
      printf("[enc-check] POST cc mismatches=%d first=%d (block_length=%u seg %u..%u) repair=%d\n",
             bad, first, block_length, macro_segment, macro_segment_end,
             (rp && atoi(rp)) ? 1 : 0);
      fflush(stdout);
    }
  }
  memcpy(output,&cc[2*Zc],(block_length-(2*Zc)));
  /* parity already in place, see dpar above */
  if (impp->toutput != NULL)
    stop_meas(impp->toutput);
  return 0;
}

