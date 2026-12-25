/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "phy.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "LAYER2/NR_MAC_COMMON/nr_mac.h"
#include "LAYER2/NR_MAC_COMMON/nr_mac_common.h"
#include "LAYER2/NR_MAC_gNB/mac_proto.h"
#include "common/utils/assertions.h"
#include "observe.h"
#include "openair2/LAYER2/nr_rlc/nr_rlc_oai_api.h"
#include "tests/common/nr_mac_test_setup.h"

/* RSSI reported with every UL indication: -30 dBFS, in the L1's encoding
 * (0.1 dB steps above -128 dBFS). */
#define SIM_RSSI (1280 - 300)
/* Timing advance command meaning "no change" (TS 38.213 4.2, 0..63). */
#define SIM_TA_NO_CHANGE 31
/* The L1 does not estimate TA on PUCCH. */
#define SIM_TA_INVALID 0xffff
/* SS-RSRP when the scenario sets none, dBm. */
#define SIM_DEFAULT_RSRP_DBM (-80)
/* Full buffer: keep at least this much data queued. */
#define SIM_FULL_BUFFER_BYTES (256 * 1024)
/* Headroom when the scenario sets none: practically no power limit. */
/* Pcmax reported in PHRs, dBm */
#define SIM_PCMAX_DBM 23
#define SIM_SDU_BYTES 1500
/* gNB transmit power over the whole carrier, dBm, spread evenly over its
 * REs: the energy metric counts radiated REs. */
#define SIM_GNB_POWER_DBM 43
/* SINR loss of a PDSCH with more layers than the channel's rank, dB */
#define SIM_RANK_MISMATCH_DB 30.0

static bool in_window_metrics(const sim_phy_t *phy, int slot)
{
  return slot >= phy->result->metrics_from;
}

static double dbm_to_w(double dbm)
{
  return pow(10.0, (dbm - 30) / 10);
}

static int in_window(const sim_forced_loss_t *l, int slot)
{
  return l->p > 0 && slot >= l->from && (l->to == 0 || slot < l->to);
}

/* UL SNR as the L1 encodes it in ul_cqi, see get_pusch_cqi(). */
static uint8_t ul_cqi_from_snr(double snr_db)
{
  const int snrx10 = lrint(snr_db * 10);
  if (snrx10 < -640)
    return 0;
  if (snrx10 > 635)
    return 255;
  return (640 + snrx10) / 5;
}

static sim_ue_t *find_ue(sim_phy_t *phy, uint16_t rnti)
{
  for (int i = 0; i < phy->scenario->num_ues; i++)
    if (phy->ue[i].rnti == rnti)
      return &phy->ue[i];
  return NULL;
}

static double dl_snr(const sim_ue_t *u, int slot)
{
  return sim_trace_at(&u->cfg->dl_snr, slot);
}

static double ul_snr(const sim_ue_t *u, int slot)
{
  return sim_trace_at(&u->cfg->ul_snr, slot);
}

static double ul_headroom(const sim_ue_t *u, int slot)
{
  return u->cfg->ul_headroom.n > 0 ? sim_trace_at(&u->cfg->ul_headroom, slot) : SIM_DEFAULT_HEADROOM_DB;
}

static sim_ue_result_t *ue_result(sim_phy_t *phy, const sim_ue_t *u)
{
  return &phy->result->ue[u - phy->ue];
}

static int ue_rank(const sim_ue_t *u)
{
  return u->cfg->rank > 0 ? u->cfg->rank : 1;
}

/* Transmit power of the UE over `rbs` RBs with closed-loop adjustment f_db,
 * capped at Pcmax, dBm. */
static double ue_power_dbm(const sim_phy_t *phy, const sim_ue_t *u, int slot, int rbs, double f_db)
{
  const double p = SIM_PCMAX_DBM - ul_headroom(u, slot) + 10 * log10(rbs << phy->mu) + f_db;
  return min(p, (double)SIM_PCMAX_DBM);
}

/* RBs and symbols of a PDSCH or PUSCH, and its layers. */
typedef struct {
  uint16_t rnti;
  int rb0;
  int nrb;
  int sym0;
  int nsym;
  int layers;
} sim_alloc_t;

static bool alloc_overlap(const sim_alloc_t *a, const sim_alloc_t *b)
{
  return a->rb0 < b->rb0 + b->nrb && b->rb0 < a->rb0 + a->nrb && a->sym0 < b->sym0 + b->nsym && b->sym0 < a->sym0 + a->nsym;
}

/* SINR of allocation `a` of UE u at SNR snr_db, expressed as the SNR the UE
 * would need alone for the same per-layer SINR. UEs co-scheduled on the same
 * RBs (MU-MIMO) interfere, fully in the same beam and attenuated by the
 * isolation in a different one. In DL the gNB's power is shared by all
 * layers on the RBs: *power_share is a's share. In UL each UE has its own
 * power: another UE interferes with the SNR power control gives it. Counts
 * the co-scheduled UEs in *mu_ues. */
static double mu_sinr_db(sim_phy_t *phy,
                         int slot,
                         bool ul,
                         const sim_ue_t *u,
                         double snr_db,
                         const sim_alloc_t *a,
                         const sim_alloc_t *all,
                         int n,
                         int *mu_ues,
                         double *power_share)
{
  int total_layers = a->layers;
  double interference = 0;
  int same_beam_ues = 0;
  *mu_ues = 0;
  *power_share = 1;
  for (int i = 0; i < n; i++) {
    const sim_alloc_t *b = &all[i];
    if (b == a || b->rnti == a->rnti || !alloc_overlap(a, b))
      continue;
    const sim_ue_t *v = NULL;
    for (int k = 0; k < phy->scenario->num_ues; k++)
      if (phy->ue[k].rnti == b->rnti)
        v = &phy->ue[k];
    const bool same_beam = !v || v->cfg->beam == u->cfg->beam;
    const double leak = same_beam ? 1.0 : pow(10, -phy->mu_isolation_db / 10);
    same_beam_ues += same_beam;
    interference += ul ? (v ? pow(10, (ul_snr(v, slot) + v->ul_f_db) / 10) : 1) * leak : b->layers * leak;
    total_layers += b->layers;
    (*mu_ues)++;
  }
  if (*mu_ues == 0)
    return snr_db;
  if (in_window_metrics(phy, slot))
    phy->result->c.mu_same_beam += same_beam_ues > 0;
  if (ul)
    return snr_db - 10 * log10(1 + interference);
  *power_share = (double)a->layers / total_layers;
  const double noise = pow(10, -snr_db / 10);
  const double sinr = (double)a->layers / (noise * total_layers + interference);
  return 10 * log10(sinr);
}

