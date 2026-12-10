/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#ifndef _NR_PDCP_SDU_H_
#define _NR_PDCP_SDU_H_

#include <stdint.h>

#include "nr_pdcp_integrity_data.h"
#include "common/utils/pktbuf/pktbuf.h"

/* an SDU waiting in the receive window */
typedef struct nr_pdcp_sdu_t {
  uint32_t                 count;
  pkt_t                    *pkt;
  nr_pdcp_integrity_data_t msg_integrity;
  struct nr_pdcp_sdu_t     *next;
} nr_pdcp_sdu_t;

/* an SDU entry owning pkt, taken from *cache if it holds one */
nr_pdcp_sdu_t *nr_pdcp_new_sdu(nr_pdcp_sdu_t **cache, uint32_t count, pkt_t *pkt, const nr_pdcp_integrity_data_t *msg_integrity);
nr_pdcp_sdu_t *nr_pdcp_sdu_list_add(nr_pdcp_sdu_t *l, nr_pdcp_sdu_t *sdu);
int nr_pdcp_sdu_in_list(nr_pdcp_sdu_t *l, uint32_t count);
/* puts the entry back to *cache; its packet must have been passed on or freed */
void nr_pdcp_free_sdu(nr_pdcp_sdu_t **cache, nr_pdcp_sdu_t *sdu);
/* frees the entries of a cache */
void nr_pdcp_free_sdu_cache(nr_pdcp_sdu_t **cache);

#endif /* _NR_PDCP_SDU_H_ */
