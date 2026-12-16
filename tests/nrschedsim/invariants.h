/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/* Resource invariants of one slot of scheduler output, checked black-box on
 * the FAPI messages. */

#ifndef NR_SCHEDSIM_INVARIANTS_H
#define NR_SCHEDSIM_INVARIANTS_H

#include "NR_PHY_INTERFACE/NR_IF_Module.h"

/* Two PDSCHs (PUSCHs) may share RBs only as a MU-MIMO pair: different UEs,
 * the same DMRS symbols and CDM groups without data, disjoint DMRS ports. */
typedef struct {
  int pdsch_overlap; /* two PDSCHs share RBs in a symbol, not as a MU-MIMO pair */
  int pusch_overlap; /* two PUSCHs share RBs in a symbol, not as a MU-MIMO pair */
  int pdsch_mu_pairs; /* valid MU-MIMO PDSCH pairs */
  int pusch_mu_pairs;
  int cce_overlap; /* two DCIs share CCEs of a CORESET */
  int pucch_overlap; /* PUCCHs of two UEs share PRBs in a symbol */
} sim_invariants_t;

void sim_check_invariants(const NR_Sched_Rsp_t *rsp, sim_invariants_t *inv);

#endif
