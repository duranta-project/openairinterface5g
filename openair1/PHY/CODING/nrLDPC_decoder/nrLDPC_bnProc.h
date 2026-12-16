/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/*!
 * \brief Defines the functions for bit node processing
 */

#ifndef __NR_LDPC_BNPROC__H__
#define __NR_LDPC_BNPROC__H__
#include "PHY/sse_intrin.h"
#if defined(__riscv) && defined(__riscv_vector)
#include <riscv_vector.h>
#endif
#if defined(__AVX512BW__)
#include <simde/x86/avx512.h>
#endif

#if defined(__riscv) && defined(__riscv_vector)
static inline vint8m1_t nrLDPC_rvv_clip_i16m2_to_i8m1(vint16m2_t v, size_t vl)
{
    v = __riscv_vmax_vx_i16m2(v, -128, vl);
    v = __riscv_vmin_vx_i16m2(v, 127, vl);
    return __riscv_vnclip_wx_i8m1(v, 0, __RISCV_VXRM_RNU, vl);
}

/* [bn-rvv] e8m4 variant: int16 accumulator is e16m8, narrowing back to e8m4.
 * Same vnclip+RNU+shift-0 idiom as the m1 helper above (already proven in this
 * file); exact because the input was clamped to [-128,127] first.
 * m4 is the LMUL ceiling here: an e16m16 accumulator does not exist. */
static inline vint8m4_t nrLDPC_rvv_clip_i16m8_to_i8m4(vint16m8_t v, size_t vl)
{
    v = __riscv_vmax_vx_i16m8(v, -128, vl);
    v = __riscv_vmin_vx_i16m8(v, 127, vl);
    return __riscv_vnclip_wx_i8m4(v, 0, __RISCV_VXRM_RNU, vl);
}
#endif

