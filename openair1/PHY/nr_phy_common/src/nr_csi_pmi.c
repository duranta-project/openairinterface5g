/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "nr_csi_pmi.h"
#include <complex.h>
#include <math.h>
#include <limits.h>

// Largest N1 N2: 16 ports per polarization
#define MAX_HALF (NR_CSI_PMI_MAX_PORTS / 2)
// Largest N1 O1 N2 O2: (N1, N2) = (4, 4) and (8, 2)
#define MAX_BEAMS 256
// Largest N1 O1 ((16, 1)) and N2 O2 ((4, 4))
#define MAX_BEAMS_1 64
#define MAX_BEAMS_2 16
// Largest number of port index differences 2 N1 - 1 ((16, 1)) and 2 N2 - 1 ((4, 4))
#define MAX_DIFF_1 31
#define MAX_DIFF_2 7

// a * b without the C99 Annex G inf/nan handling of '*', a __muldc3 call per product
static inline double complex cmul(double complex a, double complex b)
{
  return CMPLX(creal(a) * creal(b) - cimag(a) * cimag(b), creal(a) * cimag(b) + cimag(a) * creal(b));
}

// exp(j 2 pi k / 192), 0 <= k < 192: N1 O1 and N2 O2 of every (N1, N2) divide 192
#define NUM_PHASES 192
static double complex unit_phase(int k)
{
  // cos(2 pi k / 192), k = 0..48
  static const double c[49] = {1.0,
                               0.9994645874763657,
                               0.9978589232386035,
                               0.9951847266721969,
                               0.9914448613738104,
                               0.986643332084879,
                               0.9807852804032304,
                               0.9738769792773336,
                               0.9659258262890683,
                               0.9569403357322088,
                               0.9469301294951057,
                               0.9359059267573258,
                               0.9238795325112867,
                               0.9108638249211758,
                               0.8968727415326884,
                               0.881921264348355,
                               0.8660254037844387,
                               0.8492021815265789,
                               0.8314696123025452,
                               0.8128466845916152,
                               0.7933533402912352,
                               0.773010453362737,
                               0.7518398074789774,
                               0.7298640726978357,
                               0.7071067811865476,
                               0.6835923020228712,
                               0.6593458151000688,
                               0.6343932841636455,
                               0.6087614290087207,
                               0.5824776968678022,
                               0.5555702330196024,
                               0.5280678506503681,
                               0.5000000000000001,
                               0.4713967368259976,
                               0.44228869021900125,
                               0.4127070298043947,
                               0.38268343236508984,
                               0.3522500479212336,
                               0.3214394653031617,
                               0.2902846772544625,
                               0.25881904510252074,
                               0.22707626303437345,
                               0.19509032201612833,
                               0.16289547339458882,
                               0.1305261922200517,
                               0.09801714032956055,
                               0.06540312923014327,
                               0.032719082821776165,
                               0.0};
  const int r = k % 48;
  const double re = c[r], im = c[48 - r];
  // times j^(k / 48)
  switch (k / 48) {
    case 0:
      return CMPLX(re, im);
    case 1:
      return CMPLX(-im, re);
    case 2:
      return CMPLX(-re, -im);
    default:
      return CMPLX(im, -re);
  }
}

