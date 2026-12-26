/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 *
 * Width-parameterized single-layer receiver, included once per width (define NRLB_W and include nr_lbest_simd_width.h
 * first): the matched filter nr_mrc_1layer, and nr_inner_rx_1layer, which runs it with the LLRs on tiles in L1. The LLR
 * kernels (nr_XXqam_llr) are width-agnostic.
 */

// MRC over the Rx antennas of nblk vectors: rxComp = sum_a conj(h_a cpe) y_a, magX = sum_a |h_a|^2 QAM_nX (Qm > 2)
static inline __attribute__((always_inline)) void NRLB_NAME(nr_mrc_1layer)(uint32_t nblk,
                                                                           uint32_t buffer_length,
                                                                           int nb_rx_ant,
                                                                           const c16_t *rxF,
                                                                           const c16_t *chF,
                                                                           c16_t cpe,
                                                                           int mod_order,
                                                                           int output_shift,
                                                                           c16_t *rxComp,
                                                                           c16_t *maga,
                                                                           c16_t *magb,
                                                                           c16_t *magc)
{
  const NRLB_VI ampa = NRLB_MM(set1_epi16)(mod_order == 4 ? QAM16_n1 : mod_order == 6 ? QAM64_n1 : QAM256_n1);
  const NRLB_VI ampb = NRLB_MM(set1_epi16)(mod_order == 6 ? QAM64_n2 : QAM256_n2);
  const NRLB_VI ampc = NRLB_MM(set1_epi16)(QAM256_n3);
  const NRLB_VI cpe_v = NRLB_MM(set1_epi32)((int32_t)(((uint32_t)(uint16_t)cpe.i << 16) | (uint16_t)cpe.r));
  const bool rot = !nr_cpe_is_identity(cpe);
  NRLB_VI *z = (NRLB_VI *)rxComp, *ma = (NRLB_VI *)maga, *mb = (NRLB_VI *)magb, *mc = (NRLB_VI *)magc;

  for (int a = 0; a < nb_rx_ant; a++) {
    const NRLB_VI *y = (const NRLB_VI *)&rxF[a * buffer_length];
    const NRLB_VI *h = (const NRLB_VI *)&chF[a * buffer_length];
    for (uint32_t i = 0; i < nblk; i++) {
      const NRLB_VI h_cpe = rot ? NRLB_OAI(cpx_mult)(h[i], cpe_v, 15) : NRLB_CC(nr_cpe_id_, NRLB_W)(h[i]);
      const NRLB_VI comp = NRLB_OAI(cpx_mult_conj)(h_cpe, y[i], output_shift);
      z[i] = a ? NRLB_MM(add_epi16)(z[i], comp) : comp;
      if (mod_order > 2) {
        NRLB_VI mag = NRLB_OAI(smadd)(h[i], h[i], output_shift);
        mag = NRLB_MM(packs_epi32)(mag, mag);
        mag = NRLB_MM(unpacklo_epi16)(mag, mag);
        const NRLB_VI va = NRLB_MM(mulhrs_epi16)(mag, ampa);
        ma[i] = a ? NRLB_MM(add_epi16)(ma[i], va) : va;
        if (mod_order > 4) {
          const NRLB_VI vb = NRLB_MM(mulhrs_epi16)(mag, ampb);
          mb[i] = a ? NRLB_MM(add_epi16)(mb[i], vb) : vb;
        }
        if (mod_order > 6) {
          const NRLB_VI vc = NRLB_MM(mulhrs_epi16)(mag, ampc);
          mc[i] = a ? NRLB_MM(add_epi16)(mc[i], vc) : vc;
        }
      }
    }
  }
}

static void NRLB_NAME(nr_inner_rx_1layer)(uint32_t length,
                                          uint32_t buffer_length,
                                          int nb_rx_ant,
                                          c16_t rxFext[nb_rx_ant][buffer_length],
                                          c16_t chFext[nb_rx_ant][buffer_length],
                                          c16_t cpe,
                                          int mod_order,
                                          int output_shift,
                                          int16_t *llr,
                                          const int16_t *scramble)
{
  // L1-resident per-tile scratch (TILE multiple of 16 -> whole SIMD blocks at any width).
  enum { TILE = 96 };
  __attribute__((aligned(32))) c16_t rxComp_t[TILE];
  __attribute__((aligned(32))) c16_t maga_t[TILE];
  __attribute__((aligned(32))) c16_t magb_t[TILE];
  __attribute__((aligned(32))) c16_t magc_t[TILE];

  for (uint32_t base = 0; base < length; base += TILE) {
    const uint32_t tre = (length - base < TILE) ? (length - base) : TILE; // valid REs (LLR)
    uint32_t hi = base + TILE;
    if (hi > buffer_length)
      hi = buffer_length;
    const uint32_t nblk = (hi - base) / NRLB_N_RE; // SIMD blocks, never reading past buffer_length

    NRLB_NAME(nr_mrc_1layer)(nblk,
                             buffer_length,
                             nb_rx_ant,
                             &rxFext[0][base],
                             &chFext[0][base],
                             cpe,
                             mod_order,
                             output_shift,
                             rxComp_t,
                             maga_t,
                             magb_t,
                             magc_t);

    // Per-RE LLR for this tile's valid REs, straight from the L1 scratch (kernels are width-agnostic)
    int16_t *llr_off = llr + (size_t)base * mod_order;
    switch (mod_order) {
      case 2: nr_qpsk_llr(rxComp_t, llr_off, tre); break;
      case 4: nr_16qam_llr(rxComp_t, maga_t, llr_off, tre); break;
      case 6: nr_64qam_llr(rxComp_t, maga_t, magb_t, llr_off, tre); break;
      case 8: nr_256qam_llr(rxComp_t, maga_t, magb_t, magc_t, llr_off, tre); break;
      default: break;
    }

    // Fold descrambling into the store: multiply this tile's just-written, cache-hot LLRs by the
    // scrambling sequence (+-1 per bit). Bit-exact with the standalone codeword unscrambling pass
    // (int16 mullo). NULL => raw LLR (caller descrambles later, e.g. UE decoder path). Single-layer:
    // per-layer LLR order == codeword bit order (no demap), so scramble is indexed contiguously.
    if (scramble) {
      const uint32_t nb = tre * (uint32_t)mod_order; // int16 LLRs in this tile
      const int16_t *s = scramble + (size_t)base * mod_order;
      uint32_t k = 0;
      for (; k + NRLB_N <= nb; k += NRLB_N)
        NRLB_STOREU(llr_off + k, NRLB_MM(mullo_epi16)(NRLB_LOADU(llr_off + k), NRLB_LOADU(s + k)));
      for (; k < nb; k++)
        llr_off[k] = (int16_t)(llr_off[k] * s[k]);
    }
  }
}
