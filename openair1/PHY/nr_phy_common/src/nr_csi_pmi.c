/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "nr_csi_pmi.h"
#include <complex.h>
#include <math.h>
#include <limits.h>

// Largest N1*O1*N2*O2 over the supported (N1, N2): (3, 2)
#define MAX_BEAMS 96

typedef struct {
  double complex v[NR_CSI_PMI_MAX_PORTS / 2]; // DFT beam v_lm, |v_lm[i]| = 1
  double complex r_top[NR_CSI_PMI_MAX_PORTS]; // R * [v_lm; 0]
  double complex r_bottom[NR_CSI_PMI_MAX_PORTS]; // R * [0; v_lm]
} beam_t;

// k1, k2 of TS 38.214 Table 5.2.2.2.1-3, in units of O1 and O2
static void rank2_beam_offset(int n1, int n2, int i13, int *k1, int *k2)
{
  static const int k1_n1_gt_n2[4] = {0, 1, 0, 2};
  static const int k2_n1_gt_n2[4] = {0, 0, 1, 0};
  if (n2 == 1) {
    *k1 = i13;
    *k2 = 0;
  } else if (n1 == n2) {
    *k1 = i13 & 1;
    *k2 = i13 >> 1;
  } else {
    *k1 = k1_n1_gt_n2[i13];
    *k2 = k2_n1_gt_n2[i13];
  }
}

// w^H y with w = [v; phi * v]
static double complex precoded_dot(const beam_t *b, double complex phi, int half, const double complex *y)
{
  double complex top = 0, bottom = 0;
  for (int i = 0; i < half; i++) {
    top += conj(b->v[i]) * y[i];
    bottom += conj(b->v[i]) * y[half + i];
  }
  return top + conj(phi) * bottom;
}

// w1^H R w2 with w1 = [v1; phi1 * v1], w2 = [v2; phi2 * v2]
static double complex precoded_form(const beam_t *b1, double complex phi1, const beam_t *b2, double complex phi2, int ports)
{
  double complex y[NR_CSI_PMI_MAX_PORTS];
  for (int i = 0; i < ports; i++)
    y[i] = b2->r_top[i] + phi2 * b2->r_bottom[i];
  return precoded_dot(b1, phi1, ports / 2, y);
}

// exp(j 2 pi k / 48): N1 O1 and N2 O2 of every supported (N1, N2) divide 48
#define NUM_PHASES 48
static double complex beam_phase(int k)
{
  // cos(2 pi k / 48), k = 0..12
  static const double c[13] = {
      1.0,
      0.99144486137381038,
      0.96592582628906831,
      0.92387953251128674,
      0.86602540378443871,
      0.79335334029123517,
      0.70710678118654757,
      0.60876142900872066,
      0.5,
      0.38268343236508984,
      0.25881904510252074,
      0.13052619222005171,
      0.0,
  };
  const int r = k % 12;
  const double re = c[r], im = c[12 - r];
  // times j^(k / 12)
  switch (k / 12) {
    case 0:
      return re + im * I;
    case 1:
      return -im + re * I;
    case 2:
      return -re - im * I;
    default:
      return im - re * I;
  }
}

static bool subset_bit(const uint64_t codebook_subset[NR_CSI_SUBSET_WORDS], int k)
{
  return (codebook_subset[k / 64] >> (k % 64)) & 1;
}

int nr_csi_restrict_rank(int rank, uint8_t ri_restriction)
{
  if ((ri_restriction >> (rank - 1)) & 1)
    return rank;
  for (int r = rank - 1; r >= 1; r--)
    if ((ri_restriction >> (r - 1)) & 1)
      return r;
  for (int r = rank + 1; r <= 8; r++)
    if ((ri_restriction >> (r - 1)) & 1)
      return r;
  return 1;
}

// Lowest SINR in dB of CQI 1..15: OAI AWGN link-level values at BLER 0.1
static const int8_t cqi_min_sinr_db[16] = {INT8_MIN, -6, -4, -2, 1, 3, 4, 6, 8, 10, 11, 13, 16, 17, 19, 20};
// Spectral efficiency of CQI 0..15, TS 38.214 Table 5.2.2.1-2
static const double cqi_efficiency[16] =
    {0, 0.1523, 0.2344, 0.3770, 0.6016, 0.8770, 1.1758, 1.4766, 1.9141, 2.4063, 2.7305, 3.3223, 3.9023, 4.5234, 5.1152, 5.5547};

int nr_csi_cqi_from_sinr(int sinr_db)
{
  int cqi = 15;
  while (cqi > 0 && sinr_db < cqi_min_sinr_db[cqi])
    cqi--;
  return cqi;
}

static int to_db(double x)
{
  return x > 1e-3 ? (int)lround(10 * log10(x)) : -30;
}

