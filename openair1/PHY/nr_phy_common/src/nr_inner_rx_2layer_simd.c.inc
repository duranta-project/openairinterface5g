/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 *
 * Width-parameterized 2-layer receiver of the L-best family (matched filter, Gram matrix, detector) on tiles in L1.
 * Included once per width (define NRLB_W and include nr_lbest_simd_width.h first). The matched filter takes the channel
 * rotated by the CPE, the Gram matrix the channel itself. The detectors (nr_compute_ML_llr, nr_compute_lbest1_llr) are
 * width-agnostic; the former takes the Gram diagonal as the first QAM threshold of each layer and derives the others.
 */
static void NRLB_NAME(nr_inner_rx_2layer)(uint32_t length,
                                          uint32_t buffer_length,
                                          int nb_rx_ant,
                                          c16_t rxFext[nb_rx_ant][buffer_length],
                                          c16_t chFext[2][nb_rx_ant][buffer_length],
                                          c16_t cpe,
                                          const uint8_t mod_orders[2],
                                          int lbest,
                                          float lambda,
                                          int output_shift,
                                          int16_t *llr0,
                                          int16_t *llr1,
                                          int16_t *llr_cw,
                                          const int16_t *scramble)
{
  const bool l1 = lbest == NR_LBEST_L1;
  const int mod_order = mod_orders[0]; // of both layers but for L = 1
  const NRLB_VI QAM_ampa = NRLB_MM(set1_epi16)(mod_order == 4 ? QAM16_n1 : mod_order == 6 ? QAM64_n1 : QAM256_n1);

  const NRLB_VI cpe_v = NRLB_MM(set1_epi32)((int32_t)(((uint32_t)(uint16_t)cpe.i << 16) | (uint16_t)cpe.r));
  const bool rot = !nr_cpe_is_identity(cpe);

  enum { TILE = 96 };
  __attribute__((aligned(32))) c16_t rxC0_t[TILE], rxC1_t[TILE];
  __attribute__((aligned(32))) c16_t g0_t[TILE], g1_t[TILE]; // Gram diagonal (L = 1) or first QAM thresholds
  __attribute__((aligned(32))) c16_t rho01_t[TILE], rho10_t[TILE];
  // Per-layer LLR tile scratch (codeword-output mode): the detector writes here (L1-hot), then the
  // per-tile loop below reorders (layer demap) + optionally descrambles into the codeword buffer.
  __attribute__((aligned(32))) int16_t tl0[(TILE + 16) * 8], tl1[(TILE + 16) * 8]; // mod_order <= 8 (+1 SIMD block slop)

  NRLB_VI *rxC0 = (NRLB_VI *)rxC0_t, *rxC1 = (NRLB_VI *)rxC1_t;
  NRLB_VI *g0 = (NRLB_VI *)g0_t, *g1 = (NRLB_VI *)g1_t;
  NRLB_VI *rho01 = (NRLB_VI *)rho01_t, *rho10 = (NRLB_VI *)rho10_t;

  for (uint32_t base = 0; base < length; base += TILE) {
    // A last tile shorter than one detector SIMD block (16 REs at w256) would send it to the slow scalar
    // L-best reference. Start it earlier instead, overlapping the previous tile: REs are independent,
    // so the overlap rewrites identical LLRs. base stays a multiple of 16 REs (aligned loads).
    if (length >= 16 && length - base < 16)
      base = (length - 16) & ~15u;
    const uint32_t tre = (length - base < TILE) ? (length - base) : TILE;
    uint32_t hi = base + TILE;
    if (hi > buffer_length)
      hi = buffer_length;
    const uint32_t nblk = (hi - base) / NRLB_N_RE;

    for (int a = 0; a < nb_rx_ant; a++) {
      const NRLB_VI *y = (const NRLB_VI *)&rxFext[a][base];
      const NRLB_VI *c0 = (const NRLB_VI *)&chFext[0][a][base];
      const NRLB_VI *c1 = (const NRLB_VI *)&chFext[1][a][base];
      for (uint32_t i = 0; i < nblk; i++) {
        const NRLB_VI c0_cpe = rot ? NRLB_OAI(cpx_mult)(c0[i], cpe_v, 15) : NRLB_CC(nr_cpe_id_, NRLB_W)(c0[i]);
        const NRLB_VI c1_cpe = rot ? NRLB_OAI(cpx_mult)(c1[i], cpe_v, 15) : NRLB_CC(nr_cpe_id_, NRLB_W)(c1[i]);
        const NRLB_VI z0 = NRLB_OAI(cpx_mult_conj)(c0_cpe, y[i], output_shift);
        const NRLB_VI z1 = NRLB_OAI(cpx_mult_conj)(c1_cpe, y[i], output_shift);
        const NRLB_VI r01 = NRLB_OAI(cpx_mult_conj)(c0[i], c1[i], output_shift);
        const NRLB_VI r10 = NRLB_OAI(cpx_mult_conj)(c1[i], c0[i], output_shift);
        rxC0[i] = a ? NRLB_MM(add_epi16)(rxC0[i], z0) : z0;
        rxC1[i] = a ? NRLB_MM(add_epi16)(rxC1[i], z1) : z1;
        rho01[i] = a ? NRLB_MM(adds_epi16)(rho01[i], r01) : r01;
        rho10[i] = a ? NRLB_MM(adds_epi16)(rho10[i], r10) : r10;
        if (l1) {
          const NRLB_VI p0 = NRLB_OAI(cpx_mult_conj)(c0[i], c0[i], output_shift);
          const NRLB_VI p1 = NRLB_OAI(cpx_mult_conj)(c1[i], c1[i], output_shift);
          g0[i] = a ? NRLB_MM(adds_epi16)(g0[i], p0) : p0;
          g1[i] = a ? NRLB_MM(adds_epi16)(g1[i], p1) : p1;
        } else if (mod_order > 2) {
          NRLB_VI m0 = NRLB_OAI(smadd)(c0[i], c0[i], output_shift);
          m0 = NRLB_MM(packs_epi32)(m0, m0);
          m0 = NRLB_MM(mulhrs_epi16)(NRLB_MM(unpacklo_epi16)(m0, m0), QAM_ampa);
          NRLB_VI m1 = NRLB_OAI(smadd)(c1[i], c1[i], output_shift);
          m1 = NRLB_MM(packs_epi32)(m1, m1);
          m1 = NRLB_MM(mulhrs_epi16)(NRLB_MM(unpacklo_epi16)(m1, m1), QAM_ampa);
          g0[i] = a ? NRLB_MM(add_epi16)(g0[i], m0) : m0;
          g1[i] = a ? NRLB_MM(add_epi16)(g1[i], m1) : m1;
        }
      }
    }

    int16_t *l0 = llr_cw ? tl0 : llr0 + (size_t)base * mod_order;
    int16_t *l1_out = llr_cw ? tl1 : llr1 + (size_t)base * mod_orders[1];
    if (l1)
      nr_compute_lbest1_llr(rxC0_t, rxC1_t, g0_t, rho01_t, rho10_t, g1_t, l0, l1_out, tre, mod_order, mod_orders[1], lambda);
    else
      nr_compute_ML_llr(rxC0_t, rxC1_t, g0_t, g1_t, l0, l1_out, rho01_t, rho10_t, tre, mod_order, lbest, lambda);

    if (llr_cw) { // layer demapping and descrambling folded into the store
      int16_t *cw = llr_cw + (size_t)base * 2 * mod_order; // 2 layers/RE
      int16_t *lay[2] = {tl0, tl1};
      nr_layer_demapping(2, mod_order, tre, lay, cw);
      if (scramble) {
        const int16_t *s = scramble + (size_t)base * 2 * mod_order;
        const uint32_t n = tre * 2 * mod_order;
        uint32_t k = 0;
        for (; k + NRLB_N <= n; k += NRLB_N)
          NRLB_STOREU(&cw[k], NRLB_MM(mullo_epi16)(NRLB_LOADU(&cw[k]), NRLB_LOADU(&s[k])));
        for (; k < n; k++)
          cw[k] = (int16_t)(cw[k] * s[k]);
      }
    }
  }
}