void sim_phy_init(sim_phy_t *phy,
                  const sim_scenario_t *s,
                  gNB_MAC_INST *mac,
                  const nr_cell_sched_t *cell,
                  int n_rb,
                  int slots_per_frame,
                  int harq_round_max,
                  sim_result_t *r,
                  FILE *csv)
{
  memset(phy, 0, sizeof(*phy));
  phy->scenario = s;
  phy->mac = mac;
  phy->cell = cell;
  phy->n_rb = n_rb;
  phy->slots_per_frame = slots_per_frame;
  phy->mu = __builtin_ctz(slots_per_frame / 10);
  phy->harq_round_max = harq_round_max;
  phy->mu_isolation_db = s->mu_isolation_db > 0 ? s->mu_isolation_db : SIM_DEFAULT_MU_ISOLATION_DB;
  phy->re_power_w = dbm_to_w(SIM_GNB_POWER_DBM) / (n_rb * NR_NB_SC_PER_RB);
  phy->symbol_s = 1e-3 / (NR_SYMBOLS_PER_SLOT << phy->mu);
  r->slots = s->slots;
  r->n_rb = n_rb;
  r->mu = phy->mu;
  phy->link.slope_db = 0.4;
  phy->result = r;
  phy->csv = csv;
  r->num_ues = s->num_ues;
  for (int i = 0; i < s->num_ues; i++) {
    sim_ue_t *u = &phy->ue[i];
    u->cfg = &s->ue[i];
    u->rnti = 0x1234 + i;
    sim_rng_seed(&u->rng, s->seed * 1000 + i);
    u->ul_packet = -1;
    r->ue[i].rnti = u->rnti;
  }
  if (csv)
    fprintf(csv, "slot,rnti,dir,snr,snr_eff,mcs,oracle_mcs,layers,rbs,tbs,round,ack,la_snr,la_delta,ph,la_ph,mu_ues,energy_uj\n");
}

/* Fill the oracle fields of a transmission: the MCS for its layers at its
 * SINR, and the efficiency of the best rank, up to max_layers, for the UE
 * alone at the channel SNR su_snr_db. */
static void set_oracle(const sim_phy_t *phy, sim_tx_t *tx, double su_snr_db, int max_layers)
{
  tx->oracle_mcs = sim_oracle_mcs(&phy->link, tx->table, tx->layers, tx->snr_db);
  tx->oracle_eff = -1;
  for (int l = 1; l <= max_layers; l++) {
    const int mcs = sim_oracle_mcs(&phy->link, tx->table, l, su_snr_db);
    const double p = sim_fail_probability(&phy->link, tx->table, mcs, l, su_snr_db, 0);
    const double eff = sim_mcs_efficiency(tx->table, mcs) * (1 - p) * l * tx->rbs;
    if (eff > tx->oracle_eff) {
      tx->oracle_eff = eff;
      tx->oracle_layers = l;
    }
  }
}

/* Layers the oracle may use in DL: the channel's rank, within the cell's
 * configuration. */
static int dl_max_layers(const sim_phy_t *phy, const sim_ue_t *u)
{
  const int cell = phy->scenario->cell.max_layers > 0 ? phy->scenario->cell.max_layers : 1;
  return min(cell, ue_rank(u));
}

/* Draw the decoding result of a transmission and record it. */
static bool decode(sim_phy_t *phy, sim_ue_t *u, bool ul, sim_tx_t *tx)
{
  const sim_forced_loss_t *forced = ul ? &u->cfg->ul_first_tx_loss : &u->cfg->dl_first_tx_loss;
  const double p = sim_fail_probability(&phy->link, tx->table, tx->mcs, tx->layers, tx->snr_db, tx->round);
  const bool forced_fail = tx->round == 0 && in_window(forced, tx->slot) && sim_uniform(&u->rng) < forced->p;
  tx->fail = sim_uniform(&u->rng) < p || forced_fail;
  tx->lost = tx->fail && tx->round >= phy->harq_round_max - 1;

  sim_ue_result_t *r = ue_result(phy, u);
  sim_record_tx(ul ? &r->ul : &r->dl, tx);

  if (phy->csv) {
    const NR_UE_info_t *UE = find_connected_nr_ue(&phy->mac->UE_info, u->rnti);
    const sim_la_state_t la = UE ? sim_observe_la(UE) : (sim_la_state_t){0};
    fprintf(phy->csv,
            "%d,%04x,%s,%.2f,%.2f,%d,%d,%d,%d,%u,%d,%d,%.1f,%.2f",
            tx->slot,
            u->rnti,
            ul ? "UL" : "DL",
            tx->snr_db,
            sim_effective_snr(tx->snr_db, tx->round),
            tx->mcs,
            tx->oracle_mcs,
            tx->layers,
            tx->rbs,
            tx->tbs,
            tx->round,
            !tx->fail,
            ul ? la.ul_snr : la.dl_snr,
            ul ? la.ul_delta : la.dl_delta);
    if (ul)
      fprintf(phy->csv, ",%.1f,%d", ul_headroom(u, tx->slot) - u->ul_f_db, la.ul_ph);
    else
      fprintf(phy->csv, ",,");
    fprintf(phy->csv, ",%d,%.3f\n", tx->mu_ues, tx->energy_j * 1e6);
  }
  return tx->fail;
}

/* User data and RLC SDU ends of the DRB in a DL MAC PDU (TS 38.321 6.1.2),
 * RLC UM with 12-bit SN (TS 38.322 6.2.2.3): the RLC header is 1 byte for a
 * whole SDU, 2 for a first segment, 4 for the others. */
