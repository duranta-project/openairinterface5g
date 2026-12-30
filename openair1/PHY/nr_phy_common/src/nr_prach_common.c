/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/*!
 * \brief Common routines for NR UE/gNB PRACH physical channel V15.4 2019-03
 */
#include "PHY/sse_intrin.h"
#include "PHY/impl_defs_nr.h"
#include "PHY/nr_phy_common/inc/nr_prach.h"
#include "common/utils/LOG/log.h"
#include "T.h"
#include "common/utils/nr/nr_common.h"

/* Extended Euclidean Algorithm to compute modulo inverse */
static int modulo_multiplicative_inverse(const int a, const int m)
{
  DevAssert(a < m);
  int t = 0;
  int newt = 1;
  int r = m;
  int newr = a;

  while (newr != 0) {
    const int q = r / newr;
    int tmp = t;
    t = newt;
    newt = tmp - q * newt;
    tmp = r;
    r = newr;
    newr = tmp - q * newr;
  }

  AssertFatal(r <= 1, "Modulo inverse doesn't exist for a %d, m %d\n", a, m);
  t = (t < 0) ? t + m : t;
  return t;
}

// TS 38.211 Tables 6.3.3.1-5 and -6 list unrestricted, Type A and Type B in that order.
uint16_t get_NCS(uint8_t index, uint16_t format, uint8_t set)
{
  // Formats 0-2 use 1.25 kHz. Reserved entries are zero.
  static const uint16_t ncs_125[][16] = {{0, 13, 15, 18, 22, 26, 32, 38, 46, 59, 76, 93, 119, 167, 279, 419},
                                         {15, 18, 22, 26, 32, 38, 46, 55, 68, 82, 100, 128, 158, 202, 237},
                                         {15, 18, 22, 26, 32, 38, 46, 55, 68, 82, 100, 118, 137}};
  // Format 3 uses 5 kHz.
  static const uint16_t ncs_5[][16] = {{0, 13, 26, 33, 38, 41, 49, 55, 64, 76, 93, 119, 139, 209, 279, 419},
                                       {36, 57, 72, 81, 89, 94, 103, 112, 121, 132, 137, 152, 173, 195, 216, 237},
                                       {36, 57, 60, 63, 65, 68, 71, 77, 81, 85, 97, 109, 122, 137}};
  // Table 6.3.3.1-7 only defines unrestricted shifts for short preambles.
  static const uint16_t short_ncs[] = {0, 2, 4, 6, 8, 10, 12, 13, 15, 17, 19, 23, 27, 34, 46, 69};
  if (index >= 16 || set > 2 || (set && format > 3))
    return 0;
  return format < 3 ? ncs_125[set][index] : format == 3 ? ncs_5[set][index] : short_ncs[index];
}

// TS 38.211 clause 6.3.3.1. MAC only needs the number of usable roots.
uint8_t nr_get_prach_type_a(uint16_t root_sequence_index, uint16_t ncs, uint8_t num_preambles, nr_prach_map_t *map)
{
  const int L = NR_PRACH_SEQ_LEN_L;
  if (!ncs || root_sequence_index >= L - 1 || !num_preambles || num_preambles > 64)
    return 0;
  if (map) {
    map->first = root_sequence_index;
    map->ncs = ncs;
    map->set = 1;
  }
  int preamble = 0;
  int roots = 0;
  for (int i = 0; i < L - 1 && preamble < num_preambles; i++) {
    // The logical index wraps in the root table, which has L - 1 entries.
    const int u = prach_root_sequence_map_0_3[(root_sequence_index + i) % (L - 1)];
    const int q = modulo_multiplicative_inverse(u, L);
    const int d_u = min(q, L - q);
    int n_shift, d_start, n_group, n_shift_bar;
    if (ncs <= d_u && 3 * d_u < L) {
      n_shift = d_u / ncs;
      d_start = 2 * d_u + n_shift * ncs;
      n_group = L / d_start;
      n_shift_bar = max(0, (L - 2 * d_u - n_group * d_start) / ncs);
    } else if (3 * d_u >= L && 2 * d_u <= L - ncs) {
      n_shift = (L - 2 * d_u) / ncs;
      d_start = L - 2 * d_u + n_shift * ncs;
      n_group = d_u / d_start;
      n_shift_bar = min(n_shift, (d_u - n_group * d_start) / ncs);
    } else {
      // This root has no valid Type A shift and consumes no preamble ID.
      continue;
    }

    // Include the remaining shifts in the last, possibly incomplete, group.
    const int count = min(n_group * n_shift + n_shift_bar, num_preambles - preamble);
    if (map) {
      map->roots[roots] = u;
      for (int v = 0; v < count; v++) {
        map->root_index[preamble + v] = roots;
        map->cyclic_shift[preamble + v] = (v / n_shift) * d_start + (v % n_shift) * ncs;
      }
    }
    preamble += count;
    roots++;
  }
  return preamble == num_preambles ? roots : 0;
}

void compute_nr_prach_seq(uint8_t short_sequence,
                          uint8_t num_sequences,
                          uint16_t rootSequenceIndex,
                          c16_t X_u[64][839],
                          const nr_prach_map_t *type_a)
{
  // Compute DFT of x_u => X_u[k] = x_u(inv(u)*k)^* X_u[k] = exp(j\pi u*inv(u)*k*(inv(u)*k+1)/N_ZC)
  LOG_D(PHY,"compute_prach_seq: prach short sequence %x, num_sequences %d, rootSequenceIndex %d\n", short_sequence, num_sequences, rootSequenceIndex);

  const int N_ZC = short_sequence ? NR_PRACH_SEQ_LEN_S : NR_PRACH_SEQ_LEN_L;
  const uint16_t* prach_root_sequence_map = short_sequence ? prach_root_sequence_map_abc : prach_root_sequence_map_0_3;
  for (int i = 0; i < num_sequences; i++) {
    int index = (rootSequenceIndex + i) % (N_ZC - 1);
    const uint u = type_a ? type_a->roots[i] : prach_root_sequence_map[index];
    LOG_D(PHY, "PRACH X_u[%d] uses root u=%u\n", i, u);
    const int inv_u = modulo_multiplicative_inverse(u, N_ZC); // multiplicative inverse of u

    const int zc_inv_2 = modulo_multiplicative_inverse(2, N_ZC);
    for (int k = 0; k < N_ZC; k++) {
      const unsigned int j = (((k * (1 + inv_u * k)) % N_ZC) * zc_inv_2) % N_ZC;
      const double w = 2 * M_PI * j / N_ZC;
      const c16_t ru = {.r = (int16_t)(floor(32767.0 * cos(w))), .i = (int16_t)(floor(32767.0 * sin(w)))};
      // multiply by inverse of 2 (required since ru is exp[j 2\pi n])
      X_u[i][k] = ru;
    }
  }
  LOG_D(PHY, "compute_prach_seq: done init prach_tables\n");
}