/*
 * Type I single-panel codebook, codebookMode 1 (TS 38.214 Section 5.2.2.2.1). With H = N1 N2 ports per polarization,
 * the precoders of ranks 1 and 2 are
 *   W = [v_lm; phi v_lm] / sqrt(P),   W = [v_lm, v_l'm'; phi v_lm, -phi v_l'm'] / sqrt(2P)
 * with the DFT beam v_lm[i] = u1^(l i1) u2^(m i2), i = i1 N2 + i2, u1 = exp(j 2 pi / (N1 O1)), u2 = exp(j 2 pi / (N2 O2)),
 * and (l', m') = (l + d, m + e), (d, e) = (k1 O1, k2 O2) of i_1,3 (Table 5.2.2.2.1-3).
 *
 * Every entry of W^H R W is a quadratic form of the polarization blocks R_ab (H x H) of R: for columns [v; x v] and
 * [v'; y v'],
 *   [v; x v]^H R [v'; y v'] = v^H M v',  M = R_00 + y R_01 + conj(x) R_10 + conj(x) y R_11
 * and, since v_{l+d,m+e}[k] = v_lm[k] v_de[k], for every beam (l, m)
 *   v_lm^H M v_{l+d,m+e} = sum over i, k of u1^(l (k1 - i1)) u2^(m (k2 - i2)) M[i][k] v_de[k]
 *                        = sum over (t1, t2) of S[t1][t2] u1^(l t1) u2^(m t2)
 *   S[t1][t2] = sum over k - i = (t1, t2) of M[i][k] v_de[k],  |t1| < N1, |t2| < N2
 * The forms of all N1 O1 N2 O2 beams are a 2D DFT of the (2 N1 - 1) x (2 N2 - 1) index-difference sums S: O(H^2) for S
 * and O(N1 O1 N2 (N1 + O2 N2)) for the DFT, instead of O(H^2) per beam.
 */
typedef struct {
  int n1, n2; // ports per polarization along each dimension
  int o1, o2; // oversampling
  int beams_1, beams_2; // N1 O1, N2 O2
  double complex root_1[MAX_BEAMS_1]; // u1^k
  double complex root_2[MAX_BEAMS_2]; // u2^k
} codebook_t;

static codebook_t make_codebook(int n1, int n2)
{
  codebook_t c = {.n1 = n1, .n2 = n2, .o1 = n1 > 1 ? 4 : 1, .o2 = n2 > 1 ? 4 : 1};
  c.beams_1 = n1 * c.o1;
  c.beams_2 = n2 * c.o2;
  for (int k = 0; k < c.beams_1; k++)
    c.root_1[k] = unit_phase(k * (NUM_PHASES / c.beams_1));
  for (int k = 0; k < c.beams_2; k++)
    c.root_2[k] = unit_phase(k * (NUM_PHASES / c.beams_2));
  return c;
}

// M = sum over a, b of coef[a][b] R_ab
static void combine_blocks(int half,
                           const double complex R[][NR_CSI_PMI_MAX_PORTS],
                           const double complex coef[2][2],
                           double complex M[][MAX_HALF])
{
  for (int i = 0; i < half; i++)
    for (int k = 0; k < half; k++) {
      M[i][k] = 0;
      for (int a = 0; a < 2; a++)
        for (int b = 0; b < 2; b++)
          M[i][k] += cmul(coef[a][b], R[a * half + i][b * half + k]);
    }
}

// S[t1 + N1 - 1][t2 + N2 - 1] = sum over k - i = (t1, t2) of M[i][k] v_de[k]
static void difference_sums(const codebook_t *c,
                            const double complex M[][MAX_HALF],
                            int d,
                            int e,
                            double complex S[MAX_DIFF_1][MAX_DIFF_2])
{
  const int n1 = c->n1, n2 = c->n2;
  for (int t1 = 0; t1 < 2 * n1 - 1; t1++)
    for (int t2 = 0; t2 < 2 * n2 - 1; t2++)
      S[t1][t2] = 0;
  for (int k1 = 0; k1 < n1; k1++)
    for (int k2 = 0; k2 < n2; k2++) {
      const int k = k1 * n2 + k2;
      const double complex v_de = cmul(c->root_1[d * k1 % c->beams_1], c->root_2[e * k2 % c->beams_2]);
      for (int i1 = 0; i1 < n1; i1++)
        for (int i2 = 0; i2 < n2; i2++)
          S[k1 - i1 + n1 - 1][k2 - i2 + n2 - 1] += cmul(M[i1 * n2 + i2][k], v_de);
    }
}