static void dl_payload(const uint8_t *pdu, uint32_t len, uint32_t *bytes, int *ends)
{
  *bytes = 0;
  *ends = 0;
  uint32_t pos = 0;
  while (pos < len) {
    const bool f = pdu[pos] & 0x40;
    const int lcid = pdu[pos] & 0x3f;
    pos++;
    if (lcid == DL_SCH_LCID_PADDING)
      break;
    uint32_t l;
    if (lcid <= 32) {
      l = pdu[pos++];
      if (f)
        l = (l << 8) | pdu[pos++];
    } else if (lcid == DL_SCH_LCID_DRX || lcid == DL_SCH_LCID_DRX - 1) {
      l = 0; /* DRX command, long DRX command */
    } else if (lcid == DL_SCH_LCID_TA_COMMAND) {
      l = 1;
    } else if (lcid == DL_SCH_LCID_CON_RES_ID) {
      l = 6;
    } else {
      AssertFatal(false, "DL MAC CE LCID %d not parsed\n", lcid);
    }
    AssertFatal(pos + l <= len, "DL MAC PDU subPDU beyond the PDU\n");
    if (lcid == NR_MAC_TEST_DRB_LCID && l > 0) {
      const int si = pdu[pos] >> 6;
      const uint32_t hdr = si == 0 ? 1 : si == 1 ? 2 : 4;
      *bytes += l > hdr ? l - hdr : 0;
      *ends += si == 0 || si == 2;
    }
    pos += l;
  }
}

/* A new PDSCH of air slot abs_slot carries the ends of `ends` RLC SDUs:
 * those of the next DL packets, as RLC sends SDUs in order. Returns the
 * first of them. */
static int dl_sent(sim_phy_t *phy, sim_ue_t *u, int abs_slot, int ends)
{
  const int first = u->dl_packet;
  if (u->cfg->dl_traffic.kind != SIM_TRAFFIC_PERIODIC)
    return first;
  sim_packet_list_t *l = &ue_result(phy, u)->dl_packets;
  for (; ends > 0 && u->dl_packet < l->n; ends--)
    l->p[u->dl_packet++].sent = abs_slot;
  return first;
}

/* `n` packets from `first` were decoded in air slot abs_slot. */
static void packets_delivered(sim_packet_list_t *l, int first, int n, int abs_slot)
{
  for (int k = first; k >= 0 && k < first + n && k < l->n; k++)
    l->p[k].delivered = abs_slot;
}

/* REs per RB of a CSI-RS PDU: ports x density, TS 38.211 Table
 * 7.4.1.5.3-1. Zero-power CSI-RS radiates nothing. */
static double csirs_re_per_rb(const nfapi_nr_dl_tti_csi_rs_pdu_rel15_t *c)
{
  static const int ports[19] = {0, 1, 1, 2, 4, 4, 8, 8, 8, 12, 12, 16, 16, 24, 24, 24, 32, 32, 32};
  if (c->csi_type == 2)
    return 0;
  AssertFatal(c->row >= 1 && c->row <= 18, "CSI-RS row %d\n", c->row);
  const double density = c->freq_density == 3 ? 3 : c->freq_density == 2 ? 1 : 0.5;
  return ports[c->row] * density;
}

/* Count the DL REs radiated in a slot and the DCIs, and the REs available. */
static void dl_counters(sim_phy_t *phy, int abs_slot, const NR_Sched_Rsp_t *rsp)
{
  if (!in_window_metrics(phy, abs_slot))
    return;
  sim_cell_counters_t *c = &phy->result->c;
  int dl_sym, ul_sym;
  sim_observe_slot_symbols(phy->cell, abs_slot % phy->slots_per_frame, &dl_sym, &ul_sym);
  c->dl_re_avail += (uint64_t)dl_sym * phy->n_rb * NR_NB_SC_PER_RB;
  c->ul_re_avail += (uint64_t)ul_sym * phy->n_rb * NR_NB_SC_PER_RB;

  /* PDSCH REs once per RB and symbol, whatever the number of UEs on them */
  static bool used[MAX_BWP_SIZE][NR_SYMBOLS_PER_SLOT];
  memset(used, 0, sizeof(used));
  uint64_t re = 0;
  const nfapi_nr_dl_tti_request_body_t *dl = &rsp->DL_req.dl_tti_request_body;
  for (int i = 0; i < dl->nPDUs; i++) {
    const nfapi_nr_dl_tti_request_pdu_t *p = &dl->dl_tti_pdu_list[i];
    switch (p->PDUType) {
      case NFAPI_NR_DL_TTI_PDCCH_PDU_TYPE:
        for (int d = 0; d < p->pdcch_pdu.pdcch_pdu_rel15.numDlDci; d++) {
          const int al = p->pdcch_pdu.pdcch_pdu_rel15.dci_pdu[d].AggregationLevel;
          c->re_pdcch += al * 6 * NR_NB_SC_PER_RB; /* a CCE is 6 REGs of 12 REs */
          re += al * 6 * NR_NB_SC_PER_RB;
          c->cces += al;
          c->dl_dci++;
        }
        break;
      case NFAPI_NR_DL_TTI_SSB_PDU_TYPE:
        c->re_ssb += 240 * 4; /* 20 RBs over 4 symbols */
        re += 240 * 4;
        break;
      case NFAPI_NR_DL_TTI_CSI_RS_PDU_TYPE: {
        const double n = p->csi_rs_pdu.csi_rs_pdu_rel15.nr_of_rbs * csirs_re_per_rb(&p->csi_rs_pdu.csi_rs_pdu_rel15);
        c->re_csirs += lrint(n);
        re += lrint(n);
        break;
      }
      case NFAPI_NR_DL_TTI_PDSCH_PDU_TYPE: {
        const nfapi_nr_dl_tti_pdsch_pdu_rel15_t *s = &p->pdsch_pdu.pdsch_pdu_rel15;
        for (int rb = s->BWPStart + s->rbStart; rb < s->BWPStart + s->rbStart + s->rbSize && rb < MAX_BWP_SIZE; rb++)
          for (int sym = s->StartSymbolIndex; sym < s->StartSymbolIndex + s->NrOfSymbols && sym < NR_SYMBOLS_PER_SLOT; sym++) {
            if (!used[rb][sym]) {
              c->re_pdsch += NR_NB_SC_PER_RB;
              re += NR_NB_SC_PER_RB;
            }
            used[rb][sym] = true;
          }
        break;
      }
      default:
        break;
    }
  }
  for (int i = 0; i < rsp->UL_dci_req.numPdus; i++) {
    const nfapi_nr_dl_tti_pdcch_pdu_rel15_t *p = &rsp->UL_dci_req.ul_dci_pdu_list[i].pdcch_pdu.pdcch_pdu_rel15;
    for (int d = 0; d < p->numDlDci; d++) {
      const int al = p->dci_pdu[d].AggregationLevel;
      c->re_pdcch += al * 6 * NR_NB_SC_PER_RB;
      re += al * 6 * NR_NB_SC_PER_RB;
      c->cces += al;
      c->ul_dci++;
    }
  }
  c->gnb_energy_j += re * phy->re_power_w * phy->symbol_s;
}