/**
   \brief Performs first part of BN processing on the BN processing buffer and stores the results in the LLR results buffer.
          At every BN, the sum of the returned LLRs from the connected CNs and the LLR of the receiver input is computed.
   \param p_lut Pointer to decoder LUTs
   \param Z Lifting size
*/
static inline void nrLDPC_bnProcPc(t_nrLDPC_lut* p_lut, int8_t* bnProcBuf, int8_t* bnProcBufRes, int8_t* llrProcBuf, int8_t* llrRes, uint16_t Z)
{
    const uint8_t*  lut_numBnInBnGroups      = p_lut->numBnInBnGroups;
    const uint32_t* lut_startAddrBnGroups    = p_lut->startAddrBnGroups;
    const uint16_t* lut_startAddrBnGroupsLlr = p_lut->startAddrBnGroupsLlr;
    uint8_t idxBnGroup = 0;

    for (uint32_t grp = 0; grp < NR_LDPC_NUM_BN_GROUPS_BG1_R13; grp++) {
        uint32_t numBN = lut_numBnInBnGroups[grp];
        if (numBN == 0) continue;
        uint32_t numCN    = grp + 1;
        uint32_t bnStart  = lut_startAddrBnGroups[idxBnGroup];
        uint32_t llrStart = lut_startAddrBnGroupsLlr[idxBnGroup];
        idxBnGroup++;

#if defined(__riscv) && defined(__riscv_vector)
        {
            int8_t *buf = &bnProcBuf[bnStart];
            int8_t *llr = &llrProcBuf[llrStart];
            int8_t *res = &llrRes[llrStart];
            uint32_t off = numBN * NR_LDPC_ZMAX;
            uint32_t numBytes = numBN * Z;
            // [bn-rvv] e8m1 -> e8m4 (VLEN=256: 32 B -> 128 B per vector op).
            // vwadd_wv adds an i8 vector into an i16 accumulator in one instruction
            // instead of vsext_vf2 + vadd_vv. int16 can never saturate here
            // (numCN <= 13, |int8| <= 128), so this stays bit-exact.
            for (uint32_t i = 0; i < numBytes;) {
                size_t vl = __riscv_vsetvl_e8m4(numBytes - i);
                vint8m4_t vbuf = __riscv_vle8_v_i8m4(&buf[i], vl);
                vint16m8_t acc = __riscv_vsext_vf2_i16m8(vbuf, vl);
                for (uint32_t k = 1; k < numCN; k++) {
                    vint8m4_t vk = __riscv_vle8_v_i8m4(&buf[k * off + i], vl);
                    acc = __riscv_vwadd_wv_i16m8(acc, vk, vl);
                }
                vint8m4_t vllr = __riscv_vle8_v_i8m4(&llr[i], vl);
                acc = __riscv_vwadd_wv_i16m8(acc, vllr, vl);
                __riscv_vse8_v_i8m4(&res[i], nrLDPC_rvv_clip_i16m8_to_i8m4(acc, vl), vl);
                i += vl;
            }
        }
#elif defined(__AVX512BW__)
        {
            /* Load 256-bit int8 chunks, accumulate in 512-bit int16, store 256-bit int8. */
            simde__m256i *buf256 = (simde__m256i *) &bnProcBuf[bnStart];
            simde__m256i *llr256 = (simde__m256i *) &llrProcBuf[llrStart];
            simde__m256i *res256 = (simde__m256i *) &llrRes[llrStart];
            uint32_t off = (numBN * NR_LDPC_ZMAX) >> 5;
            uint32_t M   = (numBN * Z + 31) >> 5;
            for (uint32_t i = 0; i < M; i++) {
                simde__m512i acc = simde_mm512_cvtepi8_epi16(buf256[i]);
                for (uint32_t k = 1; k < numCN; k++)
                    acc = simde_mm512_adds_epi16(acc, simde_mm512_cvtepi8_epi16(buf256[k * off + i]));
                acc = simde_mm512_adds_epi16(acc, simde_mm512_cvtepi8_epi16(llr256[i]));
                res256[i] = simde_mm512_cvtsepi16_epi8(acc);
            }
        }
#elif defined(__AVX2__)
        {
            simde__m128i *buf    = (simde__m128i *) &bnProcBuf[bnStart];
            simde__m128i *llr    = (simde__m128i *) &llrProcBuf[llrStart];
            simde__m256i *res    = (simde__m256i *) &llrRes[llrStart];
            uint32_t off128 = (numBN * NR_LDPC_ZMAX) >> 4;
            uint32_t M      = (numBN * Z + 31) >> 5;
            for (uint32_t i = 0, j = 0; i < M; i++, j += 2) {
                simde__m256i res0 = simde_mm256_cvtepi8_epi16(buf[j]);
                simde__m256i res1 = simde_mm256_cvtepi8_epi16(buf[j + 1]);
                for (uint32_t k = 1; k < numCN; k++) {
                    res0 = simde_mm256_adds_epi16(res0, simde_mm256_cvtepi8_epi16(buf[k * off128 + j]));
                    res1 = simde_mm256_adds_epi16(res1, simde_mm256_cvtepi8_epi16(buf[k * off128 + j + 1]));
                }
                res0 = simde_mm256_adds_epi16(res0, simde_mm256_cvtepi8_epi16(llr[j]));
                res1 = simde_mm256_adds_epi16(res1, simde_mm256_cvtepi8_epi16(llr[j + 1]));
                simde__m256i packed = simde_mm256_packs_epi16(res0, res1);
                res[i] = simde_mm256_permute4x64_epi64(packed, 0xD8);
            }
        }
#else
        {
            simde__m128i *buf = (simde__m128i *) &bnProcBuf[bnStart];
            simde__m128i *llr = (simde__m128i *) &llrProcBuf[llrStart];
            simde__m128i *res = (simde__m128i *) &llrRes[llrStart];
            uint32_t off = (numBN * NR_LDPC_ZMAX) >> 4;
            uint32_t M   = (numBN * Z + 15) >> 4;
            for (uint32_t i = 0; i < M; i++) {
                simde__m128i lo = simde_mm_cvtepi8_epi16(buf[i]);
                simde__m128i hi = simde_mm_cvtepi8_epi16(simde_mm_srli_si128(buf[i], 8));
                for (uint32_t k = 1; k < numCN; k++) {
                    lo = simde_mm_adds_epi16(lo, simde_mm_cvtepi8_epi16(buf[k * off + i]));
                    hi = simde_mm_adds_epi16(hi, simde_mm_cvtepi8_epi16(simde_mm_srli_si128(buf[k * off + i], 8)));
                }
                lo = simde_mm_adds_epi16(lo, simde_mm_cvtepi8_epi16(llr[i]));
                hi = simde_mm_adds_epi16(hi, simde_mm_cvtepi8_epi16(simde_mm_srli_si128(llr[i], 8)));
                res[i] = simde_mm_packs_epi16(lo, hi);
            }
        }
#endif
    }
}

