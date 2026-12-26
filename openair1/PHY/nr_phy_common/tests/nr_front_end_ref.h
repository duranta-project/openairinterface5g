/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 *
 * Scalar matched filter, Gram matrix and QAM thresholds of the int16 receivers (nr_inner_rx, CUDA/HIP, OpenCL and AIE
 * modules), the reference of their bit-exact tests: products shifted and saturated per antenna, wrapping sums, but for the
 * Gram matrix (saturating).
 */
#ifndef NR_FRONT_END_REF_H
#define NR_FRONT_END_REF_H

#include <stdint.h>
#include "PHY/impl_defs_top.h"
#include "common/platform_types.h"

static inline int16_t nr_ref_sat16(int32_t x)
{
  return (int16_t)(x > INT16_MAX ? INT16_MAX : x < INT16_MIN ? INT16_MIN : x);
}

// a b + c d of pmaddwd, shifted and saturated
static inline int16_t nr_ref_dot(int16_t a, int16_t b, int16_t c, int16_t d, int shift)
{
  return nr_ref_sat16((int32_t)((uint32_t)(a * b) + (uint32_t)(c * d)) >> shift);
}

// conj(a) b >> shift
static inline c16_t nr_ref_mul_conj(c16_t a, c16_t b, int shift)
{
  const int16_t neg = (int16_t)(-(int32_t)a.i); // -(-32768) wraps, as psignw
  const c16_t r = {nr_ref_dot(a.r, b.r, a.i, b.i, shift), nr_ref_dot(neg, b.r, a.r, b.i, shift)};
  return r;
}

// rxF [nb_rx][bl], chF [nl][nb_rx][bl]; outputs of bl REs per row: comp [nl], maga / magb / magc [nl] (0 where the modulation
// has no such threshold), rho [nl * nl] (h_i^H h_j at i nl + j) or NULL
static inline void nr_front_end_ref(uint32_t bl,
                                    int nb_rx,
                                    int nl,
                                    const c16_t *rxF,
                                    const c16_t *chF,
                                    c16_t cpe,
                                    int mod_order,
                                    int shift,
                                    c16_t *comp,
                                    c16_t *maga,
                                    c16_t *magb,
                                    c16_t *magc,
                                    c16_t *rho)
{
  const int16_t amp[3] = {(int16_t)(mod_order == 4   ? QAM16_n1
                                    : mod_order == 6 ? QAM64_n1
                                    : mod_order == 8 ? QAM256_n1
                                                     : 0),
                          (int16_t)(mod_order == 6   ? QAM64_n2
                                    : mod_order == 8 ? QAM256_n2
                                                     : 0),
                          (int16_t)(mod_order == 8 ? QAM256_n3 : 0)};
  c16_t *mag[3] = {maga, magb, magc};
  for (int l = 0; l < nl; l++)
    for (uint32_t i = 0; i < bl; i++) {
      c16_t z = {0, 0};
      int16_t m[3] = {0, 0, 0};
      for (int a = 0; a < nb_rx; a++) {
        const c16_t y = rxF[a * bl + i], h = chF[(l * nb_rx + a) * bl + i];
        const int16_t hin = (int16_t)(-(int32_t)h.i);
        const c16_t hc = {nr_ref_dot(h.r, cpe.r, hin, cpe.i, 15), nr_ref_dot(h.i, cpe.r, h.r, cpe.i, 15)};
        const c16_t p = nr_ref_mul_conj(hc, y, shift);
        z.r = (int16_t)(z.r + p.r);
        z.i = (int16_t)(z.i + p.i);
        const int16_t e = nr_ref_dot(h.r, h.r, h.i, h.i, shift);
        for (int k = 0; k < 3; k++)
          m[k] = (int16_t)(m[k] + ((e * amp[k] + (1 << 14)) >> 15));
      }
      comp[l * bl + i] = z;
      for (int k = 0; k < 3; k++) {
        const c16_t v = {m[k], m[k]};
        mag[k][l * bl + i] = v;
      }
      for (int j = 0; j < nl && rho; j++) {
        c16_t g = {0, 0};
        for (int a = 0; a < nb_rx; a++) {
          const c16_t p = nr_ref_mul_conj(chF[(l * nb_rx + a) * bl + i], chF[(j * nb_rx + a) * bl + i], shift);
          g.r = nr_ref_sat16(g.r + p.r);
          g.i = nr_ref_sat16(g.i + p.i);
        }
        rho[(l * nl + j) * bl + i] = g;
      }
    }
}

#endif