/* Pair the PDSCHs of this slot with the DL HARQ processes the MAC started
 * waiting on. White-box: the MAC appends a process to its feedback list when
 * it schedules a PDSCH for it. */
static void dl_slot(sim_phy_t *phy, int abs_slot, const NR_Sched_Rsp_t *rsp)
{
  dl_counters(phy, abs_slot, rsp);
  const nfapi_nr_dl_tti_pdsch_pdu_rel15_t *pdsch[SIM_MAX_UES] = {0};
  const uint8_t *payload[SIM_MAX_UES] = {0};
  sim_alloc_t alloc[SIM_MAX_UES];
  int ue_alloc[SIM_MAX_UES];
  int n_alloc = 0;
  const nfapi_nr_dl_tti_request_body_t *dl = &rsp->DL_req.dl_tti_request_body;
  for (int i = 0; i < dl->nPDUs; i++) {
    if (dl->dl_tti_pdu_list[i].PDUType != NFAPI_NR_DL_TTI_PDSCH_PDU_TYPE)
      continue;
    const nfapi_nr_dl_tti_pdsch_pdu_rel15_t *p = &dl->dl_tti_pdu_list[i].pdsch_pdu.pdsch_pdu_rel15;
    bool tx_data_ok = false;
    const uint8_t *data = NULL;
    for (int t = 0; t < rsp->TX_req.Number_of_PDUs; t++)
      if (rsp->TX_req.pdu_list[t].PDU_index == p->pduIndex) {
        tx_data_ok = rsp->TX_req.pdu_list[t].TLVs[0].length == p->TBSize[0];
        data = (const uint8_t *)rsp->TX_req.pdu_list[t].TLVs[0].value.ptr;
      }
    phy->err.tx_data_mismatch += !tx_data_ok;
    sim_ue_t *u = find_ue(phy, p->rnti);
    if (!u)
      continue;
    const int idx = u - phy->ue;
    if (pdsch[idx]) {
      phy->err.pdsch_harq_mismatch++; /* one TB per UE and slot */
      continue;
    }
    pdsch[idx] = p;
    payload[idx] = tx_data_ok ? data : NULL;
    ue_alloc[idx] = n_alloc;
    alloc[n_alloc++] = (sim_alloc_t){.rnti = p->rnti,
                                     .rb0 = p->BWPStart + p->rbStart,
                                     .nrb = p->rbSize,
                                     .sym0 = p->StartSymbolIndex,
                                     .nsym = p->NrOfSymbols,
                                     .layers = p->nrOfLayers};
  }

  for (int i = 0; i < phy->scenario->num_ues; i++) {
    sim_ue_t *u = &phy->ue[i];
    const NR_UE_info_t *UE = find_connected_nr_ue(&phy->mac->UE_info, u->rnti);
    if (!UE)
      continue;
    sim_dl_harq_view_t view[NR_MAX_HARQ_PROCESSES];
    const int n = sim_observe_dl_feedback(UE, view, NR_MAX_HARQ_PROCESSES);
    bool paired = false;
    for (int k = 0; k < n; k++) {
      sim_dl_harq_t *h = &u->dl[view[k].pid];
      /* the MAC keeps a process in the list until it handles the feedback,
       * which can be after the PUCCH was decoded here */
      if (h->paired && h->feedback_frame == view[k].feedback_frame && h->feedback_slot == view[k].feedback_slot)
        continue; /* sent earlier */
      const nfapi_nr_dl_tti_pdsch_pdu_rel15_t *p = pdsch[i];
      if (!p || paired) {
        phy->err.pdsch_harq_mismatch++;
        continue;
      }
      phy->err.dl_feedback_lost += h->waiting;
      phy->err.pdsch_sched_mismatch += p->mcsIndex[0] != view[k].mcs || p->nrOfLayers != view[k].layers;
      paired = true;
      /* a retransmission carries the MAC PDU of the first transmission */
      uint32_t bytes = h->tx.payload_bytes;
      int ends = h->sdu_ends;
      int first_packet = h->first_packet;
      if (view[k].round == 0) {
        bytes = 0;
        ends = 0;
        if (payload[i])
          dl_payload(payload[i], p->TBSize[0], &bytes, &ends);
        first_packet = dl_sent(phy, u, abs_slot, ends);
      }
      const double snr = dl_snr(u, abs_slot);
      int mu_ues;
      double power_share;
      double sinr = mu_sinr_db(phy, abs_slot, false, u, snr, &alloc[ue_alloc[i]], alloc, n_alloc, &mu_ues, &power_share);
      if (p->nrOfLayers > ue_rank(u))
        sinr -= SIM_RANK_MISMATCH_DB;
      *h = (sim_dl_harq_t){
          .paired = true,
          .waiting = true,
          .feedback_frame = view[k].feedback_frame,
          .feedback_slot = view[k].feedback_slot,
          .sdu_ends = ends,
          .first_packet = first_packet,
          .tx =
              {
                  .slot = abs_slot,
                  .round = view[k].round,
                  .mcs = p->mcsIndex[0],
                  .table = p->mcsTable[0],
                  .layers = p->nrOfLayers,
                  .rbs = p->rbSize,
                  .symbols = p->NrOfSymbols,
                  .tbs = p->TBSize[0],
                  .payload_bytes = bytes,
                  .snr_db = sinr,
                  .mu_ues = mu_ues,
                  .energy_j = (double)p->rbSize * NR_NB_SC_PER_RB * p->NrOfSymbols * phy->re_power_w * phy->symbol_s * power_share,
              },
      };
      set_oracle(phy, &h->tx, snr, dl_max_layers(phy, u));
      if (in_window_metrics(phy, abs_slot))
        phy->result->c.pdsch_mu += mu_ues > 0;
    }
    phy->err.pdsch_harq_mismatch += pdsch[i] && !paired;
  }
}

/* Decode the PDSCHs whose HARQ-ACK is due in frame.slot, in the order the
 * MAC expects the bits. Returns how many were found, at most `max`. */
