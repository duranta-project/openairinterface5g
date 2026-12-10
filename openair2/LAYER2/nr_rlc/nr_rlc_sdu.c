/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "nr_rlc_sdu.h"

#include <stdlib.h>
#include <string.h>

#include "LOG/log.h"
#include "common/utils/assertions.h"

static nr_rlc_sdu_segment_t *new_segment(nr_rlc_header_cache_t *cache)
{
  nr_rlc_sdu_segment_t *ret = cache->segments;
  if (ret != NULL) {
    cache->segments = ret->next;
    return ret;
  }
  ret = malloc(sizeof(*ret));
  AssertFatal(ret != NULL, "out of memory\n");
  return ret;
}

nr_rlc_sdu_segment_t *nr_rlc_new_sdu(nr_rlc_header_cache_t *cache, pkt_t *pkt, int upper_layer_id)
{
  DevAssert(!pkt_is_borrowed(pkt));
  nr_rlc_sdu_t *sdu = cache->sdus;
  if (sdu != NULL)
    cache->sdus = sdu->next_free;
  else
    sdu = malloc(sizeof(nr_rlc_sdu_t));
  AssertFatal(sdu != NULL, "out of memory\n");
  nr_rlc_sdu_segment_t *ret = new_segment(cache);

  *sdu = (nr_rlc_sdu_t){
      .ref_count = 1,
      .sn = -1, /* set later */
      .upper_layer_id = upper_layer_id,
      .pkt = pkt,
      .data = (char *)pkt_data(pkt),
      .size = pkt_len(pkt),
      .retx_count = -1,
  };
  *ret = (nr_rlc_sdu_segment_t){.sdu = sdu, .size = sdu->size, .so = 0, .is_first = 1, .is_last = 1};
  return ret;
}

nr_rlc_sdu_segment_t *nr_rlc_copy_sdu_segment(nr_rlc_header_cache_t *cache, const nr_rlc_sdu_segment_t *seg)
{
  nr_rlc_sdu_segment_t *ret = new_segment(cache);
  *ret = *seg;
  return ret;
}

int nr_rlc_free_sdu_segment(nr_rlc_header_cache_t *cache, nr_rlc_sdu_segment_t *sdu)
{
  int ret = 0;

  sdu->sdu->free_count++;
  if (sdu->sdu->free_count == sdu->sdu->ref_count) {
    pkt_free(sdu->sdu->pkt);
    sdu->sdu->next_free = cache->sdus;
    cache->sdus = sdu->sdu;
    ret = 1;
  }
  sdu->next = cache->segments;
  cache->segments = sdu;

  return ret;
}

void nr_rlc_header_cache_free(nr_rlc_header_cache_t *cache)
{
  while (cache->pdus != NULL) {
    nr_rlc_pdu_t *p = cache->pdus;
    cache->pdus = p->next;
    free(p);
  }
  while (cache->sdus != NULL) {
    nr_rlc_sdu_t *p = cache->sdus;
    cache->sdus = p->next_free;
    free(p);
  }
  while (cache->segments != NULL) {
    nr_rlc_sdu_segment_t *p = cache->segments;
    cache->segments = p->next;
    free(p);
  }
}

void nr_rlc_sdu_segment_list_append(nr_rlc_sdu_segment_t **list,
                                    nr_rlc_sdu_segment_t **end,
                                    nr_rlc_sdu_segment_t *sdu)
{
  if (*list == NULL) {
    *list = sdu;
    *end = sdu;
    return;
  }

  (*end)->next = sdu;
  *end = sdu;
}

void nr_rlc_free_sdu_segment_list(nr_rlc_header_cache_t *cache, nr_rlc_sdu_segment_t *l)
{
  nr_rlc_sdu_segment_t *cur;

  while (l != NULL) {
    cur = l;
    l = l->next;
    nr_rlc_free_sdu_segment(cache, cur);
  }
}
