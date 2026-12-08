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
  uint32_t tbs;
  double snr_db; /* SNR of the slot, before HARQ combining */
  int oracle_mcs; /* at snr_db */
  /* expected spectral efficiency of the oracle MCS on these resources:
   * efficiency x (1 - first-transmission BLER) x layers x rbs */
  double oracle_eff;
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
} sim_packet_t;

typedef struct {
  sim_packet_t *p;
  int n;
  int cap;
} sim_packet_list_t;

typedef struct {
  uint16_t rnti;
  sim_dir_result_t dl;
  sim_dir_result_t ul;
  sim_packet_list_t ul_packets;
  int sr_sent; /* SR occasions with a positive SR */
} sim_ue_result_t;

typedef struct {
  int num_ues;
  sim_ue_result_t ue[SIM_MAX_UES];
  int ue_context_release_requests;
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
