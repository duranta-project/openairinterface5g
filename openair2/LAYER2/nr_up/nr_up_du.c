/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "nr_up_du.h"

#include <stdlib.h>

#include <openair3/ocp-gtpu/gtp_itf.h>

#include "assertions.h"
#include "common/utils/LOG/log.h"
#include "common/utils/utils.h"
#include "openair2/F1AP/f1ap_common.h"
#include "openair2/LAYER2/nr_rlc/nr_rlc_oai_api.h"
#include "openair2/LAYER2/nr_l2_pool/nr_l2_pool.h"

/** @brief F1-U UL: send G-PDU, piggyback DDDS when policy requires (TS 38.425 clause 5.4.2.1) */
static void nr_up_f1u_ddds_user_data(protocol_ctxt_t *ctxt, ue_id_t rlc_ue_id, rb_id_t drb_id, pkt_t *sdu, int tx_space)
{
  UNUSED(ctxt);
  uint32_t space = 0;
  if (tx_space > 0)
    space = tx_space;
  nr_up_data_delivery_status(rlc_ue_id, drb_id, space, false, pkt_data(sdu), pkt_len(sdu));
  pkt_free(sdu);
}

/** @brief F1-U TX: G-PDU and/or DDDS (piggyback, TS 38.425 clause 5.4.2.1) */
static void nr_up_f1u_ddds(const nr_up_data_delivery_status_req_t *req)
{
  DevAssert(req);
  const f1ap_cudu_inst_t *inst = getCxt(0);
  if (inst == NULL || inst->gtpInst < 0) {
    LOG_W(NR_UP, "%s(): no F1-U GTP instance for ue %lx drb %ld\n", __func__, req->ue_id, req->drb_id);
    return;
  }
  gtpv1uSendDirect(inst->gtpInst,
                   req->ue_id,
                   req->drb_id,
                   req->pdu.buf,
                   req->pdu.len,
                   false,
                   false,
                   req->report_dds,
                   req->desired_buffer_size);
}

void nr_up_init_du(nr_up_if_t *iface)
{
  DevAssert(iface != NULL);
  nr_up_manager_init();
  iface->data_delivery_status = nr_up_f1u_ddds;
  iface->dds_user_data = nr_up_f1u_ddds_user_data;
}

/** @brief TS 38.425 clause 5.4.2.1 initial DDDS after F1-U DRB is up */
void nr_up_du_initial_ddds(ue_id_t ue_id, rb_id_t drb_id)
{
  const logical_chan_id_t lcid = nr_rlc_get_lcid_from_rb(ue_id, false, drb_id);
  uint32_t space = 0;
  if (lcid != 0) {
    const int tx_space = nr_rlc_get_available_tx_space(ue_id, lcid);
    if (tx_space > 0)
      space = tx_space;
  }
  nr_up_data_delivery_status(ue_id, drb_id, space, false, NULL, 0);
}

/** @brief F1-U DL USER DATA RX (former DURecvCb): deliver to RLC and maybe send DDS */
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
  pkt_t *sdu = NULL;

  if (sdu_buffer_sizeP > 0) {
    /* Buffer comes from GTP-U thread: copy before RLC enqueue */
    sdu = pkt_copy_in(nr_l2_pool(srb_flagP), 0, sdu_buffer_pP, sdu_buffer_sizeP);
    if (sdu == NULL) {
      LOG_E(NR_UP, "UE %lx DRB %ld: no packet buffer for %d B, drop\n", ue_id, rb_idP, sdu_buffer_sizeP);
      return true;
    }
  } else if (!is_poll) {
    return true; // bogus packet without data nor poll
  }

  /* PDU: enqueue. NULL/0: DBS refresh only (same as mono RLC queue). */
  const int dbs = nr_rlc_data_req(ctxt_pP, srb_flagP, rb_idP, muiP, sdu);
  const uint32_t space = dbs >= 0 ? (uint32_t)dbs : 0;

  nr_up_data_delivery_status(ue_id, rb_idP, space, is_poll, NULL, 0);
  return true;
}