// Estimated throughput of a rank: rank * efficiency of the CQI of its SINR
static double rank_throughput(int rank, int sinr_db)
{
  return rank * cqi_efficiency[nr_csi_cqi_from_sinr(sinr_db)];
}

// 2 layers with G = W^H R W / noise, det = det(I + G): MMSE SINR of layer k is 1 / [(I + G)^-1]_kk - 1; one codeword
// with the capacity of both layers
static int rank2_sinr_db(double det, double g11, double g22)
{
  const double sinr1 = det / (1 + g22) - 1;
  const double sinr2 = det / (1 + g11) - 1;
  return to_db(sqrt((1 + sinr1) * (1 + sinr2)) - 1);
}

// (N1, N2) of TS 38.214 Table 5.2.2.2.1-1 (2 ports) and 5.2.2.2.1-2 with 4, 8 and 12 ports
static bool supported_n1n2(int n1, int n2)
{
  return (n1 == 1 && n2 == 1) || (n1 == 2 && n2 == 1) || (n1 == 2 && n2 == 2) || (n1 == 4 && n2 == 1) || (n1 == 3 && n2 == 2)
         || (n1 == 6 && n2 == 1);
}

bool nr_csi_pmi_type1_single_panel(int n1,
                                   int n2,
                                   int rank,
                                   const c64_t *R,
                                   int num_re,
                                   uint32_t noise,
                                   const uint64_t codebook_subset[NR_CSI_SUBSET_WORDS],
                                   nr_csi_pmi_t *pmi,
                                   int *sinr_db)
{
  if (!supported_n1n2(n1, n2) || rank < 1 || rank > NR_CSI_PMI_MAX_RANK || num_re <= 0)
    return false;
  const int ports = 2 * n1 * n2;
  const int half = ports / 2;
  const bool two_ports = ports == 2;
  const int o1 = two_ports ? 1 : 4;
  const int o2 = n2 > 1 ? 4 : 1;
  const int beams_1 = n1 * o1;
  const int beams_2 = n2 * o2;

  // Covariance per RE, full Hermitian matrix
  double complex Rd[NR_CSI_PMI_MAX_PORTS][NR_CSI_PMI_MAX_PORTS];
  for (int i = 0; i < ports; i++)
    for (int j = i; j < ports; j++) {
      const c64_t r = R[i * ports + j];
      Rd[i][j] = ((double)r.r + I * (double)r.i) / num_re;
      Rd[j][i] = conj(Rd[i][j]);
    }

  beam_t beam[MAX_BEAMS];
  for (int l = 0; l < beams_1; l++)
    for (int m = 0; m < beams_2; m++) {
      beam_t *b = &beam[l * beams_2 + m];
      for (int a1 = 0; a1 < n1; a1++)
        for (int a2 = 0; a2 < n2; a2++)
          b->v[a1 * n2 + a2] = beam_phase((l * a1 * (NUM_PHASES / beams_1) + m * a2 * (NUM_PHASES / beams_2)) % NUM_PHASES);
      for (int i = 0; i < ports; i++) {
        b->r_top[i] = 0;
        b->r_bottom[i] = 0;
        for (int k = 0; k < half; k++) {
          b->r_top[i] += Rd[i][k] * b->v[k];
          b->r_bottom[i] += Rd[i][half + k] * b->v[k];
        }
      }
    }

  static const double complex phi[4] = {1, I, -1, -I};
  const double n = noise > 0 ? noise : 1;
  *pmi = (nr_csi_pmi_t){0};

  if (rank == 1) {
    // Table 5.2.2.2.1-1 / -5: W = [v_lm; phi_n v_lm] / sqrt(P)
    double best = -1;
    for (int l = 0; l < beams_1; l++)
      for (int m = 0; m < beams_2; m++) {
        if (!two_ports && !subset_bit(codebook_subset, l * beams_2 + m))
          continue;
        const beam_t *b = &beam[l * beams_2 + m];
        for (int i2 = 0; i2 < 4; i2++) {
          if (two_ports && !subset_bit(codebook_subset, i2))
            continue;
          const double power = creal(precoded_form(b, phi[i2], b, phi[i2], ports)) / ports;
          if (power > best) {
            best = power;
            *pmi = (nr_csi_pmi_t){.i_1_1 = l, .i_1_2 = m, .i_2 = i2};
          }
        }
      }
    if (best < 0)
      return false;
    *sinr_db = to_db(best / n);
    return true;
  }

  // Table 5.2.2.2.1-1 / -6: W = [v_lm, v_l'm'; phi_n v_lm, -phi_n v_l'm'] / sqrt(2P)
  const int num_i13 = two_ports ? 1 : (n1 == 2 && n2 == 1) ? 2 : 4;
  double best = -1, best_g11 = 0, best_g22 = 0;
  for (int l = 0; l < beams_1; l++)
    for (int m = 0; m < beams_2; m++)
      for (int i13 = 0; i13 < num_i13; i13++) {
        int k1, k2;
        rank2_beam_offset(n1, n2, i13, &k1, &k2);
        const int beam1 = l * beams_2 + m;
        const int beam2 = ((l + k1 * o1) % beams_1) * beams_2 + (m + k2 * o2) % beams_2;
        // a precoder of two beams is based on both
        if (!two_ports && (!subset_bit(codebook_subset, beam1) || !subset_bit(codebook_subset, beam2)))
          continue;
        const beam_t *b1 = &beam[beam1];
        const beam_t *b2 = &beam[beam2];
        for (int i2 = 0; i2 < 2; i2++) {
          if (two_ports && !subset_bit(codebook_subset, 4 + i2))
            continue;
          const double g11 = creal(precoded_form(b1, phi[i2], b1, phi[i2], ports)) / (2 * ports * n);
          const double g22 = creal(precoded_form(b2, -phi[i2], b2, -phi[i2], ports)) / (2 * ports * n);
          const double complex g12 = precoded_form(b1, phi[i2], b2, -phi[i2], ports) / (2 * ports * n);
          const double det = (1 + g11) * (1 + g22) - creal(g12 * conj(g12));
          if (det > best) {
            best = det;
            best_g11 = g11;
            best_g22 = g22;
            *pmi = (nr_csi_pmi_t){.i_1_1 = l, .i_1_2 = m, .i_1_3 = i13, .i_2 = i2};
          }
        }
      }
  if (best < 0)
    return false;
  *sinr_db = rank2_sinr_db(best, best_g11, best_g22);
  return true;
}

