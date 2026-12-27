/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/*!\file nr_mimo_deflation.h
 * \brief Reduction of a 3- or 4-layer MIMO detection problem to one 2-layer problem per target layer, the input of the
 * 2-layer L-best kernels (nr_mimo_lbest_detector.md, section 4).
 */

#ifndef NR_MIMO_DEFLATION_H
#define NR_MIMO_DEFLATION_H

#include <stdbool.h>
#include <stdint.h>
#include "PHY/TOOLS/tools_defs.h"

/// 2-layer problem of one target layer. Index 0: target layer, index 1: the layer kept discrete, chosen per RE.
typedef struct {
  c16_t *z[2]; ///< matched-filter outputs
  c16_t *g[2]; ///< Gram diagonal, in both the real and the imaginary part
  c16_t *mag[2]; ///< g scaled by the first QAM threshold of the target layer, as the magnitudes of nr_mrc_1layer
  c16_t *rho; ///< h_0^H h_1
} nr_deflated_2layer_t;

/// The outputs are written in whole vectors, of up to this many REs
#ifdef __riscv
#define NR_DEFLATION_MAX_VEC 64
#else
#define NR_DEFLATION_MAX_VEC 32
#endif

/**
 * @brief Matched filter, Gram matrix and projection of nl - 2 of the interfering layers, per RE and for every target layer.
 *
 * The projected layers are treated as Gaussian interference (MMSE-regularized Schur complement), so the 2-layer problem
 * keeps the noise level and the LLR units of nr_inner_rx at the same output_shift: the 2-layer kernels take
 * the same lambda, and at L = 1 they give the nl-layer linear MMSE. The set S of projected layers is the one with the
 * least det(G_SS + lambda I), i.e. the weakest interferer for 3 layers: it leaves the 2-layer problem with the largest
 * determinant.
 *
 * Only the outputs are rounded to int16. The projection removes most of the energy of the matched filter when the layers
 * are correlated: int16 rounding before it gives an error floor with 4 layers (nr_ulsim, 64QAM MCS 24, 4 Rx, TDL-A).
 *
 * @param nl number of layers, 3 or 4
 * @param nb_rx number of RX antennas
 * @param length number of REs
 * @param buffer_length REs per row of rx and ch
 * @param rx received symbols [nb_rx][buffer_length]
 * @param ch channel estimates [nl][nb_rx][buffer_length]
 * @param cpe common phase error applied to the channel (INT16_MAX, 0: none)
 * @param output_shift right shift of the matched filter and Gram products
 * @param mod_orders modulation order per layer, for out[].mag
 * @param lambda noise variance in the units of the Gram matrix, nr_2layer_seed_lambda()
 * @param out 2-layer problem per target layer
 */
void nr_mimo_deflate(int nl,
                     int nb_rx,
                     uint32_t length,
                     uint32_t buffer_length,
                     const c16_t *rx,
                     const c16_t *ch,
                     c16_t cpe,
                     int output_shift,
                     const uint8_t mod_orders[],
                     float lambda,
                     const nr_deflated_2layer_t out[]);

/**
 * @brief Whether nr_mimo_deflate runs in FP16 (faster than fp32 on the CPUs that have it, but on RISC-V).
 *
 * Not for 4 layers with 64 or 256QAM: with two layers to project, the FP16 rounding error of the Gram matrix is of the order of
 * NR_DEFLATION_CSI_EPS: it gives an error floor (nr_ulsim, 256QAM MCS 20, 4 Rx, TDL-A, 40 dB: 13% BLER, fp32 2%).
 */
bool nr_mimo_deflate_in_f16(int nl, const uint8_t mod_orders[]);

#endif
