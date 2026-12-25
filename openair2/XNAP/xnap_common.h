/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#ifndef XNAP_COMMON_H_
#define XNAP_COMMON_H_

#include "tree.h"
#include <time.h>
#include "common/platform_types.h"
#include "openair2/COMMON/sctp_messages_types.h"
#include "openair2/COMMON/xnap_messages_types.h"

typedef enum {
  /* SCTP up, XnSetup in progress */
  XNAP_PEER_STATE_WAITING = 0,
  /* XnSetup exchange complete */
  XNAP_PEER_STATE_CONNECTED,
} xnap_peer_state_t;

typedef struct xnap_update_tx_s {
  struct xnap_update_tx_s *next;
  uint32_t length;
  uint8_t payload[];
} xnap_update_tx_t;

/* A peer is inserted when SCTP association is live and keyed only by assoc_id
 * and is removed from the tree the moment its association goes down. */
typedef struct xnap_peer_s {
  RB_ENTRY(xnap_peer_s) entry;
  sctp_assoc_t assoc_id;
  xnap_peer_state_t state;
  /* negotiated SCTP in-streams */
  uint16_t in_streams;
  /* negotiated SCTP out-streams */
  uint16_t out_streams;
  /* filled after Xn Setup Response */
  uint32_t remote_gnb_id;
  xnap_setup_resp_t remote_setup;
  xnap_setup_resp_t pending_setup;
  bool cell_update_pending;
  xnap_update_tx_t *update_head;
  xnap_update_tx_t *update_tail;
  time_t update_send_at;
  bool update_inflight;
} xnap_peer_t;

/* Per-local-gNB Xn state, indexed by instance number. */
typedef struct xnap_gnb_inst_s {
  /* local gNB's own identity/capabilities */
  xnap_setup_req_t setup_info;
  xnap_net_config_t net_config;
  RB_HEAD(xnap_peer_map, xnap_peer_s) peers;
} xnap_gnb_inst_t;

RB_PROTOTYPE(xnap_peer_map, xnap_peer_s, entry, xnap_peer_compare);

xnap_gnb_inst_t *xnap_get_inst(instance_t instance);

/* Lookup a connected/connecting peer by its (unique) assoc_id. */
xnap_peer_t *xnap_get_peer_by_assoc(xnap_gnb_inst_t *inst, sctp_assoc_t assoc_id);

/* Lookup a CONNECTED peer already holding remote_gnb_id, other than
 * excl_assoc_id. Used to detect a duplicate Xn association to the same
 * remote gNB, e.g. when both sides dial each other simultaneously. */
xnap_peer_t *xnap_get_connected_peer_by_remote_gnb_id(xnap_gnb_inst_t *inst, uint32_t remote_gnb_id, sctp_assoc_t excl_assoc_id);

/* Allocate a peer for a newly-up SCTP association, insert it in the tree
 * keyed by assoc_id, and return it. AssertFatal()s if assoc_id is already
 * present (would indicate an SCTP/ITTI-layer bug). */
xnap_peer_t *xnap_add_peer(instance_t instance, xnap_gnb_inst_t *inst, sctp_assoc_t assoc_id, uint16_t in_streams, uint16_t out_streams);

/* Remove and free a peer, e.g. on SCTP shutdown/close. */
void xnap_remove_peer(xnap_gnb_inst_t *inst, xnap_peer_t *peer);

void xnap_create_inst(instance_t instance, xnap_setup_req_t *setup_info, xnap_net_config_t *net_config);

#define XNAP_NON_UE_STREAM_ID 0

#endif /* XNAP_COMMON_H_ */
