/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/* Metrics of a run, to compare schedulers: what the UEs send and receive,
 * how efficiently the cell uses its spectrum and its power, and what it
 * spends on control. Computed over the metrics window [metrics_from, slots)
 * of the run. */

#ifndef NR_SCHEDSIM_METRICS_H
#define NR_SCHEDSIM_METRICS_H

#include <stdint.h>
#include <stdio.h>

#include "results.h"

/* Latency of packets from arrival to the decoding of the TB with their last
 * byte, ms; of the cell: over the packets of all UEs. */
typedef struct {
  int packets;
  int undelivered; /* arrived in the window, never delivered */
  double mean_ms;
  double p95_ms;
  double max_ms;
} sim_latency_t;

/* One direction of one UE, or of the cell (sums). */
typedef struct {
  uint64_t offered_bytes; /* data the traffic model generated */
  uint64_t delivered_bytes; /* user data received: RLC SDU bytes, without MAC and RLC headers */
  uint64_t tb_bytes; /* TBS of the transmissions decoded */
  uint64_t tx_bytes; /* TBS of all transmissions, retransmissions included */
  int new_tbs;
  int retx; /* retransmissions */
  int lost; /* TBs lost after the last round */
  double first_bler;
  double residual_bler; /* lost / new_tbs */
  double throughput_mbps; /* delivered user data */
  double mean_mcs; /* over first transmissions */
  double mean_layers; /* over first transmissions */
  double oracle_ratio; /* delivered efficiency / the oracle's */
  uint64_t re; /* REs of the transmissions */
  double bits_per_re; /* delivered user data bits per RE used */
  double energy_j; /* radiated: gNB PDSCH (DL), UE PUSCH and PUCCH (UL) */
  double energy_nj_per_bit;
  int mu_tx; /* transmissions co-scheduled with another UE's (MU-MIMO) */
  sim_latency_t latency;
} sim_dir_metrics_t;

typedef struct {
  uint16_t rnti;
  sim_dir_metrics_t dl;
  sim_dir_metrics_t ul;
  int pucch;
  int sr;
  int csi_reports;
  int phr;
} sim_ue_metrics_t;

typedef struct {
  int slots; /* in the window */
  double duration_s;
  double bandwidth_hz; /* of the carrier's RBs */
  int num_ues;
  sim_ue_metrics_t ue[SIM_MAX_UES];
  sim_dir_metrics_t dl;
  sim_dir_metrics_t ul;
  /* delivered bits per second and Hz of the carrier, over all slots */
  double dl_spectral_efficiency;
  double ul_spectral_efficiency;
  /* delivered bits per RE of the carrier in DL (UL) symbols */
  double dl_bits_per_available_re;
  double ul_bits_per_available_re;
  /* PDSCH (PUSCH) REs over the REs of DL (UL) symbols; PDSCH REs counted
   * once per MU-MIMO group, PUSCH REs per UE */
  double dl_utilization;
  double ul_utilization;
  /* Jain's index of the UEs' throughput, over UEs with full-buffer traffic
   * in that direction; 1 if fewer than 2 */
  double dl_fairness;
  double ul_fairness;
  double gnb_energy_j; /* all DL channels */
  double gnb_power_w; /* average */
  double gnb_energy_nj_per_bit; /* per delivered DL bit */
  double ue_energy_j; /* PUSCH and PUCCH of all UEs */
  double ue_energy_nj_per_bit; /* per delivered UL bit */
  int dl_dci;
  int ul_dci;
  int cces;
  /* REs of control and reference signals over the radiated DL REs */
  double pdcch_re_share;
  double ssb_re_share;
  double csirs_re_share;
  int pdsch_mu; /* PDSCHs co-scheduled with another UE's */
  int pusch_mu;
  int mu_same_beam; /* transmissions co-scheduled with a UE of the same beam */
} sim_metrics_t;

/* `full_buffer_dl` / `full_buffer_ul`: UE i has full-buffer traffic in DL /
 * UL (bit i), for the fairness index. */
void sim_compute_metrics(const sim_result_t *r, uint32_t full_buffer_dl, uint32_t full_buffer_ul, sim_metrics_t *m);
void sim_print_metrics(const sim_metrics_t *m, FILE *f);
/* Jain's fairness index of x[0..n), 1 for fewer than 2 values or all 0. */
double sim_jain(const double *x, int n);
void sim_write_metrics_json(const sim_metrics_t *m, const char *scenario, uint64_t seed, FILE *f);

#endif
