/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/* F1-U DU state and trigger policy for DL DATA DELIVERY STATUS (TS 38.425 clause 5.4.2.1).
 * No GTP-U, no RLC calls: the caller reads the RLC TX space and sends the frame. */

#ifndef NR_UP_DU_DDDS_H
#define NR_UP_DU_DDDS_H

#include <stdbool.h>
#include <stdint.h>
#include "common/platform_types.h"

/* Implementation choice (TS 38.425 leaves the trigger to the corresponding node):
 * report on change at most every 5 ms, and at least every 40 ms. */
#define NR_UP_DU_DDDS_MIN_INTERVAL_MS 5u
#define NR_UP_DU_DDDS_FORCED_INTERVAL_MS 40u

/** DDDS content decided by the policy */
typedef struct {
  uint32_t desired_buffer_size;
  bool highest_transmitted_present;
  uint32_t highest_transmitted_sn;
  bool highest_delivered_present;
  uint32_t highest_delivered_sn;
} nr_up_du_ddds_report_t;

/** Start tracking a DRB. pdcp_sn_bits: 12 or 18 (DL PDCP SN length from F1AP), 0 if unknown.
 * is_am: RLC AM, so the delivered SN is tracked. Keeps the SN length of an existing entry if 0. */
void nr_up_du_ddds_add_drb(ue_id_t ue_id, rb_id_t drb_id, int pdcp_sn_bits, bool is_am);
void nr_up_du_ddds_release_drb(ue_id_t ue_id, rb_id_t drb_id);
void nr_up_du_ddds_release_ue(ue_id_t ue_id);
void nr_up_du_ddds_update_ue_id(ue_id_t old_ue_id, ue_id_t new_ue_id);

/** Read the PDCP SN from the header of a DL PDCP Data PDU. @return false if the SN length is unknown or the PDU is short */
bool nr_up_du_ddds_pdcp_sn(ue_id_t ue_id, rb_id_t drb_id, const uint8_t *pdu, int len, uint32_t *sn);

/** DL USER DATA with Report Delivered: report when this SN is delivered in sequence (TS 38.425 clause 5.4.1.1) */
void nr_up_du_ddds_report_delivered_request(ue_id_t ue_id, rb_id_t drb_id, uint32_t sn);

/** RLC hooks. sdu_id is the PDCP SN, or negative if unknown. */
void nr_up_du_ddds_sdu_transmitted(int ue_id, int drb_id, int sdu_id);
void nr_up_du_ddds_sdu_delivered(int ue_id, int drb_id, int sdu_id);

/** Decide whether a DDDS is due at monotonic wall time now_us, and fill it.
 * force: Report Polling or initial report. dbs: current RLC TX space. */
bool nr_up_du_ddds_due(ue_id_t ue_id, rb_id_t drb_id, uint32_t dbs, bool force, uint64_t now_us, nr_up_du_ddds_report_t *out);

/** Copy the tracked (ue_id, drb_id) pairs. @return number copied */
int nr_up_du_ddds_list_drbs(ue_id_t *ue_ids, rb_id_t *drb_ids, int max);

#endif /* NR_UP_DU_DDDS_H */
