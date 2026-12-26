/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/*!\file nr_mimo_deflation.h
 * \brief Reduction of a 3- or 4-layer MIMO detection problem to one 2-layer problem per target layer, the input of the
 * 2-layer L-best kernels (nr_mimo_lbest_detector.md, section 4).
 */

#ifndef NR_MIMO_DEFLATION_H
#define NR_MIMO_DEFLATION_H

#include <stdint.h>
#include "PHY/TOOLS/tools_defs.h"

/// 2-layer problem of one target layer, in the units (output shift) of the N-layer input. Index 0: target layer, index
/// 1: the layer kept discrete, chosen per RE. The buffers must not overlap the inputs.
typedef struct {
  c16_t *z[2]; ///< matched-filter outputs
  c16_t *g[2]; ///< Gram diagonal, in both the real and the imaginary part
  c16_t *mag[2]; ///< g scaled by the first QAM threshold, as ch_mag of nr_channel_compensation; not written for QPSK
  c16_t *rho; ///< h_0^H h_1
} nr_deflated_2layer_t;

/**
 * @brief Projects nl - 2 of the interfering layers out of the nl-layer problem of one target layer, per RE.
 *
 * The projected layers are treated as Gaussian interference (MMSE-regularized Schur complement), so the 2-layer problem
 * keeps the noise level and the LLR units of the input: the 2-layer kernels take the same lambda, and at L = 1 they give
 * the nl-layer linear MMSE. The set S of projected layers is the one with the least det(G_SS + lambda I), i.e. the
 * weakest interferer for 3 layers: it leaves the 2-layer problem with the largest determinant.
 *
 * @param nl number of layers, 3 or 4
 * @param target target layer
 * @param length number of REs; exactly length REs are read and written
 * @param z matched-filter outputs of the nl layers
 * @param rho Gram matrix, rho[i * nl + j] = h_i^H h_j (real part of the diagonal used)
 * @param mod_order modulation order of the layers, for out->mag
 * @param lambda noise variance in the units of rho, nr_2layer_seed_lambda()
 * @param out 2-layer problem
 */
void nr_mimo_deflate(int nl,
                     int target,
                     uint32_t length,
                     const c16_t *const z[],
                     const c16_t *const rho[],
                     int mod_order,
                     float lambda,
                     const nr_deflated_2layer_t *out);

#endif
