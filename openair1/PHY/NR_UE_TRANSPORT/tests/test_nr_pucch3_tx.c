/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

// Checks the UE PUCCH format 3 transmitter against the reference grids of pucch3_tx_vectors.txt,
// produced by an independent implementation written from TS 38.211 and TS 38.212 only.

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "PHY/NR_UE_TRANSPORT/pucch_nr.h"
#include "PHY/CODING/coding_defs.h"
#include "common/utils/LOG/log.h"

#define NB_SYMB 14
#define FFT_SIZE 1024
#define BWP_SIZE 51
// amplitude of the transmitted resource elements, and scale of the reference values
#define TX_AMP 8192
#define REF_SCALE 8192.0
// the reference is exact to 2^-14 and the transmitter works in Q15: about -70 dB EVM when they agree
#define MAX_EVM_DB -40.0

typedef struct {
  int nprb, nsym, start, hop, adddmrs, pi2bpsk, prb0, prb1, slot, hopid, gh, rnti, dataid, nbit, e;
  char bits[65];
} pf3_case_t;

// EVM in dB of the worst symbol of the occasion
static double run_case(const pf3_case_t *c, const int *ref)
{
  NR_DL_FRAME_PARMS fp = {.ofdm_symbol_size = FFT_SIZE, .N_RB_UL = BWP_SIZE, .N_RB_DL = BWP_SIZE, .symbols_per_slot = NB_SYMB};
  static c16_t grid[NB_SYMB * FFT_SIZE];
  memset(grid, 0, sizeof(grid));
  c16_t *txdataF[1] = {grid};

  uint64_t payload = 0;
  for (int i = 0; i < c->nbit; i++)
    payload |= (uint64_t)(c->bits[i] - '0') << i;

  const fapi_nr_ul_config_pucch_pdu pdu = {
      .rnti = c->rnti,
      .bwp_size = BWP_SIZE,
      .bwp_start = 0,
      .format_type = 3,
      .start_symbol_index = c->start,
      .nr_of_symbols = c->nsym,
      .prb_start = c->prb0,
      .prb_size = c->nprb,
      .hopping_id = c->hopid,
      .freq_hop_flag = c->hop,
      .group_hop_flag = c->gh == 1,
      .sequence_hop_flag = c->gh == 2,
      .second_hop_prb = c->prb1,
      .add_dmrs_flag = c->adddmrs,
      .data_scrambling_id = c->dataid,
      .pi_2bpsk = c->pi2bpsk,
      .n_bit = c->nbit,
      .payload = payload,
  };
  nr_generate_pucch3_4(txdataF, &fp, TX_AMP, c->slot, &pdu);

  double worst = -INFINITY;
  const int m_sc = NR_NB_SC_PER_RB * c->nprb;
  for (int l = 0; l < c->nsym; l++) {
    const int prb = c->hop && l >= c->nsym / 2 ? c->prb1 : c->prb0;
    const c16_t *got = grid + (c->start + l) * FFT_SIZE + NR_NB_SC_PER_RB * prb;
    const int *r = ref + 2 * l * m_sc;
    double s = 0, e = 0;
    for (int k = 0; k < m_sc; k++) {
      const double rr = r[2 * k] * TX_AMP / REF_SCALE, ri = r[2 * k + 1] * TX_AMP / REF_SCALE;
      s += rr * rr + ri * ri;
      e += (got[k].r - rr) * (got[k].r - rr) + (got[k].i - ri) * (got[k].i - ri);
    }
    worst = fmax(worst, 10 * log10(e / s));
  }
  return worst;
}

int main(int argc, char **argv)
{
  if (argc != 2) {
    fprintf(stderr, "usage: %s pucch3_tx_vectors.txt\n", argv[0]);
    return 2;
  }
  FILE *f = fopen(argv[1], "r");
  if (!f) {
    perror(argv[1]);
    return 2;
  }
  logInit();
  crcTableInit();

  int fails = 0, n = 0, expected = -1;
  char line[256];
  while (fgets(line, sizeof(line), f)) {
    pf3_case_t c;
    int idx;
    if (sscanf(line, "cases %d", &expected) == 1 || strncmp(line, "case ", 5) != 0)
      continue;
    if (sscanf(line,
               "case %d nprb %d nsym %d start %d hop %d adddmrs %d pi2bpsk %d prb0 %d prb1 %d slot %d hopid %d gh %d rnti %d "
               "dataid %d nbit %d e %d",
               &idx,
               &c.nprb,
               &c.nsym,
               &c.start,
               &c.hop,
               &c.adddmrs,
               &c.pi2bpsk,
               &c.prb0,
               &c.prb1,
               &c.slot,
               &c.hopid,
               &c.gh,
               &c.rnti,
               &c.dataid,
               &c.nbit,
               &c.e)
        != 16) {
      fprintf(stderr, "bad case header: %s", line);
      return 2;
    }
    if (fscanf(f, " bits %64s", c.bits) != 1 || (int)strlen(c.bits) != c.nbit) {
      fprintf(stderr, "case %d: bad payload\n", idx);
      return 2;
    }
    const int nval = 2 * c.nsym * NR_NB_SC_PER_RB * c.nprb;
    int *ref = malloc(nval * sizeof(*ref));
    for (int i = 0; i < nval; i++)
      if (fscanf(f, "%d", &ref[i]) != 1) {
        fprintf(stderr, "case %d: truncated\n", idx);
        return 2;
      }
    const double evm = run_case(&c, ref);
    free(ref);
    const bool ok = evm <= MAX_EVM_DB;
    printf(
        "%s case %2d: %2d PRB %2d symbols hop %d add-DMRS %d pi/2-BPSK %d group hopping %d, %2d bits on %4d: worst symbol EVM %.1f "
        "dB\n",
        ok ? "ok  " : "FAIL",
        idx,
        c.nprb,
        c.nsym,
        c.hop,
        c.adddmrs,
        c.pi2bpsk,
        c.gh,
        c.nbit,
        c.e,
        evm);
    fails += !ok;
    n++;
  }
  fclose(f);
  printf("%d/%d cases pass\n", n - fails, n);
  if (n != expected) {
    fprintf(stderr, "%d cases read, the file declares %d\n", n, expected);
    return 2;
  }
  return fails != 0;
}
