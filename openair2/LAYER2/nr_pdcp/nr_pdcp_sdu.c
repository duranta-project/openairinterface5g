/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "nr_pdcp_sdu.h"

#include <stdlib.h>
#include <string.h>

nr_pdcp_sdu_t *nr_pdcp_new_sdu(nr_pdcp_sdu_t **cache, uint32_t count, pkt_t *pkt, const nr_pdcp_integrity_data_t *msg_integrity)
{
  nr_pdcp_sdu_t *ret = *cache;
  if (ret != NULL) {
    *cache = ret->next;
  } else {
    ret = malloc(sizeof(*ret));
    if (ret == NULL)
      exit(1);
  }
  ret->count = count;
  ret->pkt = pkt;
  ret->msg_integrity = *msg_integrity;
  ret->next = NULL;
  return ret;
}

nr_pdcp_sdu_t *nr_pdcp_sdu_list_add(nr_pdcp_sdu_t *l, nr_pdcp_sdu_t *sdu)
{
  nr_pdcp_sdu_t head;
  nr_pdcp_sdu_t *cur;
  nr_pdcp_sdu_t *prev;

  head.next = l;
  cur = l;
  prev = &head;

  /* order is by 'count' */
  while (cur != NULL) {
    /* check if 'sdu' is before 'cur' in the list */
    if (sdu->count < cur->count)
      break;
    prev = cur;
    cur = cur->next;
  }
  prev->next = sdu;
  sdu->next = cur;
  return head.next;
}

int nr_pdcp_sdu_in_list(nr_pdcp_sdu_t *l, uint32_t count)
{
  while (l != NULL) {
    if (l->count == count)
      return 1;
    l = l->next;
  }
  return 0;
}

void nr_pdcp_free_sdu(nr_pdcp_sdu_t **cache, nr_pdcp_sdu_t *sdu)
{
  sdu->pkt = NULL;
  sdu->next = *cache;
  *cache = sdu;
}

void nr_pdcp_free_sdu_cache(nr_pdcp_sdu_t **cache)
{
  while (*cache != NULL) {
    nr_pdcp_sdu_t *next = (*cache)->next;
    free(*cache);
    *cache = next;
  }
}
