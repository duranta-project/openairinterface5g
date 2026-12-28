/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "invariants.h"

#include <stdbool.h>
#include <string.h>

#include "common/utils/assertions.h"

/* An allocation of contiguous RBs over contiguous symbols. For PDSCH and
 * PUSCH, also its UE and DMRS, to tell MU-MIMO pairs. */
typedef struct {
  int rb0;
  int nrb;
  int sym0;
  int nsym;
  uint16_t rnti;
  uint16_t dmrs_symbols;
  int cdm_groups_no_data;
  int dmrs_type; /* FAPI dmrsConfigType: 0 type 1, 1 type 2 */
  uint16_t dmrs_ports;
} sim_area_t;

static bool overlap(int a0, int na, int b0, int nb)
{
  return a0 < b0 + nb && b0 < a0 + na;
}

static bool area_overlap(const sim_area_t *a, const sim_area_t *b)
{
  return overlap(a->rb0, a->nrb, b->rb0, b->nrb) && overlap(a->sym0, a->nsym, b->sym0, b->nsym);
}

/* The DMRS ports of `a` are in its CDM groups without data: TS 38.211 Tables
 * 7.4.1.1.2-1/2, ports 2k and 2k+1 in CDM group k mod 2 (type 1) or k mod 3
 * (type 2). */
static bool ports_in_cdm_groups(const sim_area_t *a)
{
  for (int p = 0; p < 16; p++)
    if (a->dmrs_ports & (1 << p) && (p / 2) % (a->dmrs_type ? 3 : 2) >= a->cdm_groups_no_data)
      return false;
  return true;
}

static bool mu_mimo_pair(const sim_area_t *a, const sim_area_t *b)
{
  return a->rnti != b->rnti && a->dmrs_symbols == b->dmrs_symbols && a->dmrs_type == b->dmrs_type
         && a->cdm_groups_no_data == b->cdm_groups_no_data && (a->dmrs_ports & b->dmrs_ports) == 0 && ports_in_cdm_groups(a)
         && ports_in_cdm_groups(b);
}

/* Count the overlapping pairs in *invalid, or in *mu if they are MU-MIMO pairs. */
static void count_overlaps(const sim_area_t *a, int n, int *invalid, int *mu)
{
  for (int i = 0; i < n; i++)
    for (int j = i + 1; j < n; j++) {
      if (!area_overlap(&a[i], &a[j]))
        continue;
      if (mu && mu_mimo_pair(&a[i], &a[j]))
        (*mu)++;
      else
        (*invalid)++;
    }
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
  sim_area_t area[MAX] = {0}; /* initialized: GCC cannot see that count_overlaps() reads only n_area */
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
      area[n_area++] = (sim_area_t){.rb0 = s->BWPStart + s->rbStart,
                                    .nrb = s->rbSize,
                                    .sym0 = s->StartSymbolIndex,
                                    .nsym = s->NrOfSymbols,
                                    .rnti = s->rnti,
                                    .dmrs_symbols = s->dlDmrsSymbPos,
                                    .cdm_groups_no_data = s->numDmrsCdmGrpsNoData,
                                    .dmrs_type = s->dmrsConfigType,
                                    .dmrs_ports = s->dmrsPorts};
    }
  }
  count_overlaps(area, n_area, &inv->pdsch_overlap, &inv->pdsch_mu_pairs);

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
      area[n_area++] = (sim_area_t){.rb0 = s->bwp_start + s->rb_start,
                                    .nrb = s->rb_size,
                                    .sym0 = s->start_symbol_index,
                                    .nsym = s->nr_of_symbols,
                                    .rnti = s->rnti,
                                    .dmrs_symbols = s->ul_dmrs_symb_pos,
                                    .cdm_groups_no_data = s->num_dmrs_cdm_grps_no_data,
                                    .dmrs_type = s->dmrs_config_type,
                                    .dmrs_ports = s->dmrs_ports};
    } else if (p->pdu_type == NFAPI_NR_UL_CONFIG_PUCCH_PDU_TYPE) {
      pucch[n_pucch++] = &p->pucch_pdu;
    }
  }
  count_overlaps(area, n_area, &inv->pusch_overlap, &inv->pusch_mu_pairs);
  for (int i = 0; i < n_pucch; i++)
    for (int j = i + 1; j < n_pucch; j++)
      inv->pucch_overlap += pucch_collide(pucch[i], pucch[j]);
}