bool nr_csi_ri_pmi_type1_single_panel(int n1,
                                      int n2,
                                      int max_rank,
                                      uint8_t ri_restriction,
                                      const c64_t *R,
                                      int num_re,
                                      uint32_t noise,
                                      const uint64_t codebook_subset[NR_CSI_SUBSET_WORDS],
                                      int *rank,
                                      nr_csi_pmi_t *pmi,
                                      int *sinr_db)
{
  double best = -1;
  for (int r = 1; r <= max_rank && r <= NR_CSI_PMI_MAX_RANK; r++) {
    if (!((ri_restriction >> (r - 1)) & 1))
      continue;
    nr_csi_pmi_t p;
    int s;
    if (!nr_csi_pmi_type1_single_panel(n1, n2, r, R, num_re, noise, codebook_subset, &p, &s))
      continue;
    const double se = rank_throughput(r, s);
    if (se > best) {
      best = se;
      *rank = r;
      *pmi = p;
      *sinr_db = s;
    }
  }
  return best >= 0;
}

bool nr_csi_ri_pmi_all_restricted(int n1,
                                  int n2,
                                  int max_rank,
                                  uint8_t ri_restriction,
                                  const uint64_t codebook_subset[NR_CSI_SUBSET_WORDS])
{
  if (!supported_n1n2(n1, n2))
    return false;
  // any allowed precoder is selected on a zero channel
  const c64_t R[NR_CSI_PMI_MAX_PORTS * NR_CSI_PMI_MAX_PORTS] = {0};
  int rank, sinr_db;
  nr_csi_pmi_t pmi;
  return !nr_csi_ri_pmi_type1_single_panel(n1, n2, max_rank, ri_restriction, R, 1, 1, codebook_subset, &rank, &pmi, &sinr_db);
}

bool nr_csi_ri_port_selection(int ports,
                              int max_rank,
                              uint8_t ri_restriction,
                              const c64_t *R,
                              int num_re,
                              uint32_t noise,
                              int *rank,
                              int *sinr_db)
{
  if (ports < 1 || ports > NR_CSI_PMI_MAX_PORTS || num_re <= 0)
    return false;
  const double n = (double)num_re * (noise > 0 ? noise : 1);
  double best = -1;
  for (int r = 1; r <= max_rank && r <= ports && r <= NR_CSI_PMI_MAX_RANK; r++) {
    if (!((ri_restriction >> (r - 1)) & 1))
      continue;
    int s;
    if (r == 1) {
      s = to_db(R[0].r / n);
    } else {
      // W = I_2 / sqrt(2)
      const double g11 = R[0].r / (2 * n);
      const double g22 = R[ports + 1].r / (2 * n);
      const double complex g12 = (R[1].r + I * (double)R[1].i) / (2 * n);
      s = rank2_sinr_db((1 + g11) * (1 + g22) - creal(g12 * conj(g12)), g11, g22);
    }
    const double se = rank_throughput(r, s);
    if (se > best) {
      best = se;
      *rank = r;
      *sinr_db = s;
    }
  }
  return best >= 0;
}