static int dl_harq_feedback(sim_phy_t *phy, sim_ue_t *u, const NR_UE_info_t *UE, int frame, int slot, bool *fail, int max)
{
  sim_dl_harq_view_t view[NR_MAX_HARQ_PROCESSES];
  const int n = sim_observe_dl_feedback(UE, view, NR_MAX_HARQ_PROCESSES);
  int found = 0;
  for (int k = 0; k < n && found < max; k++) {
    sim_dl_harq_t *h = &u->dl[view[k].pid];
    if (!h->waiting || view[k].feedback_frame != frame || view[k].feedback_slot != slot)
      continue;
    if (h->feedback_frame != frame || h->feedback_slot != slot)
      continue;
    h->waiting = false;
    fail[found] = decode(phy, u, false, &h->tx);
    if (!fail[found] && u->cfg->dl_traffic.kind == SIM_TRAFFIC_PERIODIC)
      packets_delivered(&ue_result(phy, u)->dl_packets, h->first_packet, h->sdu_ends, h->tx.slot);
    found++;
  }
  return found;
}

/* Write `len` bits of `value` MSB first from bit `pos` of a UCI payload whose
 * bits are numbered LSB first per byte: the inverse of the MAC's
 * pickandreverse_bits(). */
static void put_bits(uint8_t *payload, int pos, int len, uint32_t value)
{
  for (int i = 0; i < len; i++) {
    const int bit = (value >> (len - 1 - i)) & 1;
    payload[(pos + i) / 8] |= bit << ((pos + i) % 8);
  }
}

/* Rank and CQI a UE reports: of the ranks the report allows, up to the
 * channel's rank, the one with the highest throughput (layers x CQI
 * efficiency), the lowest of equal ones; the lowest allowed rank if none is
 * within the channel's. Returns the rank. */
static int select_rank(const sim_phy_t *phy, const sim_ue_t *u, const sim_csi_report_view_t *v, double snr_db, int *cqi)
{
  int best = 1;
  double best_eff = -1;
  *cqi = 0;
  for (int r = 1; r <= 8; r++) {
    if (!(v->ri_restriction & (1 << (r - 1))))
      continue;
    if (r > ue_rank(u) && best_eff >= 0)
      break;
    const int c = sim_cqi(&phy->link, v->cqi_table, r, snr_db);
    const double eff = r * sim_cqi_efficiency(v->cqi_table, c);
    if (eff > best_eff) {
      best = r;
      best_eff = eff;
      *cqi = c;
    }
  }
  return best;
}

/* CSI part 1 of the reports due in abs_slot, TS 38.212 6.3.1.1.2. Returns
 * its length in bits, and the number of reports in *reports. */
static int csi_payload(sim_phy_t *phy, sim_ue_t *u, const NR_UE_info_t *UE, int abs_slot, uint8_t *payload, int *reports)
{
  const int frame = (abs_slot / phy->slots_per_frame) % 1024;
  const int slot = abs_slot % phy->slots_per_frame;
  sim_csi_report_view_t rep[8];
  const int n = sim_observe_csi_reports(UE, frame, slot, phy->slots_per_frame, rep, 8);
  *reports = n;
  const int rsrp_dbm = u->cfg->rsrp_dbm ? u->cfg->rsrp_dbm : SIM_DEFAULT_RSRP_DBM;
  /* TS 38.133 Table 10.1.6.1-1: index 16 is -140 dBm, 113 is -44 dBm */
  const int rsrp_index = max(16, min(113, rsrp_dbm + 156));
  int pos = 0;
  for (int r = 0; r < n; r++) {
    const sim_csi_report_view_t *v = &rep[r];
    switch (v->kind) {
      case SIM_CSI_SSB_RSRP:
      case SIM_CSI_CRI_RSRP:
        for (int k = 0; k < v->nb_ssbri_cri; k++) {
          put_bits(payload, pos, v->cri_ssbri_bitlen, 0);
          pos += v->cri_ssbri_bitlen;
        }
        put_bits(payload, pos, v->rsrp_bitlen, rsrp_index);
        pos += v->rsrp_bitlen;
        for (int k = 1; k < v->nb_ssbri_cri; k++)
          pos += v->diff_rsrp_bitlen; /* differential RSRP 0: same as the strongest */
        break;
      case SIM_CSI_CQI: {
        /* CRI, RI, LI, zero padding, PMI, CQI; CRI and LI 0, the PMI is the
         * UE's beam */
        int cqi;
        const int r = select_rank(phy, u, v, dl_snr(u, abs_slot), &cqi);
        int ri_index = 0;
        for (int k = 1; k < r; k++)
          ri_index += (v->ri_restriction >> (k - 1)) & 1;
        const int li = v->li_bitlen[r - 1];
        const int x1 = v->pmi_x1_bitlen[r - 1];
        const int x2 = v->pmi_x2_bitlen[r - 1];
        const int cqi_bits = v->cqi_bitlen[r - 1];
        AssertFatal(cqi_bits == 4, "UE %04x: %d CQI bits, only wideband CQI of one TB modelled\n", u->rnti, cqi_bits);
        const int start = pos;
        pos += v->cri_bitlen;
        put_bits(payload, pos, v->ri_bitlen, ri_index);
        pos += v->ri_bitlen + li;
        pos += v->bitlen - (v->cri_bitlen + v->ri_bitlen + li + x1 + x2 + cqi_bits);
        const uint32_t pmi = u->cfg->beam;
        put_bits(payload, pos, x1, x2 < 32 ? (pmi >> x2) & ((1u << x1) - 1) : 0);
        pos += x1;
        put_bits(payload, pos, x2, pmi & ((1u << x2) - 1));
        pos += x2;
        put_bits(payload, pos, 4, cqi);
        pos += 4;
        AssertFatal(pos - start == v->bitlen, "CSI report length\n");
        break;
      }
      case SIM_CSI_OTHER:
        AssertFatal(false, "UE %04x: CSI report type not modelled\n", u->rnti);
    }
  }
  return pos;
}

