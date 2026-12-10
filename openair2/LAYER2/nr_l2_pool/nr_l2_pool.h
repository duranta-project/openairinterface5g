/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/* Packet pools of the NR L2 user plane, shared by RLC, PDCP and SDAP of the
 * process. Signalling (SRBs) and data (DRBs) use separate pools, so data
 * traffic cannot take the buffers signalling needs. */

#ifndef NR_L2_POOL_H
#define NR_L2_POOL_H

#include <stdbool.h>
#include "common/utils/pktbuf/pktbuf.h"

/* largest PDCP SDU (TS 38.323 4.3.1) plus SDAP and PDCP headers and MAC-I */
#define NR_L2_MAX_PDU_SIZE (9000 + 1 + 3 + 4)

/* storage of the MTU class: a 1500 B IP packet with every L2 header */
#define NR_L2_MTU_CLASS_SIZE 1664
/* window of an MTU class packet allocated with PKTBUF_HEADROOM */
#define NR_L2_MTU_PAYLOAD (NR_L2_MTU_CLASS_SIZE - PKTBUF_HEADROOM - PKTBUF_TAILROOM)

/* free share of each pool class (count >> shift) below which RLC stops taking
 * SDUs to transmit, and below which it discards received data PDUs. Queued
 * SDUs alone never take the pool below the transmit reserve, so they cannot
 * stop reception. */
#define NR_L2_POOL_TX_RESERVE_SHIFT 2
#define NR_L2_POOL_RX_RESERVE_SHIFT 4

/* the pool for SRB (srb) or DRB packets; created on first use */
pktbuf_pool_t *nr_l2_pool(bool srb);

#endif /* NR_L2_POOL_H */
