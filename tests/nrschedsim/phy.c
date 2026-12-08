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
#define SIM_DEFAULT_HEADROOM_DB 40.0
/* Pcmax reported in PHRs, dBm */
#define SIM_PCMAX_DBM 23
#define SIM_SDU_BYTES 1500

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

void sim_phy_init(sim_phy_t *phy,
                  const sim_scenario_t *s,
                  gNB_MAC_INST *mac,
                  int slots_per_frame,
                  int harq_round_max,
                  sim_result_t *r,
                  FILE *csv)
{
  memset(phy, 0, sizeof(*phy));
  phy->scenario = s;
  phy->mac = mac;
  phy->slots_per_frame = slots_per_frame;
  phy->mu = __builtin_ctz(slots_per_frame / 10);
  phy->harq_round_max = harq_round_max;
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
    fprintf(csv, "slot,rnti,dir,snr,snr_eff,mcs,oracle_mcs,layers,rbs,tbs,round,ack,la_snr,la_delta,ph,la_ph\n");
}

/* Fill the oracle fields of a transmission. */
static void set_oracle(const sim_phy_t *phy, sim_tx_t *tx)
{
  tx->oracle_mcs = sim_oracle_mcs(&phy->link, tx->table, tx->layers, tx->snr_db);
  const double p = sim_fail_probability(&phy->link, tx->table, tx->oracle_mcs, tx->layers, tx->snr_db, 0);
  tx->oracle_eff = sim_mcs_efficiency(tx->table, tx->oracle_mcs) * (1 - p) * tx->layers * tx->rbs;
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
      fprintf(phy->csv, ",%.1f,%d\n", ul_headroom(u, tx->slot) - u->ul_f_db, la.ul_ph);
    else
      fprintf(phy->csv, ",,\n");
  }
  return tx->fail;
}

/* Pair the PDSCHs of this slot with the DL HARQ processes the MAC started
 * waiting on. White-box: the MAC appends a process to its feedback list when
 * it schedules a PDSCH for it. */
static void dl_slot(sim_phy_t *phy, int abs_slot, const NR_Sched_Rsp_t *rsp)
{
  const nfapi_nr_dl_tti_pdsch_pdu_rel15_t *pdsch[SIM_MAX_UES] = {0};
  const nfapi_nr_dl_tti_request_body_t *dl = &rsp->DL_req.dl_tti_request_body;
  for (int i = 0; i < dl->nPDUs; i++) {
    if (dl->dl_tti_pdu_list[i].PDUType != NFAPI_NR_DL_TTI_PDSCH_PDU_TYPE)
      continue;
    const nfapi_nr_dl_tti_pdsch_pdu_rel15_t *p = &dl->dl_tti_pdu_list[i].pdsch_pdu.pdsch_pdu_rel15;
    bool tx_data_ok = false;
    for (int t = 0; t < rsp->TX_req.Number_of_PDUs; t++)
      if (rsp->TX_req.pdu_list[t].PDU_index == p->pduIndex)
        tx_data_ok = rsp->TX_req.pdu_list[t].TLVs[0].length == p->TBSize[0];
    phy->err.tx_data_mismatch += !tx_data_ok;
    sim_ue_t *u = find_ue(phy, p->rnti);
    if (!u)
      continue;
    const int idx = u - phy->ue;
    phy->err.pdsch_harq_mismatch += pdsch[idx] != NULL; /* one TB per UE and slot */
    pdsch[idx] = p;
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
      *h = (sim_dl_harq_t){
          .paired = true,
          .waiting = true,
          .feedback_frame = view[k].feedback_frame,
          .feedback_slot = view[k].feedback_slot,
          .tx =
              {
                  .slot = abs_slot,
                  .round = view[k].round,
                  .mcs = p->mcsIndex[0],
                  .table = p->mcsTable[0],
                  .layers = p->nrOfLayers,
                  .rbs = p->rbSize,
                  .tbs = p->TBSize[0],
                  .snr_db = dl_snr(u, abs_slot),
              },
      };
      set_oracle(phy, &h->tx);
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
    fail[found++] = decode(phy, u, false, &h->tx);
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

/* CSI part 1 of the reports due in abs_slot, TS 38.212 6.3.1.1.2. Returns
 * its length in bits. */
static int csi_payload(sim_phy_t *phy, sim_ue_t *u, const NR_UE_info_t *UE, int abs_slot, uint8_t *payload)
{
  const int frame = (abs_slot / phy->slots_per_frame) % 1024;
  const int slot = abs_slot % phy->slots_per_frame;
  sim_csi_report_view_t rep[8];
  const int n = sim_observe_csi_reports(UE, frame, slot, phy->slots_per_frame, rep, 8);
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
        /* rank 1, CRI, LI and PMI 0: CRI, RI, LI, zero padding, PMI, CQI */
        const int start = pos;
        pos += v->cri_bitlen + v->ri_bitlen + v->li_bitlen;
        pos += v->bitlen - (v->cri_bitlen + v->ri_bitlen + v->li_bitlen + v->pmi_bitlen + v->cqi_bitlen);
        pos += v->pmi_bitlen;
        AssertFatal(v->cqi_bitlen == 4, "UE %04x: %d CQI bits, only wideband CQI of one TB modelled\n", u->rnti, v->cqi_bitlen);
        put_bits(payload, pos, 4, sim_cqi(&phy->link, v->cqi_table, 1, dl_snr(u, abs_slot)));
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
      const int len = csi_payload(phy, u, UE, abs_slot, o->csi_part1.csi_part1_payload);
      phy->err.csi_bits_mismatch += len != pdu->bit_len_csi_part1;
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
static void drain_ul_buffer(sim_phy_t *phy, sim_ue_t *u, int abs_slot, uint32_t bytes)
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
      l->p[u->ul_packet].sent = abs_slot;
      u->ul_packet = u->ul_packet + 1 < l->n ? u->ul_packet + 1 : -1;
      u->ul_packet_left = u->ul_packet >= 0 ? u->cfg->ul_traffic.bytes : 0;
    }
  }
}

