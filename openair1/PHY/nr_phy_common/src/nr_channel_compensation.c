/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "nr_channel_compensation.h"
#include "nr_compute_llr.h"
#include "nr_layer_demapping.h"
#if defined(NR_LBEST_F16)
#include "nr_lbest_f16.h"
#endif
#include <stdlib.h>
#include <string.h>
#include "PHY/sse_intrin.h"
#include "PHY/impl_defs_top.h"
#include <simde/x86/avx2.h>

// (INT16_MAX, 0) is the zero-phase-error CPE passed for symbols without PTRS. The full complex multiply by
// it reduces to floor(x * 32767 / 32768) per component, i.e. x - 1 for x > 0, x otherwise, -32767 for
// -32768: the nr_cpe_id_* helpers reproduce that bit-exactly with three cheap ops instead.
static inline bool nr_cpe_is_identity(c16_t cpe)
{
  return cpe.r == INT16_MAX && cpe.i == 0;
}

static inline simde__m128i nr_cpe_id_128(simde__m128i x)
{
  const simde__m128i dec = simde_mm_cmpgt_epi16(x, simde_mm_setzero_si128());
  return simde_mm_max_epi16(simde_mm_add_epi16(x, dec), simde_mm_set1_epi16(-32767));
}

static inline simde__m256i nr_cpe_id_256(simde__m256i x)
{
  const simde__m256i dec = simde_mm256_cmpgt_epi16(x, simde_mm256_setzero_si256());
  return simde_mm256_max_epi16(simde_mm256_add_epi16(x, dec), simde_mm256_set1_epi16(-32767));
}

// ---- width-parameterized fused inner-RX kernels (AVX2 / SSE->NEON) ----
// Same source instantiated per width from the .c.inc files; the public entries below dispatch.
// aarch64 runs only w128 (SIMDe maps 256-bit to 2x128 NEON, slower than native 128), RISC-V V its own variant.
#if defined(__riscv) && defined(__riscv_vector)
#define NR_COMP_RVV
#include "nr_inner_rx_rvv.c.inc"
#else
#if defined(SIMDE_ARM_NEON_A64V8_NATIVE) || defined(__aarch64__)
#define NR_COMP_W128_ONLY
#endif
#ifndef NR_COMP_W128_ONLY
#define NRLB_W 256
#include "nr_lbest_simd_width.h"
#include "nr_inner_rx_1layer_simd.c.inc"
#include "nr_inner_rx_2layer_simd.c.inc"
#undef NRLB_W
#endif
#define NRLB_W 128
#include "nr_lbest_simd_width.h"
#include "nr_inner_rx_1layer_simd.c.inc"
#include "nr_inner_rx_2layer_simd.c.inc"
#undef NRLB_W
#endif

#if !defined(NR_COMP_W128_ONLY) && !defined(NR_COMP_RVV)
// x86 width selection (cached): 1 = w128 (SSE->NEON regression path, OAI_COMP_W128), 0 = w256 (default).
static int nr_comp_simd_width_mode(void)
{
  static int m = -1;
  if (m < 0)
    m = getenv("OAI_COMP_W128") ? 1 : 0;
  return m;
}
#endif

#ifdef NR_COMP_RVV
#define NR_COMP_DISPATCH(f, ...) f##_rvv(__VA_ARGS__)
#elif defined(NR_COMP_W128_ONLY)
#define NR_COMP_DISPATCH(f, ...) f##_w128(__VA_ARGS__)
#else
#define NR_COMP_DISPATCH(f, ...)        \
  do {                                  \
    if (nr_comp_simd_width_mode() == 1) \
      f##_w128(__VA_ARGS__);            \
    else                                \
      f##_w256(__VA_ARGS__);            \
  } while (0)
#endif

void nr_mrc_1layer(uint32_t buffer_length,
                   int nb_rx_ant,
                   const c16_t rxFext[nb_rx_ant][buffer_length],
                   const c16_t chFext[nb_rx_ant][buffer_length],
                   c16_t cpe,
                   int mod_order,
                   int output_shift,
                   c16_t *rxComp,
                   c16_t *maga,
                   c16_t *magb,
                   c16_t *magc)
{
#ifdef NR_COMP_RVV
  const uint32_t n = buffer_length;
#elif defined(NR_COMP_W128_ONLY)
  const uint32_t n = buffer_length / 4;
#else
  const uint32_t n = buffer_length / (nr_comp_simd_width_mode() == 1 ? 4 : 8);
#endif
  NR_COMP_DISPATCH(nr_mrc_1layer,
                   n,
                   buffer_length,
                   nb_rx_ant,
                   rxFext[0],
                   chFext[0],
                   cpe,
                   mod_order,
                   output_shift,
                   rxComp,
                   maga,
                   magb,
                   magc);
}

