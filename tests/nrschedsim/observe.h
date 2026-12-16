/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/* White-box reads of gNB MAC state. All access to MAC-internal structures
 * from nr_schedsim goes through this file, so a change of the link adaptation
 * or of the HARQ bookkeeping only touches it. The harness calls these between
 * FAPI handler calls, from the single thread that also calls the handlers, so
 * sched_lock is not taken. The one write is the initial link adaptation state
 * of a UE added without random access. */

#ifndef NR_SCHEDSIM_OBSERVE_H
#define NR_SCHEDSIM_OBSERVE_H

#include <stdbool.h>
#include <stdint.h>

#include "LAYER2/NR_MAC_gNB/nr_mac_gNB.h"

/* Link adaptation state of one UE. */
typedef struct {
  float dl_snr; /* SNR the MAC selects the MCS for, offset included, dB */
  float dl_delta; /* outer loop offset, dB */
  float ul_snr;
  float ul_delta;
  int ul_ph; /* power headroom from the last PHR, normalized to one 15 kHz RB, dB */
} sim_la_state_t;

sim_la_state_t sim_observe_la(const NR_UE_info_t *UE);

/* The MAC starts link adaptation in both directions from the SNR of Msg3,
 * which test UEs skip: start it from `snr_db` instead. */
void sim_start_la(NR_UE_info_t *UE, float snr_db);

/* A DL HARQ process waiting for feedback. */
typedef struct {
  int pid;
  int feedback_frame;
  int feedback_slot;
  int round;
  int mcs;
  int layers;
} sim_dl_harq_view_t;

/* DL HARQ processes waiting for feedback, in the order the MAC consumes
 * feedback (the order find_harq() pops them). Returns their number. */
int sim_observe_dl_feedback(const NR_UE_info_t *UE, sim_dl_harq_view_t *out, int max);

/* PUSCH TPC the MAC signalled in the UL DCI of HARQ process `pid`, in dB
 * (TS 38.213 Table 7.1.1-1, accumulated). */
int sim_observe_ul_tpc_db(const NR_UE_info_t *UE, int pid);

/* Period of the UE's power headroom reports, phr-PeriodicTimer of its
 * MAC-CellGroupConfig, in slots. -1 if the UE has no PHR configuration. */
int sim_observe_phr_period(const NR_UE_info_t *UE, int slots_per_frame);

typedef enum {
  SIM_CSI_SSB_RSRP,
  SIM_CSI_CRI_RSRP,
  SIM_CSI_CQI, /* cri-RI-CQI, cri-RI-PMI-CQI or cri-RI-LI-PMI-CQI */
  SIM_CSI_OTHER,
} sim_csi_kind_t;

/* A periodic CSI report the UE sends on PUCCH in a given slot. */
typedef struct {
  sim_csi_kind_t kind;
  int nb_ssbri_cri;
  int cri_ssbri_bitlen;
  int rsrp_bitlen;
  int diff_rsrp_bitlen;
  /* SIM_CSI_CQI, bit lengths indexed by rank - 1 */
  int cqi_table; /* RRC enumeration, 0 = table 1 */
  int ri_restriction; /* bit r - 1 set: rank r allowed */
  int cri_bitlen;
  int ri_bitlen;
  int li_bitlen[8];
  int pmi_x1_bitlen[8];
  int pmi_x2_bitlen[8];
  int cqi_bitlen[8];
  int bitlen; /* the largest over the allowed ranks, a lower rank is zero padded to it */
} sim_csi_report_view_t;

/* CSI reports due in frame.slot, in the order of the UCI payload. */
int sim_observe_csi_reports(const NR_UE_info_t *UE, int frame, int slot, int slots_per_frame, sim_csi_report_view_t *out, int max);

/* DL and UL symbols of a slot of the cell's TDD pattern. */
void sim_observe_slot_symbols(const nr_cell_sched_t *cell, int slot, int *dl_symbols, int *ul_symbols);

#endif
