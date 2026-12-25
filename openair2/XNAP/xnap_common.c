/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include <stdlib.h>
#include <string.h>
#include "xnap_common.h"
#include "lib/xnap_gNB_interface_management.h"
#include "common/openairinterface5g_limits.h"
#include "common/utils/LOG/log.h"
#include "assertions.h"

/* Single key: assoc_id. A peer only ever exists in the tree while its SCTP
 * association is up, so assoc_id is always valid here. */
int xnap_peer_compare(struct xnap_peer_s *p1, struct xnap_peer_s *p2)
{
  if (p1->assoc_id < p2->assoc_id) return -1;
  if (p1->assoc_id > p2->assoc_id) return  1;
  return 0;
}

RB_GENERATE(xnap_peer_map, xnap_peer_s, entry, xnap_peer_compare);

static xnap_gnb_inst_t *xnap_inst[NUMBER_OF_gNB_MAX] = {0};

xnap_gnb_inst_t *xnap_get_inst(instance_t instance)
{
  AssertFatal(instance < sizeofArray(xnap_inst), "instance %ld exceeds limit\n", instance);
  return xnap_inst[instance];
}

xnap_peer_t *xnap_get_peer_by_assoc(xnap_gnb_inst_t *inst, sctp_assoc_t assoc_id)
{
  xnap_peer_t temp = {.assoc_id = assoc_id};
  return RB_FIND(xnap_peer_map, &inst->peers, &temp);
}

xnap_peer_t *xnap_get_connected_peer_by_remote_gnb_id(xnap_gnb_inst_t *inst, uint32_t remote_gnb_id, sctp_assoc_t excl_assoc_id)
{
  xnap_peer_t *p;
  RB_FOREACH(p, xnap_peer_map, &inst->peers) {
    if (p->assoc_id != excl_assoc_id && p->state == XNAP_PEER_STATE_CONNECTED && p->remote_gnb_id == remote_gnb_id)
      return p;
  }
  return NULL;
}

xnap_peer_t *xnap_add_peer(instance_t instance, xnap_gnb_inst_t *inst, sctp_assoc_t assoc_id, uint16_t in_streams, uint16_t out_streams)
{
  xnap_peer_t *peer = calloc_or_fail(1, sizeof(*peer));
  peer->assoc_id = assoc_id;
  peer->state = XNAP_PEER_STATE_WAITING;
  peer->in_streams = in_streams;
  peer->out_streams = out_streams;

  xnap_peer_t *dup = RB_INSERT(xnap_peer_map, &inst->peers, peer);
  AssertFatal(dup == NULL, "[gNB %ld] duplicate Xn peer for assoc_id %d\n", instance, assoc_id);

  return peer;
}

void xnap_remove_peer(xnap_gnb_inst_t *inst, xnap_peer_t *peer)
{
  RB_REMOVE(xnap_peer_map, &inst->peers, peer);
  free_xnap_setup_response(&peer->remote_setup);
  free_xnap_setup_response(&peer->pending_setup);
  while (peer->update_head) {
    xnap_update_tx_t *update = peer->update_head;
    peer->update_head = update->next;
    free(update);
  }
  free(peer);
}

void xnap_create_inst(instance_t instance, xnap_setup_req_t *setup_info, xnap_net_config_t *net_config)
{
  AssertFatal(instance < sizeofArray(xnap_inst), "instance %ld exceeds limit\n", instance);
  AssertFatal(xnap_inst[instance] == NULL, "Double call to Xn instance %ld\n", instance);

  xnap_gnb_inst_t *inst = calloc_or_fail(1, sizeof(*inst));

  inst->setup_info = *setup_info;
  inst->net_config = *net_config;

  RB_INIT(&inst->peers);

  xnap_inst[instance] = inst;

  LOG_I(XNAP, "Created Xn instance %ld (gNB_id 0x%x) with %u candidate(s)\n",
        instance, inst->setup_info.gNB_id, inst->net_config.nb_of_candidate_gNBs);
}
