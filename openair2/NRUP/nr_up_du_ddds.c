/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "nr_up_du_ddds.h"

#include <pthread.h>
#include <stdlib.h>
#include <string.h>

#include "assertions.h"
#include "common/openairinterface5g_limits.h"
#include "common/platform_constants.h"
#include "common/utils/LOG/log.h"
#include "common/utils/ds/hashtable.h"
#include "common/utils/utils.h"

#define DDDS_DRB_KEY(ue_id, drb_id) ((((hash_key_t)(ue_id)) << 8) | ((hash_key_t)(drb_id)&0xffu))
#define DDDS_FIFO_INITIAL_CAP 1024u

typedef struct {
  ue_id_t ue_id;
  rb_id_t drb_id;
  int sn_bits;
  bool is_am;
  /* RLC AM: SNs in first-transmission order, not yet delivered in sequence (ring buffer) */
  uint32_t *fifo;
  uint32_t fifo_head;
  uint32_t fifo_len;
  uint32_t fifo_cap;
  /* RLC AM: one bit per SN, set when RLC reports the SDU as delivered */
  uint8_t *delivered;
  bool has_tx;
  uint32_t highest_tx;
  bool has_delivered;
  uint32_t highest_delivered;
  bool delivered_req;
  uint32_t delivered_req_sn;
  bool has_last;
  uint64_t last_time_us;
  nr_up_du_ddds_report_t last;
} ddds_drb_t;

static pthread_mutex_t ddds_lock = PTHREAD_MUTEX_INITIALIZER;
static hash_table_t ddds_drbs;

static uint32_t sn_mask(const ddds_drb_t *st)
{
  return (1u << st->sn_bits) - 1;
}

/** a is at or after b in the SN space (half window) */
static bool sn_ge(const ddds_drb_t *st, uint32_t a, uint32_t b)
{
  return ((a - b) & sn_mask(st)) < (1u << (st->sn_bits - 1));
}

static bool bit_get(const uint8_t *map, uint32_t sn)
{
  return (map[sn >> 3] >> (sn & 7)) & 1;
}

static void bit_set(uint8_t *map, uint32_t sn, bool v)
{
  if (v)
    map[sn >> 3] |= 1u << (sn & 7);
  else
    map[sn >> 3] &= ~(1u << (sn & 7));
}

static void free_drb(void *p)
{
  ddds_drb_t *st = p;
  free(st->fifo);
  free(st->delivered);
  free(st);
}

static ddds_drb_t *lookup(ue_id_t ue_id, rb_id_t drb_id)
{
  void *data = NULL;
  if (ddds_drbs.nodes == NULL || hashtable_get(&ddds_drbs, DDDS_DRB_KEY(ue_id, drb_id), &data) != HASH_TABLE_OK)
    return NULL;
  return data;
}

/** (Re)allocate the in-sequence tracking for the SN length; clears it */
static void reset_tracking(ddds_drb_t *st)
{
  free(st->fifo);
  free(st->delivered);
  st->fifo = NULL;
  st->delivered = NULL;
  st->fifo_head = st->fifo_len = st->fifo_cap = 0;
  if (!st->is_am || st->sn_bits == 0)
    return;
  st->fifo_cap = min(DDDS_FIFO_INITIAL_CAP, 1u << st->sn_bits);
  st->fifo = calloc_or_fail(st->fifo_cap, sizeof(*st->fifo));
  st->delivered = calloc_or_fail(((1u << st->sn_bits) + 7) / 8, 1);
}

static bool fifo_push(ddds_drb_t *st, uint32_t sn)
{
  if (st->fifo_len == st->fifo_cap) {
    const uint32_t max_cap = 1u << st->sn_bits;
    if (st->fifo_cap == max_cap)
      return false;
    const uint32_t new_cap = min(st->fifo_cap * 2, max_cap);
    uint32_t *f = calloc_or_fail(new_cap, sizeof(*f));
    for (uint32_t i = 0; i < st->fifo_len; i++)
      f[i] = st->fifo[(st->fifo_head + i) % st->fifo_cap];
    free(st->fifo);
    st->fifo = f;
    st->fifo_head = 0;
    st->fifo_cap = new_cap;
  }
  st->fifo[(st->fifo_head + st->fifo_len) % st->fifo_cap] = sn;
  st->fifo_len++;
  return true;
}