/**
   \brief Performs second part of BN processing on the BN processing buffer and the LLR results buffer and stores the results in the BN processing results buffer.
          At every BN, the LLR of the corresponding edge is subtracted from the sum computed in bnProcPc.
   \param p_lut Pointer to decoder LUTs
   \param Z Lifting size
*/
static inline void nrLDPC_bnProc(t_nrLDPC_lut* p_lut, int8_t* bnProcBuf, int8_t* bnProcBufRes, int8_t* llrRes, uint16_t Z)
{
    const uint8_t*  lut_numBnInBnGroups      = p_lut->numBnInBnGroups;
    const uint32_t* lut_startAddrBnGroups    = p_lut->startAddrBnGroups;
    const uint16_t* lut_startAddrBnGroupsLlr = p_lut->startAddrBnGroupsLlr;
    uint8_t idxBnGroup = 0;

    for (uint32_t grp = 0; grp < NR_LDPC_NUM_BN_GROUPS_BG1_R13; grp++) {
        uint32_t numBN = lut_numBnInBnGroups[grp];
        if (numBN == 0) continue;
        uint32_t numCN    = grp + 1;
        uint32_t bnStart  = lut_startAddrBnGroups[idxBnGroup];
        uint32_t llrStart = lut_startAddrBnGroupsLlr[idxBnGroup];
        idxBnGroup++;

#if defined(__riscv) && defined(__riscv_vector)
        {
            int8_t *buf = &bnProcBuf[bnStart];
            int8_t *res = &bnProcBufRes[bnStart];
            int8_t *llr = &llrRes[llrStart];
            uint32_t off = numBN * NR_LDPC_ZMAX;
            uint32_t numBytes = numBN * Z;
            // [bn-rvv] e8m1 -> e8m4 (VLEN=256: 32 B -> 128 B per vector op).
            // keep k outer: each output row is written sequentially
            // (streaming stores). Exchanging the loops broke store locality and was
            // measured ~70% slower.
            for (uint32_t k = 0; k < numCN; k++) {
                int8_t *p_res = &res[k * off];
                for (uint32_t i = 0; i < numBytes;) {
                    size_t vl = __riscv_vsetvl_e8m4(numBytes - i);
                    vint8m4_t vllr = __riscv_vle8_v_i8m4(&llr[i], vl);
                    vint8m4_t vbuf = __riscv_vle8_v_i8m4(&buf[k * off + i], vl);
                    __riscv_vse8_v_i8m4(&p_res[i], __riscv_vssub_vv_i8m4(vllr, vbuf, vl), vl);
                    i += vl;
                }
            }
        }
#elif defined(__AVX512BW__)
        {
            simde__m512i *buf = (simde__m512i *) &bnProcBuf[bnStart];
            simde__m512i *res = (simde__m512i *) &bnProcBufRes[bnStart];
            simde__m512i *llr = (simde__m512i *) &llrRes[llrStart];
            uint32_t off = (numBN * NR_LDPC_ZMAX) >> 6;
            uint32_t M   = (numBN * Z + 63) >> 6;
            for (uint32_t k = 0; k < numCN; k++) {
                simde__m512i *p_res = &res[k * off];
                for (uint32_t i = 0; i < M; i++)
                    p_res[i] = simde_mm512_subs_epi8(llr[i], buf[k * off + i]);
            }
        }
#elif defined(__AVX2__)
        {
            simde__m256i *buf = (simde__m256i *) &bnProcBuf[bnStart];
            simde__m256i *res = (simde__m256i *) &bnProcBufRes[bnStart];
            simde__m256i *llr = (simde__m256i *) &llrRes[llrStart];
            uint32_t off = (numBN * NR_LDPC_ZMAX) >> 5;
            uint32_t M   = (numBN * Z + 31) >> 5;
            for (uint32_t k = 0; k < numCN; k++) {
                simde__m256i *p_res = &res[k * off];
                for (uint32_t i = 0; i < M; i++)
                    p_res[i] = simde_mm256_subs_epi8(llr[i], buf[k * off + i]);
            }
        }
#else
        {
            simde__m128i *buf = (simde__m128i *) &bnProcBuf[bnStart];
            simde__m128i *res = (simde__m128i *) &bnProcBufRes[bnStart];
            simde__m128i *llr = (simde__m128i *) &llrRes[llrStart];
            uint32_t off = (numBN * NR_LDPC_ZMAX) >> 4;
            uint32_t M   = (numBN * Z + 15) >> 4;
            for (uint32_t k = 0; k < numCN; k++) {
                simde__m128i *p_res = &res[k * off];
                for (uint32_t i = 0; i < M; i++)
                    p_res[i] = simde_mm_subs_epi8(llr[i], buf[k * off + i]);
            }
        }
#endif
    }
}