/* Build the MAC CEs of a new UL MAC PDU of `size` bytes in air slot abs_slot:
 * a PHR when due, then the data, then a padding BSR (TS 38.321 5.4.5) of the
 * buffer left. The data is padding too: it does not reach RLC. */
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
  const uint32_t data = size > ce + bsr_size ? size - ce - bsr_size : 0;
  drain_ul_buffer(phy, u, abs_slot, data);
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

static void pusch(sim_phy_t *phy, int abs_slot, const nfapi_nr_pusch_pdu_t *pdu, sim_ul_ind_t *ind)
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

  sim_tx_t tx = {
      .slot = abs_slot,
      .round = h->round,
      .mcs = pdu->mcs_index,
      .table = pdu->mcs_table,
      .layers = pdu->nrOfLayers,
      .rbs = pdu->rb_size,
      .tbs = pdu->pusch_data.tb_size,
      .snr_db = ul_snr(u, abs_slot) + u->ul_f_db - lack,
      .power_lack_db = lack,
  };
  set_oracle(phy, &tx);
  const bool fail = decode(phy, u, true, &tx);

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
  for (int i = 0; i < rsp->UL_tti_req.n_pdus; i++) {
    const nfapi_nr_ul_tti_request_number_of_pdus_t *p = &rsp->UL_tti_req.pdus_list[i];
    if (p->pdu_type == NFAPI_NR_UL_CONFIG_PUCCH_PDU_TYPE)
      pucch(phy, abs_slot, &p->pucch_pdu, ind);
    else if (p->pdu_type == NFAPI_NR_UL_CONFIG_PUSCH_PDU_TYPE)
      pusch(phy, abs_slot, &p->pusch_pdu, ind);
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
  for (int i = 0; i < phy->scenario->num_ues; i++) {
    sim_ue_t *u = &phy->ue[i];
    const sim_traffic_t *dl = &u->cfg->dl_traffic;
    if (dl->kind == SIM_TRAFFIC_FULL_BUFFER) {
      for (int queued = nr_rlc_tx_list_occupancy(u->rnti, NR_MAC_TEST_DRB_LCID); queued < SIM_FULL_BUFFER_BYTES;
           queued += SIM_SDU_BYTES)
        nr_mac_test_dl_data_req(u->rnti, SIM_SDU_BYTES);
    } else if (dl->kind == SIM_TRAFFIC_PERIODIC && abs_slot % dl->period == 0) {
      nr_mac_test_dl_data_req(u->rnti, dl->bytes);
    }

    const sim_traffic_t *ul = &u->cfg->ul_traffic;
    if (ul->kind == SIM_TRAFFIC_FULL_BUFFER && u->ul_buffer < SIM_FULL_BUFFER_BYTES) {
      ul_data(u, SIM_FULL_BUFFER_BYTES - u->ul_buffer);
    } else if (ul->kind == SIM_TRAFFIC_PERIODIC && abs_slot % ul->period == 0) {
      const int k = sim_record_packet(&ue_result(phy, u)->ul_packets, abs_slot);
      if (u->ul_packet < 0) {
        u->ul_packet = k;
        u->ul_packet_left = ul->bytes;
      }
      ul_data(u, ul->bytes);
    }
  }
}