void nr_up_du_ddds_add_drb(ue_id_t ue_id, rb_id_t drb_id, int pdcp_sn_bits, bool is_am)
{
  DevAssert(pdcp_sn_bits == 0 || pdcp_sn_bits == 12 || pdcp_sn_bits == 18);
  pthread_mutex_lock(&ddds_lock);
  if (ddds_drbs.nodes == NULL)
    ddds_drbs = hashtable_create(MAX_MOBILES_PER_GNB * MAX_DRBS_PER_UE, NULL);
  ddds_drb_t *st = lookup(ue_id, drb_id);
  if (st == NULL) {
    st = calloc_or_fail(1, sizeof(*st));
    st->ue_id = ue_id;
    st->drb_id = drb_id;
    hashtable_rc_t rc = hashtable_insert(&ddds_drbs, DDDS_DRB_KEY(ue_id, drb_id), st, free_drb);
    DevAssert(rc == HASH_TABLE_OK);
  }
  const int sn_bits = pdcp_sn_bits != 0 ? pdcp_sn_bits : st->sn_bits;
  if (sn_bits != st->sn_bits || is_am != st->is_am || (st->is_am && st->fifo == NULL)) {
    st->sn_bits = sn_bits;
    st->is_am = is_am;
    st->has_tx = st->has_delivered = st->delivered_req = false;
    reset_tracking(st);
  }
  pthread_mutex_unlock(&ddds_lock);
}

void nr_up_du_ddds_release_drb(ue_id_t ue_id, rb_id_t drb_id)
{
  pthread_mutex_lock(&ddds_lock);
  if (ddds_drbs.nodes != NULL)
    hashtable_remove(&ddds_drbs, DDDS_DRB_KEY(ue_id, drb_id), free_drb);
  pthread_mutex_unlock(&ddds_lock);
}

/** Collect the entries of one UE (caller holds the lock) */
static int collect_ue(ue_id_t ue_id, ddds_drb_t **out, int max)
{
  int n = 0;
  if (ddds_drbs.nodes == NULL)
    return 0;
  hash_table_iterator_s it = hashtable_get_iterator(&ddds_drbs);
  void *data = NULL;
  while (n < max && hashtable_iterator_getnext(&it, &data)) {
    ddds_drb_t *st = data;
    if (st->ue_id == ue_id)
      out[n++] = st;
  }
  return n;
}

void nr_up_du_ddds_release_ue(ue_id_t ue_id)
{
  ddds_drb_t *list[MAX_DRBS_PER_UE];
  pthread_mutex_lock(&ddds_lock);
  const int n = collect_ue(ue_id, list, MAX_DRBS_PER_UE);
  for (int i = 0; i < n; i++)
    hashtable_remove(&ddds_drbs, DDDS_DRB_KEY(ue_id, list[i]->drb_id), free_drb);
  pthread_mutex_unlock(&ddds_lock);
}

void nr_up_du_ddds_update_ue_id(ue_id_t old_ue_id, ue_id_t new_ue_id)
{
  if (old_ue_id == new_ue_id)
    return;
  ddds_drb_t *list[MAX_DRBS_PER_UE];
  pthread_mutex_lock(&ddds_lock);
  const int n = collect_ue(old_ue_id, list, MAX_DRBS_PER_UE);
  for (int i = 0; i < n; i++) {
    hashtable_remove(&ddds_drbs, DDDS_DRB_KEY(old_ue_id, list[i]->drb_id), NULL);
    hashtable_remove(&ddds_drbs, DDDS_DRB_KEY(new_ue_id, list[i]->drb_id), free_drb);
    list[i]->ue_id = new_ue_id;
    hashtable_rc_t rc = hashtable_insert(&ddds_drbs, DDDS_DRB_KEY(new_ue_id, list[i]->drb_id), list[i], free_drb);
    DevAssert(rc == HASH_TABLE_OK);
  }
  pthread_mutex_unlock(&ddds_lock);
}

bool nr_up_du_ddds_pdcp_sn(ue_id_t ue_id, rb_id_t drb_id, const uint8_t *pdu, int len, uint32_t *sn)
{
  pthread_mutex_lock(&ddds_lock);
  const ddds_drb_t *st = lookup(ue_id, drb_id);
  const int sn_bits = st != NULL ? st->sn_bits : 0;
  pthread_mutex_unlock(&ddds_lock);

  /* TS 38.323 clause 6.2.2: D/C bit set for a PDCP Data PDU */
  if (pdu == NULL || len < 1 || (pdu[0] & 0x80) == 0)
    return false;
  if (sn_bits == 12 && len >= 2) {
    *sn = ((pdu[0] & 0x0f) << 8) | pdu[1];
    return true;
  }
  if (sn_bits == 18 && len >= 3) {
    *sn = ((pdu[0] & 0x03) << 16) | (pdu[1] << 8) | pdu[2];
    return true;
  }
  return false;
}

void nr_up_du_ddds_report_delivered_request(ue_id_t ue_id, rb_id_t drb_id, uint32_t sn)
{
  pthread_mutex_lock(&ddds_lock);
  ddds_drb_t *st = lookup(ue_id, drb_id);
  if (st != NULL && st->is_am && st->sn_bits != 0) {
    st->delivered_req = true;
    st->delivered_req_sn = sn & sn_mask(st);
  }
  pthread_mutex_unlock(&ddds_lock);
}

