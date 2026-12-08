/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "invariants.h"

#include <stdbool.h>
#include <string.h>

#include "common/utils/assertions.h"

/* An allocation of contiguous RBs over contiguous symbols. */
typedef struct {
  int rb0;
  int nrb;
  int sym0;
  int nsym;
} sim_area_t;

static bool overlap(int a0, int na, int b0, int nb)
{
  return a0 < b0 + nb && b0 < a0 + na;
}

static bool area_overlap(const sim_area_t *a, const sim_area_t *b)
{
  return overlap(a->rb0, a->nrb, b->rb0, b->nrb) && overlap(a->sym0, a->nsym, b->sym0, b->nsym);
}

static int count_overlaps(const sim_area_t *a, int n)
{
  int count = 0;
  for (int i = 0; i < n; i++)
    for (int j = i + 1; j < n; j++)
      count += area_overlap(&a[i], &a[j]);
  return count;
}

typedef struct {
  const nfapi_nr_dl_tti_pdcch_pdu_rel15_t *coreset;
  int cce;
  int al;
} sim_dci_t;

static bool same_coreset(const nfapi_nr_dl_tti_pdcch_pdu_rel15_t *a, const nfapi_nr_dl_tti_pdcch_pdu_rel15_t *b)
{
  return a->BWPStart == b->BWPStart && a->StartSymbolIndex == b->StartSymbolIndex
         && memcmp(a->FreqDomainResource, b->FreqDomainResource, sizeof(a->FreqDomainResource)) == 0;
}

static int add_dcis(sim_dci_t *dci, int n, int max, const nfapi_nr_dl_tti_pdcch_pdu_rel15_t *p)
{
  for (int d = 0; d < p->numDlDci; d++) {
    AssertFatal(n < max, "too many DCIs\n");
    dci[n++] = (sim_dci_t){.coreset = p, .cce = p->dci_pdu[d].CceIndex, .al = p->dci_pdu[d].AggregationLevel};
  }
  return n;
}

/* PRBs and symbols of one PUCCH hop. */
static sim_area_t pucch_hop(const nfapi_nr_pucch_pdu_t *p, int hop)
{
  const int half = p->freq_hop_flag ? p->nr_of_symbols / 2 : p->nr_of_symbols;
  const int prb = hop == 1 && p->freq_hop_flag ? p->second_hop_prb : p->prb_start;
  return (sim_area_t){.rb0 = p->bwp_start + prb,
                      .nrb = p->prb_size,
                      .sym0 = p->start_symbol_index + hop * half,
                      .nsym = hop == 1 ? p->nr_of_symbols - half : half};
}

static bool pucch_collide(const nfapi_nr_pucch_pdu_t *a, const nfapi_nr_pucch_pdu_t *b)
{
  if (a->rnti == b->rnti)
    return false;
  /* PUCCH formats 0 and 1 of different UEs can share PRBs with different cyclic shifts */
  if (a->format_type < 2 && b->format_type < 2 && a->initial_cyclic_shift != b->initial_cyclic_shift)
    return false;
  const int hops_a = a->freq_hop_flag ? 2 : 1;
  const int hops_b = b->freq_hop_flag ? 2 : 1;
  for (int i = 0; i < hops_a; i++)
    for (int j = 0; j < hops_b; j++) {
      const sim_area_t ha = pucch_hop(a, i);
      const sim_area_t hb = pucch_hop(b, j);
      if (area_overlap(&ha, &hb))
        return true;
    }
  return false;
}

void sim_check_invariants(const NR_Sched_Rsp_t *rsp, sim_invariants_t *inv)
{
  enum { MAX = 256 };
  sim_area_t area[MAX];
  sim_dci_t dci[MAX];
  int n_area = 0;
  int n_dci = 0;

  const nfapi_nr_dl_tti_request_body_t *dl = &rsp->DL_req.dl_tti_request_body;
  for (int i = 0; i < dl->nPDUs; i++) {
    const nfapi_nr_dl_tti_request_pdu_t *p = &dl->dl_tti_pdu_list[i];
    if (p->PDUType == NFAPI_NR_DL_TTI_PDCCH_PDU_TYPE) {
      n_dci = add_dcis(dci, n_dci, MAX, &p->pdcch_pdu.pdcch_pdu_rel15);
    } else if (p->PDUType == NFAPI_NR_DL_TTI_PDSCH_PDU_TYPE) {
      const nfapi_nr_dl_tti_pdsch_pdu_rel15_t *s = &p->pdsch_pdu.pdsch_pdu_rel15;
      AssertFatal(s->resourceAlloc == 1, "PDSCH resource allocation type %d not checked\n", s->resourceAlloc);
      area[n_area++] = (sim_area_t){s->BWPStart + s->rbStart, s->rbSize, s->StartSymbolIndex, s->NrOfSymbols};
    }
  }
  inv->pdsch_overlap += count_overlaps(area, n_area);

  for (int i = 0; i < rsp->UL_dci_req.numPdus; i++)
    n_dci = add_dcis(dci, n_dci, MAX, &rsp->UL_dci_req.ul_dci_pdu_list[i].pdcch_pdu.pdcch_pdu_rel15);
  for (int i = 0; i < n_dci; i++)
    for (int j = i + 1; j < n_dci; j++)
      inv->cce_overlap += same_coreset(dci[i].coreset, dci[j].coreset) && overlap(dci[i].cce, dci[i].al, dci[j].cce, dci[j].al);

  n_area = 0;
  const nfapi_nr_pucch_pdu_t *pucch[MAX];
  int n_pucch = 0;
  for (int i = 0; i < rsp->UL_tti_req.n_pdus; i++) {
    const nfapi_nr_ul_tti_request_number_of_pdus_t *p = &rsp->UL_tti_req.pdus_list[i];
    if (p->pdu_type == NFAPI_NR_UL_CONFIG_PUSCH_PDU_TYPE) {
      const nfapi_nr_pusch_pdu_t *s = &p->pusch_pdu;
      AssertFatal(s->resource_alloc == 1, "PUSCH resource allocation type %d not checked\n", s->resource_alloc);
      area[n_area++] = (sim_area_t){s->bwp_start + s->rb_start, s->rb_size, s->start_symbol_index, s->nr_of_symbols};
    } else if (p->pdu_type == NFAPI_NR_UL_CONFIG_PUCCH_PDU_TYPE) {
      pucch[n_pucch++] = &p->pucch_pdu;
    }
  }
  inv->pusch_overlap += count_overlaps(area, n_area);
  for (int i = 0; i < n_pucch; i++)
    for (int j = i + 1; j < n_pucch; j++)
      inv->pucch_overlap += pucch_collide(pucch[i], pucch[j]);
}
