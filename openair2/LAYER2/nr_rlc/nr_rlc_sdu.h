/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#ifndef _NR_RLC_SDU_H_
#define _NR_RLC_SDU_H_

#include <stdint.h>
#include "common/utils/pktbuf/pktbuf.h"
#include "nr_rlc_pdu.h"

typedef struct nr_rlc_sdu_t {
  int sn;
  int upper_layer_id;
  pkt_t *pkt;         /* holds 'data' */
  char *data;
  int size;
  int retx_count;

  int ref_count;      /* incremented each time the SDU is segmented */
  int free_count;     /* incremented each time a segment is freed
                       * when it equals ref_count we can free the SDU
                       * completely
                       */

  /* for statistics, will be set to 0 after SDU (or first part of it) has
   * been serialized for MAC for the first time so that only the first
   * transmission is used for statistics
   */
  uint64_t time_of_arrival;  /* unit microsecond */
  struct nr_rlc_sdu_t *next_free; /* in nr_rlc_header_cache_t */
} nr_rlc_sdu_t;

typedef struct nr_rlc_sdu_segment_t {
  nr_rlc_sdu_t *sdu;
  int size;
  int so;
  int is_first;
  int is_last;
  struct nr_rlc_sdu_segment_t *next;
} nr_rlc_sdu_segment_t;

/* headers an entity freed, for its next ones: no allocation once warm. Only
 * the entity uses it, under its lock. */
typedef struct nr_rlc_header_cache_s {
  nr_rlc_pdu_t *pdus;
  nr_rlc_sdu_t *sdus;
  nr_rlc_sdu_segment_t *segments;
} nr_rlc_header_cache_t;
void nr_rlc_header_cache_free(nr_rlc_header_cache_t *cache);

/* takes ownership of pkt, which must not be borrowed */
nr_rlc_sdu_segment_t *nr_rlc_new_sdu(nr_rlc_header_cache_t *cache, pkt_t *pkt, int upper_layer_id);
/* a copy of seg, for another segment of its SDU */
nr_rlc_sdu_segment_t *nr_rlc_copy_sdu_segment(nr_rlc_header_cache_t *cache, const nr_rlc_sdu_segment_t *seg);
/* return 1 if the SDU has been freed too, 0 if not (more segments to free) */
int nr_rlc_free_sdu_segment(nr_rlc_header_cache_t *cache, nr_rlc_sdu_segment_t *sdu);
void nr_rlc_sdu_segment_list_append(nr_rlc_sdu_segment_t **list,
                                    nr_rlc_sdu_segment_t **end,
                                    nr_rlc_sdu_segment_t *sdu);
void nr_rlc_free_sdu_segment_list(nr_rlc_header_cache_t *cache, nr_rlc_sdu_segment_t *l);

#endif /* _NR_RLC_SDU_H_ */
