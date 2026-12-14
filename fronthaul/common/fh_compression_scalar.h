/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Internal: the scalar BFP kernels of fh_compression.cpp for all widths (1..16). They are the bit-exact
// reference for the vector paths (AVX2 on x86, NEON on aarch64) that fh_compress_prbs() and
// fh_decompress_prbs() select.
void fh_bfp_compress_prbs_scalar(int iq_bits, int n_prb, const int16_t *src, int8_t *dst);
void fh_bfp_decompress_prbs_scalar(int iq_bits, int n_prb, const int8_t *src, int16_t *dst);

#ifdef __cplusplus
}
#endif