// sum over 0 <= t < num of x[t] root^(beam (t - (num - 1) / 2)), root the beams-th roots of unity: x[t] is the sum of
// index difference t - (num - 1) / 2
static double complex dft_point(const double complex *x, int stride, int num, const double complex *root, int beams, int beam)
{
  int idx = (beam * (beams - (num - 1) / 2)) % beams;
  double complex acc = 0;
  for (int t = 0; t < num; t++) {
    acc += cmul(x[t * stride], root[idx]);
    idx += beam;
    if (idx >= beams)
      idx -= beams;
  }
  return acc;
}

// forms[l N2 O2 + m] = v_lm^H M v_{l+d,m+e} for every beam, the 2D DFT of the difference sums S: along t1 first, the
// longer dimension (N1 >= N2)
static void beam_forms(const codebook_t *c, const double complex M[][MAX_HALF], int d, int e, double complex forms[MAX_BEAMS])
{
  double complex S[MAX_DIFF_1][MAX_DIFF_2];
  difference_sums(c, M, d, e, S);
  const int t1_num = 2 * c->n1 - 1, t2_num = 2 * c->n2 - 1;
  // S_l[l][t2] = sum over t1 of S[t1][t2] u1^(l t1)
  double complex S_l[MAX_BEAMS_1][MAX_DIFF_2];
  for (int l = 0; l < c->beams_1; l++)
    for (int t2 = 0; t2 < t2_num; t2++)
      S_l[l][t2] = dft_point(&S[0][t2], MAX_DIFF_2, t1_num, c->root_1, c->beams_1, l);
  for (int l = 0; l < c->beams_1; l++)
    for (int m = 0; m < c->beams_2; m++)
      forms[l * c->beams_2 + m] = dft_point(S_l[l], 1, t2_num, c->root_2, c->beams_2, m);
}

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

// (N1, N2) of TS 38.214 Table 5.2.2.2.1-1 (2 ports) and 5.2.2.2.1-2
static bool supported_n1n2(int n1, int n2)
{
  static const int8_t n1_n2[][2] =
      {{1, 1}, {2, 1}, {2, 2}, {4, 1}, {3, 2}, {6, 1}, {4, 2}, {8, 1}, {4, 3}, {6, 2}, {12, 1}, {4, 4}, {8, 2}, {16, 1}};
  for (int i = 0; i < (int)(sizeof(n1_n2) / sizeof(n1_n2[0])); i++)
    if (n1_n2[i][0] == n1 && n1_n2[i][1] == n2)
      return true;
  return false;
}

// co-phasing phi_n = j^n
static const double complex phi[4] = {1, I, -1, -I};

// Received power of every rank 1 precoder, P times: [v; phi_n v]^H R [v; phi_n v] = D + 2 Re(phi_n Q) with
// D = v^H (R_00 + R_11) v and Q = v^H R_01 v (v^H R_10 v = conj(Q))
typedef struct {
  double complex D[MAX_BEAMS];
  double complex Q[MAX_BEAMS];
} beam_power_t;

static void all_beam_powers(const codebook_t *c, int half, const double complex R[][NR_CSI_PMI_MAX_PORTS], beam_power_t *p)
{
  static const double complex coef_D[2][2] = {{1, 0}, {0, 1}};
  static const double complex coef_Q[2][2] = {{0, 1}, {0, 0}};
  double complex M[MAX_HALF][MAX_HALF];
  combine_blocks(half, R, coef_D, M);
  beam_forms(c, M, 0, 0, p->D);
  combine_blocks(half, R, coef_Q, M);
  beam_forms(c, M, 0, 0, p->Q);
}

