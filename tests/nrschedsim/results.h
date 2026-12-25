/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/* What nr_schedsim records during a run, the statistics scenario checks are
 * written with, and how check outcomes are reported. */

#ifndef NR_SCHEDSIM_RESULTS_H
#define NR_SCHEDSIM_RESULTS_H

#include <stdbool.h>
#include <stdint.h>

#define SIM_MAX_UES 16

/* One PDSCH or PUSCH transmission and how the UE/gNB decoded it. */
typedef struct {
  int slot; /* air slot */
  int round; /* 0 = first transmission */
  int mcs;
  int table;
  int layers;
  int rbs;
  int symbols;
  uint32_t tbs;
  /* User data the TB carries: the DRB's RLC SDU bytes (DL) or the UE's data
   * bytes (UL), without MAC and RLC headers, CEs and padding */
  uint32_t payload_bytes;
  /* SINR of the transmission before HARQ combining: the channel SNR, less
   * the power split with and interference from co-scheduled UEs (MU-MIMO),
   * and less 30 dB for layers beyond the rank of the channel. */
  double snr_db;
  int mu_ues; /* other UEs on the same RBs and symbols */
  int oracle_mcs; /* for `layers` at snr_db */
  /* expected spectral efficiency of the best rank and MCS for the UE alone
   * on these resources: efficiency x (1 - first-transmission BLER) x layers
   * x rbs, at the best number of layers oracle_layers */
  double oracle_eff;
  int oracle_layers;
  double energy_j; /* radiated by the gNB (PDSCH) or the UE (PUSCH) */
  bool fail;
  bool lost; /* failed in the last allowed round: the TB is lost */
  /* PUSCH: power the UE would have needed beyond its maximum, dB, 0 if none */
  double power_lack_db;
} sim_tx_t;

typedef struct {
  sim_tx_t *tx;
  int n;
  int cap;
} sim_dir_result_t;

/* A UL packet: when it arrived in the UE's buffer and when its last byte
 * was first transmitted on PUSCH, -1 if never. */
typedef struct {
  int arrival;
  int sent;
  int delivered; /* decoded with its last byte, -1 if never */
} sim_packet_t;

typedef struct {
  sim_packet_t *p;
  int n;
  int cap;
} sim_packet_list_t;

/* Counters of a UE from the start of the metrics window on. */
typedef struct {
  uint64_t dl_offered_bytes; /* queued in RLC */
  uint64_t ul_offered_bytes; /* arrived in the UE's buffer */
  int pucch; /* PUCCHs sent */
  int sr; /* positive SRs */
  int csi_reports; /* CSI reports sent */
  int phr; /* PHRs sent */
  double pucch_energy_j; /* radiated by the UE on PUCCH */
} sim_ue_counters_t;

typedef struct {
  uint16_t rnti;
  sim_dir_result_t dl;
  sim_dir_result_t ul;
  sim_packet_list_t dl_packets;
  sim_packet_list_t ul_packets;
  int sr_sent; /* SR occasions with a positive SR */
  sim_ue_counters_t c;
} sim_ue_result_t;

/* Counters of the cell from the start of the metrics window on. */
typedef struct {
  uint64_t dl_re_avail; /* REs of the carrier in DL symbols */
  uint64_t ul_re_avail; /* REs of the carrier in UL symbols */
  uint64_t re_pdsch; /* PDSCH REs, any RNTI, counted once per MU-MIMO group */
  uint64_t re_pusch; /* PUSCH REs, counted per UE */
  uint64_t re_pdcch;
  uint64_t re_ssb;
  uint64_t re_csirs;
  int dl_dci;
  int ul_dci;
  int cces;
  int pdsch_mu; /* PDSCHs sharing RBs with another UE's */
  int pusch_mu;
  int mu_same_beam; /* transmissions co-scheduled with a UE of the same beam */
  double gnb_energy_j; /* radiated on all DL channels */
} sim_cell_counters_t;

typedef struct {
  int num_ues;
  sim_ue_result_t ue[SIM_MAX_UES];
  int ue_context_release_requests;
  /* run parameters the metrics need */
  int slots;
  int metrics_from; /* first slot of the metrics window */
  int n_rb;
  int mu;
  sim_cell_counters_t c;
} sim_result_t;

void sim_record_tx(sim_dir_result_t *d, const sim_tx_t *tx);
/* Append a packet; returns its index in the list. */
int sim_record_packet(sim_packet_list_t *l, int arrival);

/* Statistics over the transmissions with air slot in [from, to). */
typedef struct {
  int new_tbs; /* first transmissions */
  int first_fail; /* first transmissions that failed */
  int lost; /* TBs lost after the last round */
  int near_oracle; /* first transmissions with |MCS - oracle| <= tol */
  double eff; /* delivered efficiency x layers x rbs */
  double oracle_eff; /* sum of sim_tx_t.oracle_eff over all transmissions */
  int min_mcs;
  int max_mcs;
  int power_limited; /* transmissions that lacked more than 1 dB of power */
  int tx; /* all transmissions */
  uint64_t payload_bytes; /* user data in TBs decoded */
} sim_stats_t;

sim_stats_t sim_stats(const sim_dir_result_t *d, int from, int to, int tol);

/* First transmissions after air slot `from` until the MCS is within `tol` of
 * the oracle for `hold` first transmissions in a row: the convergence time in
 * transport blocks. -1 if it never converges. */
int sim_tbs_to_converge(const sim_dir_result_t *d, int from, int tol, int hold);

/* MCS of the last first transmission before air slot `slot`, -1 if none. */
int sim_mcs_before(const sim_dir_result_t *d, int slot);

typedef struct {
  int failed;
} sim_report_t;

/* Report a check. A failed check fails the run. */
void sim_check(sim_report_t *rep, const char *name, bool ok, const char *fmt, ...) __attribute__((format(printf, 4, 5)));

/* Report a check known to fail, with the reason. It fails the run only if it
 * unexpectedly passes, so that the marking gets removed. With no reason, it
 * is sim_check(). */
void sim_check_xfail(sim_report_t *rep, const char *name, bool ok, const char *reason, const char *fmt, ...)
    __attribute__((format(printf, 5, 6)));

#endif
