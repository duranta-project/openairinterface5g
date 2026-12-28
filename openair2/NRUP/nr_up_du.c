/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "nr_up_du.h"
#include "nr_up_du_ddds.h"

#include <stdlib.h>
#include <time.h>

#include <openair3/ocp-gtpu/gtp_itf.h>

#include "assertions.h"
#include "common/openairinterface5g_limits.h"
#include "common/utils/LOG/log.h"
#include "common/utils/utils.h"
#include "openair2/F1AP/f1ap_common.h"
#include "openair2/LAYER2/nr_rlc/nr_rlc_oai_api.h"

/** Monotonic wall time in us. The NR-U ms ticks come back to back after a late tick, so they cannot bound the report interval. */
static uint64_t nr_up_du_wall_time_us(void)
{
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (uint64_t)t.tv_sec * 1000000 + t.tv_nsec / 1000;
}

/** @brief F1-U TX toward the CU: UL G-PDU and/or DDDS when the policy requires it (TS 38.425 clause 5.4.2.1) */
static void nr_up_du_send(ue_id_t ue_id, rb_id_t drb_id, uint32_t space, bool force, uint8_t *buf, size_t len)
{
  nr_up_du_ddds_report_t r = {0};
  const bool report = nr_up_du_ddds_due(ue_id, drb_id, space, force, nr_up_du_wall_time_us(), &r);
  if (!report && len == 0)
    return;
  const f1ap_cudu_inst_t *inst = getCxt(0);
  if (inst == NULL || inst->gtpInst < 0) {
    LOG_W(NR_UP, "%s(): no F1-U GTP instance for ue %lx drb %ld\n", __func__, ue_id, drb_id);
    return;
  }
  /* TS 38.425 clause 5.5.2.2: the SN fields are present only once known (clause 5.4.2.1) */
  gtpv1uSendDirectWithDdds(inst->gtpInst,
                           ue_id,
                           drb_id,
                           buf,
                           len,
                           report,
                           r.desired_buffer_size,
                           report && r.highest_transmitted_present ? (int32_t)r.highest_transmitted_sn : -1,
                           report && r.highest_delivered_present ? (int32_t)r.highest_delivered_sn : -1);
}

/** @return RLC TX space of the DRB in bytes, 0 if the DRB is not in RLC */
static uint32_t nr_up_du_rlc_tx_space(ue_id_t ue_id, rb_id_t drb_id)
{
  const logical_chan_id_t lcid = nr_rlc_get_lcid_from_rb(ue_id, false, drb_id);
  if (lcid == 0)
    return 0;
  const int tx_space = nr_rlc_get_available_tx_space(ue_id, lcid);
  return tx_space > 0 ? tx_space : 0;
}

/** @brief F1-U UL: send G-PDU, piggyback DDDS when policy requires (TS 38.425 clause 5.4.2.1) */
static void nr_up_f1u_ddds_user_data(protocol_ctxt_t *ctxt,
                                     ue_id_t rlc_ue_id,
                                     rb_id_t drb_id,
                                     uint8_t *buf,
                                     size_t len,
                                     int tx_space)
{
  UNUSED(ctxt);
  nr_up_du_send(rlc_ue_id, drb_id, tx_space > 0 ? tx_space : 0, false, buf, len);
}

/** @brief Autonomous DDDS (TS 38.425 clause 5.4.2.1): evaluate each F1-U DRB on every tick; the policy applies the intervals */
static void nr_up_du_periodic(uint64_t now)
{
  UNUSED(now);
  ue_id_t ue_ids[MAX_MOBILES_PER_GNB * MAX_DRBS_PER_UE];
  rb_id_t drb_ids[MAX_MOBILES_PER_GNB * MAX_DRBS_PER_UE];
  const int n = nr_up_du_ddds_list_drbs(ue_ids, drb_ids, sizeofArray(ue_ids));
  for (int i = 0; i < n; i++)
    nr_up_du_send(ue_ids[i], drb_ids[i], nr_up_du_rlc_tx_space(ue_ids[i], drb_ids[i]), false, NULL, 0);
}

void nr_up_init_du(nr_up_if_t *iface)
{
  DevAssert(iface != NULL);
  nr_up_manager_init();
  iface->dds_user_data = nr_up_f1u_ddds_user_data;
  iface->periodic = nr_up_du_periodic;
  nr_rlc_set_drb_sdu_hooks(nr_up_du_ddds_sdu_transmitted, nr_up_du_ddds_sdu_delivered);
}

/** @brief TS 38.425 clause 5.4.2.1 initial DDDS after F1-U DRB is up */
void nr_up_du_initial_ddds(ue_id_t ue_id, rb_id_t drb_id)
{
  nr_up_du_send(ue_id, drb_id, nr_up_du_rlc_tx_space(ue_id, drb_id), true, NULL, 0);
}

/** @brief F1-U DL USER DATA RX (former DURecvCb): deliver to RLC and maybe send DDDS.
 * muiP carries the DL report NR PDCP PDU SN when GTPU_MUI_REPORT_DELIVERED is set. */
bool nr_up_f1u_dl_user_data_recv(protocol_ctxt_t *ctxt_pP,
                                 const srb_flag_t srb_flagP,
                                 const rb_id_t rb_idP,
                                 const mui_t muiP,
                                 const confirm_t confirmP,
                                 const sdu_size_t sdu_buffer_sizeP,
                                 unsigned char *const sdu_buffer_pP,
                                 const pdcp_transmission_mode_t modeP,
                                 const uint32_t *sourceL2Id,
                                 const uint32_t *destinationL2Id,
                                 bool is_poll)
{
  UNUSED(confirmP);
  UNUSED(modeP);
  UNUSED(sourceL2Id);
  UNUSED(destinationL2Id);

  const ue_id_t ue_id = ctxt_pP->rntiMaybeUEid;
  if (muiP & GTPU_MUI_REPORT_DELIVERED)
    nr_up_du_ddds_report_delivered_request(ue_id, rb_idP, muiP & ~GTPU_MUI_REPORT_DELIVERED);

  uint8_t *sdu = NULL;
  /* RLC SDU id: the PDCP SN, reported back by the RLC hooks; all ones if unknown */
  mui_t sdu_id = (mui_t)-1;

  if (sdu_buffer_sizeP > 0) {
    uint32_t sn;
    if (nr_up_du_ddds_pdcp_sn(ue_id, rb_idP, sdu_buffer_pP, sdu_buffer_sizeP, &sn))
      sdu_id = sn;
    /* Buffer comes from GTP-U thread: copy before RLC enqueue */
    sdu = malloc16(sdu_buffer_sizeP);
    memcpy(sdu, sdu_buffer_pP, sdu_buffer_sizeP);
  } else if (!is_poll) {
    return true; // bogus packet without data nor poll
  }

  /* PDU: enqueue. NULL/0: DBS refresh only (same as mono RLC queue). */
  const int dbs = nr_rlc_data_req(ctxt_pP, srb_flagP, rb_idP, sdu_id, sdu_buffer_sizeP, sdu);
  nr_up_du_send(ue_id, rb_idP, dbs >= 0 ? (uint32_t)dbs : 0, is_poll, NULL, 0);
  return true;
}
