/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/* Abstract PHY and UEs of nr_schedsim: they read what the scheduler asks for
 * in a slot (DL_TTI, UL_TTI, UL_DCI, TX_data) and produce the indications an
 * L1 would (UCI, CRC, RX_data), using a channel and a decoding model instead
 * of IQ samples. */

#ifndef NR_SCHEDSIM_PHY_H
#define NR_SCHEDSIM_PHY_H

#include <stdio.h>

#include "LAYER2/NR_MAC_gNB/nr_mac_gNB.h"
#include "model.h"
#include "results.h"
#include "scenarios.h"

#define SIM_MAX_IND_PDUS 32

/* Indications of one UL air slot, delivered to the MAC later. */
typedef struct {
  int frame;
  int slot;
  int n_uci;
  nfapi_nr_uci_t uci[SIM_MAX_IND_PDUS];
  int n_crc;
  nfapi_nr_crc_t crc[SIM_MAX_IND_PDUS];
  int n_rx;
  nfapi_nr_rx_data_pdu_t rx[SIM_MAX_IND_PDUS];
} sim_ul_ind_t;

typedef struct {
  bool paired; /* feedback_frame.feedback_slot belong to a PDSCH sent here */
  bool waiting; /* sent, decode not reported yet */
  int feedback_frame;
  int feedback_slot;
  int sdu_ends; /* RLC SDUs of the DRB that end in the TB */
  int first_packet; /* DL packet of the first of them */
  sim_tx_t tx;
} sim_dl_harq_t;

/* A UL HARQ process: its round, and the MAC CEs of the PDU it carries, which
 * the UE built for the first transmission and resends unchanged. */
typedef struct {
  int round;
  uint32_t data_bytes; /* user data in the PDU, without MAC and RLC headers */
  int first_packet; /* first UL packet that ends in the PDU */
  int packets; /* UL packets that end in the PDU */
  int bsr_index;
  bool has_phr;
  NR_SINGLE_ENTRY_PHR_MAC_CE phr;
} sim_ul_harq_t;

typedef struct {
  const sim_ue_cfg_t *cfg;
  uint16_t rnti;
  sim_rng_t rng;
  sim_dl_harq_t dl[NR_MAX_HARQ_PROCESSES];
  sim_ul_harq_t ul[NR_MAX_HARQ_PROCESSES];
  uint32_t ul_buffer; /* bytes waiting for UL transmission */
  int ul_packet; /* oldest packet in ul_buffer, index in the UE's result */
  uint32_t ul_packet_left; /* its bytes not transmitted yet */
  uint32_t ul_sdu_left; /* bytes of the RLC SDU at the head of ul_buffer not transmitted yet */
  bool sr_pending; /* a regular BSR is triggered and not sent yet */
  double ul_f_db; /* PUSCH closed-loop power adjustment, TS 38.213 7.1.1 */
  int phr_due; /* first slot of the next periodic PHR */
  int dl_packet; /* next DL packet to end in a PDSCH, index in the UE's result */
} sim_ue_t;

/* Counters of violated invariants that the PHY detects. */
typedef struct {
  int tx_data_mismatch; /* PDSCH without TX_data of the same size */
  int pdsch_harq_mismatch; /* PDSCH and newly waiting DL HARQ process do not pair up */
  int pdsch_sched_mismatch; /* PDSCH PDU differs from the MAC's sched_pdsch */
  int harq_bits_mismatch; /* PUCCH HARQ bits differ from the PDSCHs due in that slot */
  int csi_bits_mismatch; /* PUCCH CSI bits differ from the reports due in that slot */
  int dl_feedback_lost; /* a DL HARQ process was reused before its feedback */
} sim_phy_errors_t;

typedef struct {
  const sim_scenario_t *scenario;
  gNB_MAC_INST *mac;
  const nr_cell_sched_t *cell;
  int slots_per_frame;
  int mu;
  int n_rb;
  int harq_round_max;
  double mu_isolation_db;
  double re_power_w; /* gNB power per RE */
  double symbol_s; /* OFDM symbol duration */
  sim_link_model_t link;
  sim_ue_t ue[SIM_MAX_UES];
  sim_result_t *result;
  sim_phy_errors_t err;
  FILE *csv;
} sim_phy_t;

/* Metrics count from slot r->metrics_from on. */
void sim_phy_init(sim_phy_t *phy,
                  const sim_scenario_t *s,
                  gNB_MAC_INST *mac,
                  const nr_cell_sched_t *cell,
                  int n_rb,
                  int slots_per_frame,
                  int harq_round_max,
                  sim_result_t *r,
                  FILE *csv);

/* Process the scheduler response for air slot abs_slot: transmit its DL and
 * fill `ind` with the indications of its UL. */
void sim_phy_slot(sim_phy_t *phy, int abs_slot, const NR_Sched_Rsp_t *rsp, sim_ul_ind_t *ind);

/* Release what sim_phy_slot() allocated in `ind`, after delivery. */
void sim_phy_free_ind(sim_ul_ind_t *ind);

/* Queue the DL traffic of air slot abs_slot in RLC and the UL traffic in the
 * UEs' buffers, according to each UE's traffic model. */
void sim_phy_traffic(sim_phy_t *phy, int abs_slot);

#endif