/**
   \brief Fused BN processing: bnProcPc and bnProc in a single pass.
          The clamped LLR sum is kept in a vector register and every edge LLR is
          derived from it immediately, instead of storing it and reading it back
          numCN times. Bit-identical to calling both functions in sequence.
   \param p_lut Pointer to decoder LUTs
   \param Z Lifting size
*/
static inline void nrLDPC_bnProcPc_bnProc(t_nrLDPC_lut* p_lut, int8_t* bnProcBuf, int8_t* bnProcBufRes, int8_t* llrProcBuf, int8_t* llrRes, uint16_t Z)
{
#if defined(__riscv) && defined(__riscv_vector)
    const uint8_t*  lut_numBnInBnGroups      = p_lut->numBnInBnGroups;
    const uint32_t* lut_startAddrBnGroups    = p_lut->startAddrBnGroups;
    const uint16_t* lut_startAddrBnGroupsLlr = p_lut->startAddrBnGroupsLlr;
    uint8_t idxBnGroup = 0;

    for (uint32_t grp = 0; grp < NR_LDPC_NUM_BN_GROUPS_BG1_R13; grp++) {
        uint32_t numBN = lut_numBnInBnGroups[grp];
        if (numBN == 0) continue;
        uint32_t numCN    = grp + 1;
        uint32_t bnStart  = lut_startAddrBnGroups[idxBnGroup];
        uint32_t llrStart = lut_startAddrBnGroupsLlr[idxBnGroup];
        idxBnGroup++;
        {
            int8_t *buf  = &bnProcBuf[bnStart];
            int8_t *bres = &bnProcBufRes[bnStart];
            int8_t *llr  = &llrProcBuf[llrStart];
            int8_t *res  = &llrRes[llrStart];
            uint32_t off = numBN * NR_LDPC_ZMAX;
            uint32_t numBytes = numBN * Z;
            // [bn-fuse] sum = llr + sum_k buf_k (clamped once), then
            // bres_k = sat8(sum - buf_k). The only change vs the two-call form is
            // that llrRes is no longer read back numCN times: it is written once
            // (it is still needed by llrRes2llrOut) and consumed from a register.
            for (uint32_t i = 0; i < numBytes;) {
                size_t vl = __riscv_vsetvl_e8m4(numBytes - i);
                vint8m4_t vb0 = __riscv_vle8_v_i8m4(&buf[i], vl);
                vint16m8_t acc = __riscv_vsext_vf2_i16m8(vb0, vl);
                for (uint32_t k = 1; k < numCN; k++) {
                    vint8m4_t vk = __riscv_vle8_v_i8m4(&buf[k * off + i], vl);
                    acc = __riscv_vwadd_wv_i16m8(acc, vk, vl);
                }
                acc = __riscv_vwadd_wv_i16m8(acc, __riscv_vle8_v_i8m4(&llr[i], vl), vl);
                vint8m4_t sum = nrLDPC_rvv_clip_i16m8_to_i8m4(acc, vl);
                __riscv_vse8_v_i8m4(&res[i], sum, vl);
                for (uint32_t k = 0; k < numCN; k++) {
                    vint8m4_t vk = __riscv_vle8_v_i8m4(&buf[k * off + i], vl);
                    __riscv_vse8_v_i8m4(&bres[k * off + i], __riscv_vssub_vv_i8m4(sum, vk, vl), vl);
                }
                i += vl;
            }
        }
    }
#else
    nrLDPC_bnProcPc(p_lut, bnProcBuf, bnProcBufRes, llrProcBuf, llrRes, Z);
    nrLDPC_bnProc(p_lut, bnProcBuf, bnProcBufRes, llrRes, Z);
#endif
}