static double beam_power(const beam_power_t *p, int beam, int n)
{
  return creal(p->D[beam]) + 2 * creal(cmul(phi[n], p->Q[beam]));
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
  const codebook_t c = make_codebook(n1, n2);
  const int ports = 2 * n1 * n2;
  const int half = n1 * n2;
  const bool two_ports = ports == 2;

  // Covariance per RE, full Hermitian matrix
  double complex Rd[NR_CSI_PMI_MAX_PORTS][NR_CSI_PMI_MAX_PORTS];
  for (int i = 0; i < ports; i++)
    for (int j = i; j < ports; j++) {
      const c64_t r = R[i * ports + j];
      Rd[i][j] = CMPLX((double)r.r / num_re, (double)r.i / num_re);
      Rd[j][i] = conj(Rd[i][j]);
    }

  beam_power_t power;
  all_beam_powers(&c, half, Rd, &power);
  const double n = noise > 0 ? noise : 1;
  *pmi = (nr_csi_pmi_t){0};

  if (rank == 1) {
    // Table 5.2.2.2.1-1 / -5: W = [v_lm; phi_n v_lm] / sqrt(P)
    double best = -1;
    for (int beam = 0; beam < c.beams_1 * c.beams_2; beam++) {
      if (!two_ports && !subset_bit(codebook_subset, beam))
        continue;
      for (int i2 = 0; i2 < 4; i2++) {
        if (two_ports && !subset_bit(codebook_subset, i2))
          continue;
        const double p = beam_power(&power, beam, i2) / ports;
        if (p > best) {
          best = p;
          *pmi = (nr_csi_pmi_t){.i_1_1 = beam / c.beams_2, .i_1_2 = beam % c.beams_2, .i_2 = i2};
        }
      }
    }
    if (best < 0)
      return false;
    *sinr_db = to_db(best / n);
    return true;
  }

  // Table 5.2.2.2.1-1 / -6: W = [v_lm, v_l'm'; phi_n v_lm, -phi_n v_l'm'] / sqrt(2P), G = W^H R W / noise
  const int num_i13 = two_ports ? 1 : (n1 == 2 && n2 == 1) ? 2 : 4;
  const double scale = 2.0 * ports * n;
  // G_12 of the two columns: [v; phi_n v]^H R [v'; -phi_n v'] = v^H M_n v', M_n = R_00 - phi_n R_01 + conj(phi_n) R_10 - R_11
  double complex M[2][MAX_HALF][MAX_HALF];
  for (int i2 = 0; i2 < 2; i2++) {
    const double complex coef[2][2] = {{1, -phi[i2]}, {conj(phi[i2]), -1}};
    combine_blocks(half, Rd, coef, M[i2]);
  }
  double best = -1, best_g11 = 0, best_g22 = 0;
  for (int i13 = 0; i13 < num_i13; i13++) {
    int k1, k2;
    rank2_beam_offset(n1, n2, i13, &k1, &k2);
    const int d = k1 * c.o1, e = k2 * c.o2;
    for (int i2 = 0; i2 < 2; i2++) {
      if (two_ports && !subset_bit(codebook_subset, 4 + i2))
        continue;
      // G_12 of every first beam v_lm
      double complex g12_all[MAX_BEAMS];
      beam_forms(&c, M[i2], d, e, g12_all);
      for (int l = 0; l < c.beams_1; l++)
        for (int m = 0; m < c.beams_2; m++) {
          const int beam1 = l * c.beams_2 + m;
          const int beam2 = ((l + d) % c.beams_1) * c.beams_2 + (m + e) % c.beams_2;
          // a precoder of two beams is based on both
          if (!two_ports && (!subset_bit(codebook_subset, beam1) || !subset_bit(codebook_subset, beam2)))
            continue;
          const double g11 = beam_power(&power, beam1, i2) / scale;
          const double g22 = beam_power(&power, beam2, i2 + 2) / scale; // -phi_n = phi_{n+2}
          const double complex g12 = g12_all[beam1] / scale;
          const double det = (1 + g11) * (1 + g22) - (creal(g12) * creal(g12) + cimag(g12) * cimag(g12));
          if (det > best) {
            best = det;
            best_g11 = g11;
            best_g22 = g22;
            *pmi = (nr_csi_pmi_t){.i_1_1 = l, .i_1_2 = m, .i_1_3 = i13, .i_2 = i2};
          }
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