void nr_up_du_ddds_sdu_transmitted(int ue_id, int drb_id, int sdu_id)
{
  if (sdu_id < 0)
    return;
  pthread_mutex_lock(&ddds_lock);
  ddds_drb_t *st = lookup(ue_id, drb_id);
  if (st != NULL && st->sn_bits != 0) {
    const uint32_t sn = sdu_id & sn_mask(st);
    st->has_tx = true;
    st->highest_tx = sn;
    if (st->is_am) {
      bit_set(st->delivered, sn, false);
      if (!fifo_push(st, sn)) {
        LOG_E(NR_UP, "ue %lx drb %ld: DDDS in-sequence tracking overflow, reset\n", st->ue_id, st->drb_id);
        reset_tracking(st);
      }
    }
  }
  pthread_mutex_unlock(&ddds_lock);
}

void nr_up_du_ddds_sdu_delivered(int ue_id, int drb_id, int sdu_id)
{
  if (sdu_id < 0)
    return;
  pthread_mutex_lock(&ddds_lock);
  ddds_drb_t *st = lookup(ue_id, drb_id);
  if (st != NULL && st->is_am && st->delivered != NULL) {
    bit_set(st->delivered, sdu_id & sn_mask(st), true);
    while (st->fifo_len > 0 && bit_get(st->delivered, st->fifo[st->fifo_head])) {
      const uint32_t sn = st->fifo[st->fifo_head];
      bit_set(st->delivered, sn, false);
      st->highest_delivered = sn;
      st->has_delivered = true;
      st->fifo_head = (st->fifo_head + 1) % st->fifo_cap;
      st->fifo_len--;
    }
  }
  pthread_mutex_unlock(&ddds_lock);
}

static bool report_eq(const nr_up_du_ddds_report_t *a, const nr_up_du_ddds_report_t *b)
{
  return a->desired_buffer_size == b->desired_buffer_size && a->highest_transmitted_present == b->highest_transmitted_present
         && a->highest_transmitted_sn == b->highest_transmitted_sn && a->highest_delivered_present == b->highest_delivered_present
         && a->highest_delivered_sn == b->highest_delivered_sn;
}

bool nr_up_du_ddds_due(ue_id_t ue_id, rb_id_t drb_id, uint32_t dbs, bool force, uint64_t now_us, nr_up_du_ddds_report_t *out)
{
  DevAssert(out != NULL);
  pthread_mutex_lock(&ddds_lock);
  ddds_drb_t *st = lookup(ue_id, drb_id);
  if (st == NULL) {
    pthread_mutex_unlock(&ddds_lock);
    return false;
  }
  const nr_up_du_ddds_report_t r = {
      .desired_buffer_size = dbs,
      .highest_transmitted_present = st->has_tx,
      .highest_transmitted_sn = st->highest_tx,
      .highest_delivered_present = st->has_delivered,
      .highest_delivered_sn = st->highest_delivered,
  };
  /* TS 38.425 clause 5.4.1.1: report when the DL report NR PDCP PDU SN is delivered in sequence */
  const bool delivered_req = st->delivered_req && st->has_delivered && sn_ge(st, st->highest_delivered, st->delivered_req_sn);
  bool send = force || !st->has_last || delivered_req;
  if (!send) {
    const uint64_t elapsed_us = now_us - st->last_time_us;
    /* TS 38.425 clause 5.4.2.1: DBS 0 stops the hosting node, so report a change to or from 0 at once */
    const bool zero_edge = (dbs == 0) != (st->last.desired_buffer_size == 0);
    send = zero_edge || (!report_eq(&r, &st->last) && elapsed_us >= NR_UP_DU_DDDS_MIN_INTERVAL_MS * 1000)
           || elapsed_us >= NR_UP_DU_DDDS_FORCED_INTERVAL_MS * 1000;
  }
  if (send) {
    st->has_last = true;
    st->last = r;
    st->last_time_us = now_us;
    if (delivered_req)
      st->delivered_req = false;
    *out = r;
  }
  pthread_mutex_unlock(&ddds_lock);
  return send;
}

int nr_up_du_ddds_list_drbs(ue_id_t *ue_ids, rb_id_t *drb_ids, int max)
{
  int n = 0;
  pthread_mutex_lock(&ddds_lock);
  if (ddds_drbs.nodes != NULL) {
    hash_table_iterator_s it = hashtable_get_iterator(&ddds_drbs);
    void *data = NULL;
    while (n < max && hashtable_iterator_getnext(&it, &data)) {
      const ddds_drb_t *st = data;
      ue_ids[n] = st->ue_id;
      drb_ids[n] = st->drb_id;
      n++;
    }
  }
  pthread_mutex_unlock(&ddds_lock);
  return n;
}