static void pucch(sim_phy_t *phy, int abs_slot, const nfapi_nr_pucch_pdu_t *pdu, sim_ul_ind_t *ind)
{
  sim_ue_t *u = find_ue(phy, pdu->rnti);
  const NR_UE_info_t *UE = find_connected_nr_ue(&phy->mac->UE_info, pdu->rnti);
  if (!u || !UE)
    return;
  const int frame = (abs_slot / phy->slots_per_frame) % 1024;
  const int slot = abs_slot % phy->slots_per_frame;
  const int bits = pdu->bit_len_harq;
  bool fail[NR_MAX_HARQ_PROCESSES] = {0};
  AssertFatal(bits <= NR_MAX_HARQ_PROCESSES, "%d HARQ bits\n", bits);
  const int found = dl_harq_feedback(phy, u, UE, frame, slot, fail, bits);
  phy->err.harq_bits_mismatch += found != bits;
  for (int i = found; i < bits; i++)
    fail[i] = true; /* NACK for a bit without PDSCH */
  const bool sr = pdu->sr_flag && u->sr_pending;
  ue_result(phy, u)->sr_sent += sr;
  sim_ue_counters_t *c = &ue_result(phy, u)->c;
  const bool count = in_window_metrics(phy, abs_slot);
  if (count) {
    c->pucch++;
    c->sr += sr;
    c->pucch_energy_j += dbm_to_w(ue_power_dbm(phy, u, abs_slot, pdu->prb_size, 0)) * pdu->nr_of_symbols * phy->symbol_s;
  }
  const uint8_t ul_cqi = ul_cqi_from_snr(ul_snr(u, abs_slot));

  AssertFatal(ind->n_uci < SIM_MAX_IND_PDUS, "too many UCIs\n");
  nfapi_nr_uci_t *uci = &ind->uci[ind->n_uci++];
  memset(uci, 0, sizeof(*uci));
  if (pdu->format_type < 2) {
    /* as nr_decode_pucch0() fills it */
    uci->pdu_type = NFAPI_NR_UCI_FORMAT_0_1_PDU_TYPE;
    uci->pdu_size = sizeof(uci->pucch_pdu_format_0_1);
    nfapi_nr_uci_pucch_pdu_format_0_1_t *o = &uci->pucch_pdu_format_0_1;
    o->pduBitmap = pdu->sr_flag | ((bits > 0) << 1);
    o->handle = pdu->handle;
    o->rnti = pdu->rnti;
    o->pucch_format = pdu->format_type;
    o->ul_cqi = ul_cqi;
    o->timing_advance = SIM_TA_INVALID;
    o->rssi = SIM_RSSI;
    o->sr.sr_indication = sr;
    o->sr.sr_confidence_level = 0;
    if (bits > 0) {
      o->harq.num_harq = bits;
      o->harq.harq_confidence_level = 0;
      for (int i = 0; i < bits; i++)
        o->harq.harq_list[i].harq_value = fail[i]; /* 0 = ACK */
    }
  } else {
    /* as nr_decode_pucch2_234() fills it */
    uci->pdu_type = NFAPI_NR_UCI_FORMAT_2_3_4_PDU_TYPE;
    uci->pdu_size = sizeof(uci->pucch_pdu_format_2_3_4);
    nfapi_nr_uci_pucch_pdu_format_2_3_4_t *o = &uci->pucch_pdu_format_2_3_4;
    o->handle = pdu->handle;
    o->rnti = pdu->rnti;
    o->pucch_format = pdu->format_type - 2;
    o->ul_cqi = ul_cqi;
    o->timing_advance = SIM_TA_INVALID;
    o->rssi = SIM_RSSI;
    if (bits > 0) {
      o->pduBitmap |= 2;
      o->harq.harq_bit_len = bits;
      o->harq.harq_crc = 0;
      for (int i = 0; i < bits; i++) {
        const int rev = bits - 1 - i; /* the MAC reads bit i at bits-1-i, 1 = ACK */
        o->harq.harq_payload[rev / 8] |= !fail[i] << (rev % 8);
      }
    }
    if (pdu->sr_flag) {
      o->pduBitmap |= 1;
      o->sr.sr_bit_len = 1;
      o->sr.sr_payload[0] = sr;
    }
    if (pdu->bit_len_csi_part1 > 0) {
      o->pduBitmap |= 4;
      o->csi_part1.csi_part1_bit_len = pdu->bit_len_csi_part1;
      o->csi_part1.csi_part1_crc = 0;
      int reports;
      const int len = csi_payload(phy, u, UE, abs_slot, o->csi_part1.csi_part1_payload, &reports);
      phy->err.csi_bits_mismatch += len != pdu->bit_len_csi_part1;
      if (count)
        c->csi_reports += reports;
    }
    AssertFatal(pdu->bit_len_csi_part2 == 0, "CSI part 2 not modelled\n");
  }
}

/* Short BSR index for a buffer size, TS 38.321 Table 6.1.3.1-1. */
static int short_bsr_index(uint32_t bytes)
{
  for (int i = 0; i < NR_SHORT_BSR_TABLE_SIZE; i++)
    if (get_short_bsr_value(i) >= bytes)
      return i;
  return NR_SHORT_BSR_TABLE_SIZE - 1;
}

/* TS 38.133 Table 10.1.17.1-1: power headroom level of PH dB */
static int ph_index(double ph)
{
  if (ph < -32)
    return 0;
  if (ph < 22)
    return (int)floor(ph) + 33;
  return min(63, 55 + (int)floor((ph - 22) / 2));
}

/* Remove `bytes` sent in air slot abs_slot from the UL buffer. */
static void drain_ul_buffer(sim_phy_t *phy, sim_ue_t *u, int abs_slot, uint32_t bytes, sim_ul_harq_t *h)
{
  bytes = min(bytes, u->ul_buffer);
  u->ul_buffer -= bytes;
  if (u->cfg->ul_traffic.kind != SIM_TRAFFIC_PERIODIC)
    return;
  sim_packet_list_t *l = &ue_result(phy, u)->ul_packets;
  while (bytes > 0 && u->ul_packet >= 0) {
    const uint32_t n = min(bytes, u->ul_packet_left);
    bytes -= n;
    u->ul_packet_left -= n;
    if (u->ul_packet_left == 0) {
      if (h->packets++ == 0)
        h->first_packet = u->ul_packet;
      l->p[u->ul_packet].sent = abs_slot;
      u->ul_packet = u->ul_packet + 1 < l->n ? u->ul_packet + 1 : -1;
      u->ul_packet_left = u->ul_packet >= 0 ? u->cfg->ul_traffic.bytes : 0;
    }
  }
}

/* User data that fits in `room` bytes of a MAC PDU: the UL buffer is a queue
 * of RLC SDUs (the UE's packets, or SIM_SDU_BYTES with a full buffer), each
 * whole SDU or segment an RLC UMD PDU with a 12-bit SN (TS 38.322 6.2.2.3:
 * 1 byte header, 2 for a first segment, 4 with an SO) in a MAC subPDU with an
 * 8 or 16-bit L (TS 38.321 6.1.2). */
