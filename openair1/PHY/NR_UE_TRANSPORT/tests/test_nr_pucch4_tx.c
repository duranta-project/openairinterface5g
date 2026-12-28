/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

// Checks the UE PUCCH format 4 transmitter for every orthogonal sequence: the data symbols against the block-wise
// spreading and transform precoding of TS 38.211 6.3.2.6.3-4, and the DMRS against the one of format 3 (checked by
// test_nr_pucch3_tx) with the cyclic shift of TS 38.211 Table 6.4.1.3.3.1-1.

#include <complex.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "PHY/NR_UE_TRANSPORT/pucch_nr.h"
#include "PHY/NR_REFSIG/nr_refsig.h"
#include "PHY/CODING/coding_defs.h"
#include "common/utils/LOG/log.h"

#define NB_SYMB 14
#define FFT_SIZE 1024
#define BWP_SIZE 51
#define TX_AMP 8192
#define M_SC NR_NB_SC_PER_RB
#define MAX_EVM_DB -40.0

static c16_t grid3[NB_SYMB * FFT_SIZE], grid4[NB_SYMB * FFT_SIZE];

static double evm_db(const c16_t *got, const double complex *ref)
{
  double s = 0, e = 0;
  for (int k = 0; k < M_SC; k++) {
    const double complex d = got[k].r + I * got[k].i - ref[k];
    s += creal(ref[k] * conj(ref[k]));
    e += creal(d * conj(d));
  }
  return 10 * log10(e / s);
}

static double run_case(int n_sf, int n, bool pi2bpsk, int nbit)
{
  static const int m0[4] = {0, 6, 3, 9}; // Table 6.4.1.3.3.1-1
  const NR_DL_FRAME_PARMS fp = {.ofdm_symbol_size = FFT_SIZE,
                                .N_RB_UL = BWP_SIZE,
                                .N_RB_DL = BWP_SIZE,
                                .symbols_per_slot = NB_SYMB};
  fapi_nr_ul_config_pucch_pdu pdu = {
      .rnti = 0x4601,
      .bwp_size = BWP_SIZE,
      .format_type = 4,
      .nr_of_symbols = NB_SYMB,
      .prb_start = 7,
      .prb_size = 1,
      .hopping_id = 33,
      .data_scrambling_id = 501,
      .pi_2bpsk = pi2bpsk,
      .pre_dft_occ_len = n_sf,
      .pre_dft_occ_idx = n,
      .n_bit = nbit,
      .payload = 0xb39a6d5c2e17f048 & ((1ULL << nbit) - 1),
  };
  memset(grid3, 0, sizeof(grid3));
  memset(grid4, 0, sizeof(grid4));
  nr_generate_pucch3_4((c16_t *[]){grid4}, &fp, TX_AMP, 5, &pdu);
  pdu.format_type = 3;
  nr_generate_pucch3_4((c16_t *[]){grid3}, &fp, TX_AMP, 5, &pdu);

  // 14 symbols without additional DMRS: DMRS on symbols 3 and 10
  const int Qm = pi2bpsk ? 1 : 2;
  const int nsym_data = NB_SYMB - 2;
  const int m_d = M_SC / n_sf; // modulation symbols per OFDM symbol
  const int E = nsym_data * m_d * Qm;
  uint64_t b[(M_SC * 2 * NB_SYMB + 63) / 64] = {0};
  nr_uci_encoding(pdu.payload, nbit, E, Qm, b, false);
  const uint32_t *c = gold_cache((pdu.rnti << 15) + pdu.data_scrambling_id, (E + 31) / 32);

  double worst = -INFINITY;
  for (int l = 0, ld = 0; l < NB_SYMB; l++) {
    const int off = l * FFT_SIZE + M_SC * pdu.prb_start;
    double complex ref[M_SC];
    if (l == 3 || l == 10) {
      for (int k = 0; k < M_SC; k++)
        ref[k] = (grid3[off + k].r + I * grid3[off + k].i) * cexp(I * 2 * M_PI * m0[n] * k / M_SC);
    } else {
      double complex y[M_SC];
      for (int k = 0; k < M_SC; k++) {
        const int i = ld * m_d + k % m_d;
        double s[2];
        for (int q = 0; q < Qm; q++) {
          const int bit = i * Qm + q;
          s[q] = 1 - 2 * (int)(((b[bit / 64] >> (bit % 64)) ^ (c[bit / 32] >> (bit % 32))) & 1);
        }
        const double complex d = pi2bpsk ? s[0] * (1 + I) * (i % 2 ? I : 1) : s[0] + I * s[1];
        // Tables 6.3.2.6.3-1 and -2: w_n(k) = exp(-j 2 pi n floor(k N_SF / 12) / N_SF)
        y[k] = d * TX_AMP / M_SQRT2 * cexp(-I * 2 * M_PI * n * (k / m_d) / n_sf);
      }
      for (int k = 0; k < M_SC; k++) {
        ref[k] = 0;
        for (int m = 0; m < M_SC; m++)
          ref[k] += y[m] * cexp(-I * 2 * M_PI * m * k / M_SC) / sqrt(M_SC);
      }
      ld++;
    }
    worst = fmax(worst, evm_db(grid4 + off, ref));
  }
  return worst;
}

// 4 symbols with hopping and N_SF = 4 leave E = 12 bits: 12 UCI bits and their CRC do not fit, nothing is sent
static bool check_too_many_bits(void)
{
  NR_DL_FRAME_PARMS fp = {.ofdm_symbol_size = FFT_SIZE, .symbols_per_slot = NB_SYMB, .N_RB_UL = 24, .N_RB_DL = 24};
  const fapi_nr_ul_config_pucch_pdu pdu = {.format_type = 4,
                                           .nr_of_symbols = 4,
                                           .prb_size = 1,
                                           .freq_hop_flag = 1,
                                           .second_hop_prb = 10,
                                           .pre_dft_occ_len = 4,
                                           .n_bit = 12,
                                           .payload = 0xabc};
  memset(grid4, 0, sizeof(grid4));
  nr_generate_pucch3_4((c16_t *[]){grid4}, &fp, TX_AMP, 5, &pdu);
  for (int i = 0; i < sizeofArray(grid4); i++)
    if (grid4[i].r || grid4[i].i)
      return false;
  return true;
}

int main(void)
{
  logInit();
  crcTableInit();
  int fails = 0;
  for (int n_sf = 2; n_sf <= 4; n_sf += 2)
    for (int n = 0; n < n_sf; n++)
      for (int pi2bpsk = 0; pi2bpsk < 2; pi2bpsk++)
        for (int nbit = 4; nbit <= 12; nbit += 8) {
          const double evm = run_case(n_sf, n, pi2bpsk, nbit);
          const bool ok = evm <= MAX_EVM_DB;
          printf("%s N_SF %d n %d pi/2-BPSK %d %2d bits: worst symbol EVM %.1f dB\n",
                 ok ? "ok  " : "FAIL",
                 n_sf,
                 n,
                 pi2bpsk,
                 nbit,
                 evm);
          fails += !ok;
        }
  const bool ok = check_too_many_bits();
  printf("%s 12 bits in 12 coded bits: not sent\n", ok ? "ok  " : "FAIL");
  fails += !ok;
  return fails != 0;
}