// Interleave per-layer LLRs into the codeword slice (layer demap) and, if scramble is given,
// descramble it in place (+-1 int16 multiply, bit-exact with the codeword unscrambling pass).
static void nr_demap_descramble(int nb_layer, int mod_order, uint32_t length, int16_t *layers[], const int16_t *scramble, int16_t *llr_cw)
{
  nr_layer_demapping((uint8_t)nb_layer, (uint8_t)mod_order, (int)length, layers, llr_cw);
  if (scramble) {
    const uint32_t n = length * (uint32_t)nb_layer * (uint32_t)mod_order;
#ifdef NR_COMP_RVV
    rvv_descramble(llr_cw, scramble, n);
#else
    uint32_t k = 0;
    for (; k + 16 <= n; k += 16) {
      simde__m256i v = simde_mm256_loadu_si256((const simde__m256i *)&llr_cw[k]);
      simde__m256i q = simde_mm256_loadu_si256((const simde__m256i *)&scramble[k]);
      simde_mm256_storeu_si256((simde__m256i *)&llr_cw[k], simde_mm256_mullo_epi16(v, q));
    }
    for (; k < n; k++)
      llr_cw[k] = (int16_t)(llr_cw[k] * scramble[k]);
#endif
  }
}

void nr_inner_rx(uint32_t length,
                 uint32_t buffer_length,
                 int nb_rx_ant,
                 int nb_layer,
                 const uint8_t mod_orders[nb_layer],
                 c16_t rxFext[nb_rx_ant][buffer_length],
                 c16_t chFext[nb_layer][nb_rx_ant][buffer_length],
                 c16_t cpe,
                 int output_shift,
                 int lbest,
                 float lambda,
                 int16_t **llr,
                 const int16_t *scramble,
                 int16_t *llr_cw)
{
  const int mod_order = mod_orders[0];
  bool mixed_qam = false;
  for (int l = 1; l < nb_layer; l++)
    mixed_qam |= mod_orders[l] != mod_order;
  AssertFatal(!mixed_qam || (lbest == NR_LBEST_L1 && llr_cw == NULL),
              "layers of different modulation orders need L = 1 and per-layer LLRs\n");
  if (llr_cw == NULL)
    scramble = NULL;

  if (nb_layer == 1) { // the LLR order of the layer is the codeword order
    int16_t *out = llr_cw ? llr_cw : llr[0];
    NR_COMP_DISPATCH(nr_inner_rx_1layer,
                     length,
                     buffer_length,
                     nb_rx_ant,
                     rxFext,
                     chFext[0],
                     cpe,
                     mod_order,
                     output_shift,
                     out,
                     scramble);
    return;
  }

  if (nb_layer == 2) {
    int16_t *llr0 = llr_cw ? NULL : llr[0], *llr1 = llr_cw ? NULL : llr[1];
#if defined(NR_LBEST_F16)
    if (mod_order >= 6 && !mixed_qam && length >= (uint32_t)nr_lbest_f16_lanes() && nr_lbest_f16_enabled()) {
      nr_inner_rx_2layer_f16(length,
                             buffer_length,
                             nb_rx_ant,
                             rxFext[0],
                             chFext[0][0],
                             cpe,
                             mod_order,
                             lbest,
                             lambda,
                             output_shift,
                             llr0,
                             llr1,
                             llr_cw,
                             scramble);
      return;
    }
#endif
    NR_COMP_DISPATCH(nr_inner_rx_2layer,
                     length,
                     buffer_length,
                     nb_rx_ant,
                     rxFext,
                     chFext,
                     cpe,
                     mod_orders,
                     lbest,
                     lambda,
                     output_shift,
                     llr0,
                     llr1,
                     llr_cw,
                     scramble);
    return;
  }

  nr_compute_deflated_llr(nb_layer,
                          nb_rx_ant,
                          length,
                          buffer_length,
                          rxFext[0],
                          chFext[0][0],
                          cpe,
                          output_shift,
                          mod_orders,
                          lbest,
                          lambda,
                          llr);
  if (llr_cw)
    nr_demap_descramble(nb_layer, mod_order, length, llr, scramble, llr_cw);
}