static uint32_t ul_user_data(sim_ue_t *u, uint32_t room)
{
  const uint32_t sdu = u->cfg->ul_traffic.kind == SIM_TRAFFIC_PERIODIC ? u->cfg->ul_traffic.bytes : SIM_SDU_BYTES;
  uint32_t data = 0;
  uint32_t buffer = u->ul_buffer;
  uint32_t sdu_left = u->ul_sdu_left;
  while (buffer > 0) {
    if (sdu_left == 0)
      sdu_left = sdu;
    const uint32_t left = min(sdu_left, buffer);
    const bool first = sdu_left == sdu;
    const uint32_t mac = room > 257 ? 3 : 2;
    uint32_t n;
    if (mac + (first ? 1 : 4) + left <= room) {
      n = left;
      room -= mac + (first ? 1 : 4) + n;
    } else {
      const uint32_t hdr = mac + (first ? 2 : 4);
      if (room <= hdr)
        break;
      n = room - hdr;
      room = 0;
    }
    data += n;
    buffer -= n;
    sdu_left -= n;
  }
  u->ul_sdu_left = sdu_left;
  return data;
}

/* Build the MAC CEs of a new UL MAC PDU of `size` bytes in air slot abs_slot:
 * a PHR when due, then the data, then a padding BSR (TS 38.321 5.4.5) of the
 * buffer left. The data is padding in the PDU: it does not reach RLC. */
static void
build_ul_pdu(sim_phy_t *phy, sim_ue_t *u, const NR_UE_info_t *UE, int abs_slot, uint32_t size, double ph, sim_ul_harq_t *h)
{
  const int phr_period = sim_observe_phr_period(UE, phy->slots_per_frame);
  uint32_t ce = 0;
  h->has_phr = phr_period > 0 && abs_slot >= u->phr_due && size >= 3;
  if (h->has_phr) {
    h->phr = (NR_SINGLE_ENTRY_PHR_MAC_CE){.PH = ph_index(ph), .PCMAX = SIM_PCMAX_DBM + 29};
    u->phr_due = abs_slot + phr_period;
    ce += 3;
  }
  const uint32_t bsr_size = 2;
  const uint32_t data = ul_user_data(u, size > ce + bsr_size ? size - ce - bsr_size : 0);
  h->data_bytes = data;
  h->packets = 0;
  if (h->has_phr && in_window_metrics(phy, abs_slot))
    ue_result(phy, u)->c.phr++;
  drain_ul_buffer(phy, u, abs_slot, data, h);
  h->bsr_index = size >= ce + bsr_size ? short_bsr_index(u->ul_buffer) : -1;
  /* TS 38.321 5.4.4: a MAC PDU with a BSR, or with all the data, cancels a
   * pending SR */
  if (h->bsr_index >= 0 || u->ul_buffer == 0)
    u->sr_pending = false;
}

static uint8_t *ul_mac_pdu(const sim_ul_harq_t *h, uint32_t size)
{
  uint8_t *pdu = calloc_or_fail(size, 1);
  uint32_t pos = 0;
  if (h->has_phr) {
    pdu[pos++] = UL_SCH_LCID_SINGLE_ENTRY_PHR;
    memcpy(&pdu[pos], &h->phr, sizeof(h->phr));
    pos += sizeof(h->phr);
  }
  if (h->bsr_index >= 0) {
    pdu[pos++] = UL_SCH_LCID_S_BSR;
    const NR_BSR_SHORT bsr = {.LcgID = 0, .Buffer_size = h->bsr_index};
    memcpy(&pdu[pos++], &bsr, 1);
  }
  if (pos < size)
    pdu[pos] = UL_SCH_LCID_PADDING; /* the rest is padding */
  return pdu;
}

static void pusch(sim_phy_t *phy,
                  int abs_slot,
                  const nfapi_nr_pusch_pdu_t *pdu,
                  const sim_alloc_t *alloc,
                  const sim_alloc_t *all,
                  int n_all,
                  sim_ul_ind_t *ind)
{
  sim_ue_t *u = find_ue(phy, pdu->rnti);
  const NR_UE_info_t *UE = find_connected_nr_ue(&phy->mac->UE_info, pdu->rnti);
  if (!u || !UE)
    return;
  AssertFatal(!(pdu->pdu_bit_map & PUSCH_PDU_BITMAP_PUSCH_UCI), "UCI on PUSCH not modelled\n");
  const int pid = pdu->pusch_data.harq_process_id;
  sim_ul_harq_t *h = &u->ul[pid];
  /* FAPI new_data_indicator: 1 for a new transmission, not the DCI's NDI */
  h->round = pdu->pusch_data.new_data_indicator ? 0 : h->round + 1;

  /* TS 38.213 7.1.1: accumulate the TPC command of the DCI, but not a
   * positive one while at maximum power. The power over the PUSCH's RBs is
   * capped at the headroom. */
  const double headroom = ul_headroom(u, abs_slot);
  const double rb_db = 10 * log10(pdu->rb_size << phy->mu);
  const int tpc_db = sim_observe_ul_tpc_db(UE, pid);
  if (tpc_db <= 0 || rb_db + u->ul_f_db < headroom)
    u->ul_f_db += tpc_db;
  const double lack = max(0.0, rb_db + u->ul_f_db - headroom);

  if (h->round == 0)
    build_ul_pdu(phy, u, UE, abs_slot, pdu->pusch_data.tb_size, headroom - u->ul_f_db - rb_db, h);

  const double snr = ul_snr(u, abs_slot) + u->ul_f_db - lack;
  int mu_ues;
  double power_share; /* DL only */
  sim_tx_t tx = {
      .slot = abs_slot,
      .round = h->round,
      .mcs = pdu->mcs_index,
      .table = pdu->mcs_table,
      .layers = pdu->nrOfLayers,
      .rbs = pdu->rb_size,
      .symbols = pdu->nr_of_symbols,
      .tbs = pdu->pusch_data.tb_size,
      .payload_bytes = h->data_bytes,
      .snr_db = mu_sinr_db(phy, abs_slot, true, u, snr, alloc, all, n_all, &mu_ues, &power_share),
      .mu_ues = mu_ues,
      .power_lack_db = lack,
      .energy_j = dbm_to_w(ue_power_dbm(phy, u, abs_slot, pdu->rb_size, u->ul_f_db)) * pdu->nr_of_symbols * phy->symbol_s,
  };
  set_oracle(phy, &tx, snr, pdu->nrOfLayers);
  if (in_window_metrics(phy, abs_slot)) {
    phy->result->c.re_pusch += (uint64_t)pdu->rb_size * NR_NB_SC_PER_RB * pdu->nr_of_symbols;
    phy->result->c.pusch_mu += mu_ues > 0;
  }
  const bool fail = decode(phy, u, true, &tx);
  if (!fail)
    packets_delivered(&ue_result(phy, u)->ul_packets, h->first_packet, h->packets, abs_slot);

  /* as nr_fill_indication() fills them */
  AssertFatal(ind->n_crc < SIM_MAX_IND_PDUS && ind->n_rx < SIM_MAX_IND_PDUS, "too many PUSCHs\n");
  const uint8_t ul_cqi = ul_cqi_from_snr(tx.snr_db);
  ind->crc[ind->n_crc++] = (nfapi_nr_crc_t){
      .handle = pdu->handle,
      .rnti = pdu->rnti,
      .harq_id = pid,
      .tb_crc_status = fail,
      .num_cb = pdu->pusch_data.num_cb,
      .ul_cqi = ul_cqi,
      .timing_advance = SIM_TA_NO_CHANGE,
      .rssi = SIM_RSSI,
  };
  ind->rx[ind->n_rx++] = (nfapi_nr_rx_data_pdu_t){
      .handle = pdu->handle,
      .rnti = pdu->rnti,
      .harq_id = pid,
      .pdu_length = fail ? 0 : pdu->pusch_data.tb_size,
      .ul_cqi = ul_cqi,
      .timing_advance = SIM_TA_NO_CHANGE,
      .rssi = SIM_RSSI,
      .pdu = fail ? NULL : ul_mac_pdu(h, pdu->pusch_data.tb_size),
  };
}