/**
   \brief Performs hard-decision on output LLRs, one bit per byte.
   \param out   Output buffer (one uint8 per bit)
   \param llrOut Input LLR buffer
   \param numLLR Number of LLRs
*/
static inline void nrLDPC_llr2bit(uint8_t* out, int8_t* llrOut, uint16_t numLLR)
{
#if defined(__riscv_vector)
  // [ldpc-rvv] SIMDe has no RVV backend on RISC-V: the loop below was emulated byte
  // by byte. Same semantics: out[i] = (llr[i] < 0) ? 0xFF : 0x00
  for (uint32_t i = 0; i < numLLR;) {
    size_t vl = __riscv_vsetvl_e8m2(numLLR - i);
    vint8m2_t v = __riscv_vle8_v_i8m2(llrOut + i, vl);
    // (int8)llr >> 7 is exactly (llr < 0) ? 0xFF : 0x00
    // (llr < 0) -> 1: the SIMD original ANDs with ones256_epi8 (= all 1s), so the
    // expected byte value is 0x01, not 0xFF.
    __riscv_vse8_v_u8m2(out + i,
                        __riscv_vand_vx_u8m2(__riscv_vreinterpret_v_i8m2_u8m2(__riscv_vsra_vx_i8m2(v, 7, vl)), 1, vl), vl);
    i += vl;
  }
  return;
#endif
    simde__m256i* p_llrOut = (simde__m256i*) llrOut;
    simde__m256i* p_out    = (simde__m256i*) out;
    const uint32_t M  = numLLR >> 5;
    const uint32_t Mr = numLLR & 31;
    const simde__m256i* p_zeros = (simde__m256i*) zeros256_epi8;
    const simde__m256i* p_ones  = (simde__m256i*) ones256_epi8;

    for (uint32_t i = 0; i < M; i++) {
        *p_out++ = simde_mm256_and_si256(*p_ones, simde_mm256_cmpgt_epi8(*p_zeros, *p_llrOut));
        p_llrOut++;
    }
    int8_t* p_llrOut8 = (int8_t*) p_llrOut;
    uint8_t* p_out8   = (uint8_t*) p_out;
    for (uint32_t i = 0; i < Mr; i++)
        p_out8[i] = p_llrOut8[i] < 0;
}

