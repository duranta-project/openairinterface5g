/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/* Resource invariants of one slot of scheduler output, checked black-box on
 * the FAPI messages. */

#ifndef NR_SCHEDSIM_INVARIANTS_H
#define NR_SCHEDSIM_INVARIANTS_H

#include "NR_PHY_INTERFACE/NR_IF_Module.h"

typedef struct {
  int pdsch_overlap; /* two PDSCHs share RBs in a symbol */
  int pusch_overlap; /* two PUSCHs share RBs in a symbol */
  int cce_overlap; /* two DCIs share CCEs of a CORESET */
  int pucch_overlap; /* PUCCHs of two UEs share PRBs in a symbol */
} sim_invariants_t;

void sim_check_invariants(const NR_Sched_Rsp_t *rsp, sim_invariants_t *inv);

#endif