void sim_phy_slot(sim_phy_t *phy, int abs_slot, const NR_Sched_Rsp_t *rsp, sim_ul_ind_t *ind)
{
  dl_slot(phy, abs_slot, rsp);

  memset(ind, 0, sizeof(*ind));
  ind->frame = (abs_slot / phy->slots_per_frame) % 1024;
  ind->slot = abs_slot % phy->slots_per_frame;
  sim_alloc_t alloc[SIM_MAX_IND_PDUS];
  int n_alloc = 0;
  for (int i = 0; i < rsp->UL_tti_req.n_pdus; i++) {
    const nfapi_nr_ul_tti_request_number_of_pdus_t *p = &rsp->UL_tti_req.pdus_list[i];
    if (p->pdu_type != NFAPI_NR_UL_CONFIG_PUSCH_PDU_TYPE)
      continue;
    AssertFatal(n_alloc < SIM_MAX_IND_PDUS, "too many PUSCHs\n");
    const nfapi_nr_pusch_pdu_t *s = &p->pusch_pdu;
    alloc[n_alloc++] = (sim_alloc_t){.rnti = s->rnti,
                                     .rb0 = s->bwp_start + s->rb_start,
                                     .nrb = s->rb_size,
                                     .sym0 = s->start_symbol_index,
                                     .nsym = s->nr_of_symbols,
                                     .layers = s->nrOfLayers};
  }
  int k = 0;
  for (int i = 0; i < rsp->UL_tti_req.n_pdus; i++) {
    const nfapi_nr_ul_tti_request_number_of_pdus_t *p = &rsp->UL_tti_req.pdus_list[i];
    if (p->pdu_type == NFAPI_NR_UL_CONFIG_PUCCH_PDU_TYPE) {
      pucch(phy, abs_slot, &p->pucch_pdu, ind);
    } else if (p->pdu_type == NFAPI_NR_UL_CONFIG_PUSCH_PDU_TYPE) {
      pusch(phy, abs_slot, &p->pusch_pdu, &alloc[k], alloc, n_alloc, ind);
      k++;
    }
  }
}

void sim_phy_free_ind(sim_ul_ind_t *ind)
{
  for (int i = 0; i < ind->n_rx; i++)
    free(ind->rx[i].pdu);
  ind->n_rx = 0;
}

/* New UL data in the buffer of UE u. TS 38.321 5.4.5: data arriving in an
 * empty buffer triggers a regular BSR, which triggers an SR while the UE has
 * no PUSCH to send it on. */
static void ul_data(sim_ue_t *u, uint32_t bytes)
{
  if (u->ul_buffer == 0)
    u->sr_pending = true;
  u->ul_buffer += bytes;
}

void sim_phy_traffic(sim_phy_t *phy, int abs_slot)
{
  const bool count = in_window_metrics(phy, abs_slot);
  for (int i = 0; i < phy->scenario->num_ues; i++) {
    sim_ue_t *u = &phy->ue[i];
    sim_ue_result_t *r = ue_result(phy, u);
    const sim_traffic_t *dl = &u->cfg->dl_traffic;
    if (dl->kind == SIM_TRAFFIC_FULL_BUFFER) {
      for (int queued = nr_rlc_tx_list_occupancy(u->rnti, NR_MAC_TEST_DRB_LCID); queued < SIM_FULL_BUFFER_BYTES;
           queued += SIM_SDU_BYTES) {
        nr_mac_test_dl_data_req(u->rnti, SIM_SDU_BYTES);
        r->c.dl_offered_bytes += count ? SIM_SDU_BYTES : 0;
      }
    } else if (dl->kind == SIM_TRAFFIC_PERIODIC && abs_slot % dl->period == 0) {
      nr_mac_test_dl_data_req(u->rnti, dl->bytes);
      r->c.dl_offered_bytes += count ? dl->bytes : 0;
      sim_record_packet(&r->dl_packets, abs_slot);
    }

    const sim_traffic_t *ul = &u->cfg->ul_traffic;
    if (ul->kind == SIM_TRAFFIC_FULL_BUFFER && u->ul_buffer < SIM_FULL_BUFFER_BYTES) {
      r->c.ul_offered_bytes += count ? SIM_FULL_BUFFER_BYTES - u->ul_buffer : 0;
      ul_data(u, SIM_FULL_BUFFER_BYTES - u->ul_buffer);
    } else if (ul->kind == SIM_TRAFFIC_PERIODIC && abs_slot % ul->period == 0) {
      const int k = sim_record_packet(&r->ul_packets, abs_slot);
      if (u->ul_packet < 0) {
        u->ul_packet = k;
        u->ul_packet_left = ul->bytes;
      }
      r->c.ul_offered_bytes += count ? ul->bytes : 0;
      ul_data(u, ul->bytes);
    }
  }
}