/**
   \brief Scalar reference of the NR bit packing (bit7=a[8i] ... bit0=a[8i+7]).
   Used by OAI_LDPC_BITPACK=verify to cross-check the vector path.
*/
static inline void nrLDPC_llr2bitPacked_ref(uint8_t* out, const int8_t* llrOut, uint16_t numLLR)
{
  const uint32_t nbytes = numLLR >> 3;
  for (uint32_t i = 0; i < nbytes; i++) {
    uint8_t b = 0;
    for (int k = 0; k < 8; k++)
      b = (uint8_t)(b | (uint8_t)((llrOut[(size_t)i * 8 + k] < 0) << (7 - k)));
    out[i] = b;
  }
  const uint32_t mr = numLLR & 7;
  if (mr) {
    uint8_t b = 0;
    for (uint32_t k = 0; k < mr; k++)
      b = (uint8_t)(b | (uint8_t)((llrOut[(size_t)nbytes * 8 + k] < 0) << (7 - k)));
    out[nbytes] = b;
  }
}

/**
   \brief Performs hard-decision on output LLRs and packs the output byte-aligned per TS 38.321 Section 6.1.1.
   OUT byte i: bit7=a[8i], bit6=a[8i+1], ..., bit0=a[8i+7]
   \param out   Output buffer (packed bits)
   \param llrOut Input LLR buffer
   \param numLLR Number of LLRs
*/
static inline void nrLDPC_llr2bitPacked(uint8_t* out, int8_t* llrOut, uint16_t numLLR)
{
#if defined(__riscv_vector)
  /* [ldpc-bitpack] Fast path: pack the sign mask of a whole e8m1 vector with
   * one vsm.v (128 LLRs -> 16 output bytes on the A100, 32 -> 4 on the X100)
   * and fix the bit order with a 3-step scalar bit reversal per byte.
   *
   * The stock path below does a 32-lane vrgather per 32 LLRs just to get
   * MSB-first byte order, and on the K3 A100 that gather costs ~290 cycles:
   * 816 iterations = 132 us per code block at Z=384, i.e. 23% of a whole
   * flooding decode (OAI's own llr2bit profiler: 132.4 us mean, 173.1 us max).
   * vsm stores mask bit k of element 8m+k into bit k of byte m (LSB first) and
   * TS 38.212 wants bit 7-... so reversing each byte's bits is equivalent to
   * the shuffle.  Measured cost of this path: ~7 us.
   * OAI_LDPC_BITPACK=0 restores the vrgather path, =verify checks both agree. */
  {
    static int mode = -1;
    if (mode < 0) {
      const char *e = getenv("OAI_LDPC_BITPACK");
      mode = (e && e[0] == '0') ? 0 : (e && e[0] == 'v') ? 2 : 1;
    }
    if (mode && !(numLLR & 7)) {
      /* byte bit-reversal table, built once (idempotent, so the unsynchronised
       * init is harmless) */
      static uint8_t brev[256];
      if (!brev[1]) {
        for (int i = 0; i < 256; i++) {
          uint8_t x = (uint8_t)i, r = 0;
          for (int b = 0; b < 8; b++)
            r = (uint8_t)((r << 1) | ((x >> b) & 1u));
          brev[i] = r;
        }
      }
      uint8_t *o = out;
      uint32_t done = 0;
      /* [bitpack-wide] `vsm.v` costs ~136 ns per instruction on the A100 almost
       * regardless of vl (report §8.7), so the narrow e8m1 loop above issues
       * 66 vsm's for a Z=384 codeword (8448 bits) = ~9 us.  Going to e8m8 (1024
       * LLRs per chunk) needs 9 vsm's instead of 66.  Bit order is unaffected:
       * vsm stores mask bit k of element 8m+k into bit k of byte m for any vl.
       * OAI_LDPC_BITPACK=verify cross-checks against the scalar reference. */
      while (done < numLLR) {
        size_t vl = __riscv_vsetvl_e8m8(numLLR - done);
        vint8m8_t v = __riscv_vle8_v_i8m8(llrOut + done, vl);
        vbool1_t neg = __riscv_vmslt_vx_i8m8_b1(v, 0, vl);
        __riscv_vsm_v_b1(o, neg, vl);
        const size_t nb = (vl + 7) / 8;
        for (size_t i = 0; i < nb; i++)
          o[i] = brev[o[i]];
        o += nb;
        done += (uint32_t)vl;
      }
      if (mode == 1)
        return;
      /* mode == 2: fall through and also run the reference path for a check */
      static __thread uint8_t ref[4096];
      if (numLLR / 8 <= (uint16_t)sizeof(ref)) {
        nrLDPC_llr2bitPacked_ref(ref, llrOut, numLLR);
        if (memcmp(ref, out, numLLR / 8) != 0)
          fprintf(stderr, "[bitpack] MISMATCH vs reference for numLLR=%u\n", numLLR);
      }
      return;
    }
  }
  // [ldpc-rvv] Same permutation as constShuffle below, then vsm_v_b8 packs the sign
  // mask exactly like movemask_epi8 (LSB-first) => bit7=a[8i] ... bit0=a[8i+7].
  // Needs 32 bytes = one e8m2 register (VLEN >= 256); otherwise fall through to SIMDe.
  if (__riscv_vlenb() >= 32) {
  // _mm256_shuffle_epi8 indexes within each 16-byte lane, so the original constant
  // (7..0,15..8 twice) is lane-relative. vrgather indexes the whole register, so the
  // global equivalent is 7..0, 15..8, 23..16, 31..24.
  static const uint8_t ldpc_rvv_shuf[32] = {7, 6, 5, 4, 3, 2, 1, 0,
                                            15, 14, 13, 12, 11, 10, 9, 8,
                                            23, 22, 21, 20, 19, 18, 17, 16,
                                            31, 30, 29, 28, 27, 26, 25, 24};
  const uint32_t nblock = numLLR >> 5;
  uint8_t* p_out = out;
  for (uint32_t b = 0; b < nblock; b++) {
    const uint8_t* src = (const uint8_t *)llrOut + (size_t)b * 32;
    vuint8m2_t v   = __riscv_vle8_v_u8m2(src, 32);
    vuint8m2_t idx = __riscv_vle8_v_u8m2(ldpc_rvv_shuf, 32);
    vuint8m2_t p   = __riscv_vrgather_vv_u8m2(v, idx, 32);
    vbool4_t neg   = __riscv_vmslt_vx_i8m2_b4(__riscv_vreinterpret_v_u8m2_i8m2(p), 0, 32);
    __riscv_vsm_v_b4(p_out, neg, 32);   /* GCC 15.2: (base, mask, vl) */
    p_out += 4;
  }
  const uint32_t Mr = numLLR & 31;
  if (Mr) {
    const int8_t* p_llrOut8 = llrOut + (size_t)nblock * 32;
    uint32_t bitsTmp = 0;
    for (uint32_t i = 0; i < Mr; i++)
      bitsTmp |= (uint32_t)(p_llrOut8[i] < 0) << ((7 - i) + (16 * (i / 8)));
    *(uint32_t *)p_out = bitsTmp;
  }
  return;
  }
#endif
    const uint8_t constShuffle[32] __attribute__((aligned(32))) =
        {7,6,5,4,3,2,1,0, 15,14,13,12,11,10,9,8, 7,6,5,4,3,2,1,0, 15,14,13,12,11,10,9,8};
    const simde__m256i* p_shuffle = (simde__m256i*) constShuffle;
    simde__m256i* p_llrOut = (simde__m256i*) llrOut;
    uint32_t* p_bits = (uint32_t*) out;
    const uint32_t M  = numLLR >> 5;
    const uint32_t Mr = numLLR & 31;

    for (uint32_t i = 0; i < M; i++) {
        const simde__m256i inPerm = simde_mm256_shuffle_epi8(*p_llrOut, *p_shuffle);
        *p_bits++ = simde_mm256_movemask_epi8(inPerm);
        p_llrOut++;
    }
    if (Mr) {
        const int8_t* p_llrOut8 = (int8_t*) p_llrOut;
        uint32_t bitsTmp = 0;
        for (uint32_t i = 0; i < Mr; i++)
            bitsTmp |= (uint32_t)(p_llrOut8[i] < 0) << ((7 - i) + (16 * (i / 8)));
        *p_bits = bitsTmp;
    }
}

#endif
