/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/*
 * \brief xnap interface handler procedures for gNB
 */

#include "xnap_gNB_interface_management.h"
#include "xnap_lib_common.h"
#include "XNAP_ServedCellsToUpdate-NR.h"
#include "XNAP_ServedCells-ToModify-NR.h"
#include "XNAP_ServedCells-ToModify-NR-Item.h"
#include "XNAP_NRModeInfoTDD.h"
#include "XNAP_NRFrequencyBandItem.h"
#include "XNAP_RespondingNodeTypeConfigUpdateAck-gNB.h"
#include "XNAP_ProtocolIE-Container.h"

/* TAI Support List (TS 38.423 9.2.3.20), used by Xn Setup and NG-RAN node Configuration Update */
static void encode_tai_support_list(XNAP_TAISupport_List_t *out, int num_tai, const xnap_tai_support_t *tai_support)
{
  for (int i = 0; i < num_tai; i++) {
    asn1cSequenceAdd(out->list, XNAP_TAISupport_Item_t, taiItem);
    INT24_TO_OCTET_STRING(tai_support[i].tac, &taiItem->tac);

    for (int j = 0; j < tai_support[i].num_plmn; j++) {
      const xnap_plmn_support_t *plmn = &tai_support[i].plmn_support[j];
      asn1cSequenceAdd(taiItem->broadcastPLMNs.list, XNAP_BroadcastPLMNinTAISupport_Item_t, plmnItem);
      MCC_MNC_TO_PLMNID(plmn->plmn.mcc, plmn->plmn.mnc, plmn->plmn.mnc_digit_length, &plmnItem->plmn_id);

      for (int k = 0; k < plmn->num_nssai; k++) {
        asn1cSequenceAdd(plmnItem->tAISliceSupport_List.list, XNAP_S_NSSAI_t, nssai);
        INT8_TO_OCTET_STRING(plmn->nssai[k].sst, &nssai->sst);
        if (plmn->nssai[k].sd) {
          asn1cCalloc(nssai->sd, sd);
          INT24_TO_OCTET_STRING(plmn->nssai[k].sd, sd);
        }
      }
    }
  }
}

static void decode_tai_support_list(const XNAP_TAISupport_List_t *in, uint16_t *num_tai, xnap_tai_support_t **tai_support)
{
  *num_tai = in->list.count;
  *tai_support = calloc_or_fail(*num_tai, sizeof(**tai_support));
  for (int m = 0; m < *num_tai; m++) {
    const XNAP_TAISupport_Item_t *tai_item = in->list.array[m];
    xnap_tai_support_t *tai = &(*tai_support)[m];
    OCTET_STRING_TO_INT24(&tai_item->tac, tai->tac);
    tai->num_plmn = tai_item->broadcastPLMNs.list.count;
    tai->plmn_support = calloc_or_fail(tai->num_plmn, sizeof(*tai->plmn_support));
    for (int j = 0; j < tai->num_plmn; j++) {
      const XNAP_BroadcastPLMNinTAISupport_Item_t *plmn_item = tai_item->broadcastPLMNs.list.array[j];
      xnap_plmn_support_t *plmn = &tai->plmn_support[j];
      PLMNID_TO_MCC_MNC(&plmn_item->plmn_id, plmn->plmn.mcc, plmn->plmn.mnc, plmn->plmn.mnc_digit_length);
      plmn->num_nssai = plmn_item->tAISliceSupport_List.list.count;
      plmn->nssai = calloc_or_fail(plmn->num_nssai, sizeof(*plmn->nssai));
      for (int k = 0; k < plmn->num_nssai; k++) {
        OCTET_STRING_TO_INT8(&plmn_item->tAISliceSupport_List.list.array[k]->sst, plmn->nssai[k].sst);
        if (plmn_item->tAISliceSupport_List.list.array[k]->sd) {
          OCTET_STRING_TO_INT24(plmn_item->tAISliceSupport_List.list.array[k]->sd, plmn->nssai[k].sd);
        }
      }
    }
  }
}

/* AMF Region Information (TS 38.423 9.2.3.83) */
static void encode_amf_region_info(XNAP_AMF_Region_Information_t *out,
                                   int num_amf_regions,
                                   const xnap_amf_region_info_t *amf_regions)
{
  for (int i = 0; i < num_amf_regions; i++) {
    const xnap_amf_region_info_t *amf = &amf_regions[i];
    asn1cSequenceAdd(out->list, XNAP_GlobalAMF_Region_Information_t, amfItem);
    MCC_MNC_TO_PLMNID(amf->plmn.mcc, amf->plmn.mnc, amf->plmn.mnc_digit_length, &amfItem->plmn_ID);
    AMF_REGION_TO_BIT_STRING(amf->amf_region_id, &amfItem->amf_region_id);
  }
}

static void decode_amf_region_info(const XNAP_AMF_Region_Information_t *in,
                                   uint8_t *num_amf_regions,
                                   xnap_amf_region_info_t **amf_regions)
{
  *num_amf_regions = in->list.count;
  *amf_regions = calloc_or_fail(*num_amf_regions, sizeof(**amf_regions));
  for (int a = 0; a < *num_amf_regions; a++) {
    const XNAP_GlobalAMF_Region_Information_t *amf = in->list.array[a];
    PLMNID_TO_MCC_MNC(&amf->plmn_ID,
                      (*amf_regions)[a].plmn.mcc,
                      (*amf_regions)[a].plmn.mnc,
                      (*amf_regions)[a].plmn.mnc_digit_length);
    (*amf_regions)[a].amf_region_id = BIT_STRING_to_uint8(&amf->amf_region_id);
  }
}

/**
 * @brief XnAP Setup Request encoding
 */
XNAP_XnAP_PDU_t *encode_xn_setup_request(const xnap_setup_req_t *msg)
{
  XNAP_XnAP_PDU_t *pdu = calloc_or_fail(1, sizeof(*pdu));

  /* PDU type */
  pdu->present = XNAP_XnAP_PDU_PR_initiatingMessage;
  asn1cCalloc(pdu->choice.initiatingMessage, initMsg);
  initMsg->procedureCode = XNAP_ProcedureCode_id_xnSetup;
  initMsg->criticality = XNAP_Criticality_reject;
  initMsg->value.present = XNAP_InitiatingMessage__value_PR_XnSetupRequest;

  XNAP_XnSetupRequest_t *out = &initMsg->value.choice.XnSetupRequest;

  /* Global NG-RAN Node ID (M) */
  asn1cSequenceAdd(out->protocolIEs.list, XNAP_XnSetupRequest_IEs_t, ieC1);
  ieC1->id = XNAP_ProtocolIE_ID_id_GlobalNG_RAN_node_ID;
  ieC1->criticality = XNAP_Criticality_reject;
  ieC1->value.present = XNAP_XnSetupRequest_IEs__value_PR_GlobalNG_RANNode_ID;

  XNAP_GlobalNG_RANNode_ID_t *global = &ieC1->value.choice.GlobalNG_RANNode_ID;
  global->present = XNAP_GlobalNG_RANNode_ID_PR_gNB;
  asn1cCalloc(global->choice.gNB, gnb);

  MCC_MNC_TO_PLMNID(msg->plmn.mcc, msg->plmn.mnc, msg->plmn.mnc_digit_length, &gnb->plmn_id);
  gnb->gnb_id.present = XNAP_GNB_ID_Choice_PR_gnb_ID;
  MACRO_GNB_ID_TO_BIT_STRING(msg->gNB_id, &gnb->gnb_id.choice.gnb_ID);

  /* TAI Support List (M) */
  asn1cSequenceAdd(out->protocolIEs.list, XNAP_XnSetupRequest_IEs_t, ieC2);
  ieC2->id = XNAP_ProtocolIE_ID_id_TAISupport_list;
  ieC2->criticality = XNAP_Criticality_reject;
  ieC2->value.present = XNAP_XnSetupRequest_IEs__value_PR_TAISupport_List;

  encode_tai_support_list(&ieC2->value.choice.TAISupport_List, msg->num_tai, msg->tai_support);

  /* AMF Region Information (M) */
  asn1cSequenceAdd(out->protocolIEs.list, XNAP_XnSetupRequest_IEs_t, ieC3);
  ieC3->id = XNAP_ProtocolIE_ID_id_AMF_Region_Information;
  ieC3->criticality = XNAP_Criticality_reject;
  ieC3->value.present = XNAP_XnSetupRequest_IEs__value_PR_AMF_Region_Information;

  encode_amf_region_info(&ieC3->value.choice.AMF_Region_Information, msg->num_amf_regions, msg->amf_region_info);

  return pdu;
}

/**
 * @brief XnAP Setup Request decoding
 */
bool decode_xn_setup_request(xnap_setup_req_t *out, const XNAP_XnAP_PDU_t *pdu)
{
  /* Check presence of message type */
  _EQ_CHECK_INT(pdu->present, XNAP_XnAP_PDU_PR_initiatingMessage);
  AssertError(pdu->choice.initiatingMessage != NULL, return false, "pdu->choice.initiatingMessage is NULL");
  _EQ_CHECK_LONG(pdu->choice.initiatingMessage->procedureCode, XNAP_ProcedureCode_id_xnSetup);
  _EQ_CHECK_INT(pdu->choice.initiatingMessage->value.present, XNAP_InitiatingMessage__value_PR_XnSetupRequest);
  /* XnSetupRequest container */
  XNAP_XnSetupRequest_t *in = &pdu->choice.initiatingMessage->value.choice.XnSetupRequest;

  XNAP_XnSetupRequest_IEs_t *ie;
  /* Check presence of mandatory IEs */
  XNAP_LIB_FIND_IE(XNAP_XnSetupRequest_IEs_t, ie, &in->protocolIEs.list, XNAP_ProtocolIE_ID_id_GlobalNG_RAN_node_ID, true);
  XNAP_LIB_FIND_IE(XNAP_XnSetupRequest_IEs_t, ie, &in->protocolIEs.list, XNAP_ProtocolIE_ID_id_TAISupport_list, true);
  XNAP_LIB_FIND_IE(XNAP_XnSetupRequest_IEs_t, ie, &in->protocolIEs.list, XNAP_ProtocolIE_ID_id_AMF_Region_Information, true);

  /* Loop over all IEs */
  for (int i = 0; i < in->protocolIEs.list.count; i++) {
    AssertError(in->protocolIEs.list.array[i] != NULL, return false, "protocolIEs.list.array[i] is NULL");
    ie = in->protocolIEs.list.array[i];
    switch (ie->id) {
      case XNAP_ProtocolIE_ID_id_GlobalNG_RAN_node_ID: {
        /* Global NG-RAN Node ID (M) */
        _EQ_CHECK_INT(ie->value.present, XNAP_XnSetupRequest_IEs__value_PR_GlobalNG_RANNode_ID);
        XNAP_GlobalNG_RANNode_ID_t *global_id = &ie->value.choice.GlobalNG_RANNode_ID;
        AssertError(global_id->present == XNAP_GlobalNG_RANNode_ID_PR_gNB, return false, "Only gNB supported");
        AssertError(global_id->choice.gNB != NULL, return false, "gNB is NULL");
        /* Decode PLMN */
        PLMNID_TO_MCC_MNC(&global_id->choice.gNB->plmn_id,
                          out->plmn.mcc,
                          out->plmn.mnc,
                          out->plmn.mnc_digit_length);
        /* Decode gNB ID */
        AssertError(global_id->choice.gNB->gnb_id.present == XNAP_GNB_ID_Choice_PR_gnb_ID, return false, "Unsupported gNB ID choice");
        MACRO_BIT_STRING_TO_GNB_ID(&global_id->choice.gNB->gnb_id.choice.gnb_ID, out->gNB_id);
      } break;

      case XNAP_ProtocolIE_ID_id_TAISupport_list: {
        /* TAI Support List (M) */
        _EQ_CHECK_INT(ie->value.present, XNAP_XnSetupRequest_IEs__value_PR_TAISupport_List);
        decode_tai_support_list(&ie->value.choice.TAISupport_List, &out->num_tai, &out->tai_support);
      } break;

      case XNAP_ProtocolIE_ID_id_AMF_Region_Information: {
        /* AMF Region Information (M) */
        _EQ_CHECK_INT(ie->value.present, XNAP_XnSetupRequest_IEs__value_PR_AMF_Region_Information);
        decode_amf_region_info(&ie->value.choice.AMF_Region_Information, &out->num_amf_regions, &out->amf_region_info);
      } break;

      default:
        AssertError(0, return false, "Unknown XnAP IE id %ld\n", ie->id);
        break;
    }
  }
  return true;
}

/**
 * @brief XnAP Setup Request main equality check
 */
bool eq_xnap_setup_request(const xnap_setup_req_t *a, const xnap_setup_req_t *b)
{
  _EQ_CHECK_UINT32(a->gNB_id, b->gNB_id);
  if (!eq_xnap_plmn(&a->plmn, &b->plmn)) return false;

  _EQ_CHECK_INT(a->num_tai, b->num_tai);
  for (int i = 0; i < a->num_tai; i++) {
    if (!eq_xnap_tai_support(&a->tai_support[i], &b->tai_support[i]))
      return false;
  }

  _EQ_CHECK_INT(a->num_amf_regions, b->num_amf_regions);
  for (int i = 0; i < a->num_amf_regions; i++) {
    if (!eq_xnap_plmn(&a->amf_region_info[i].plmn, &b->amf_region_info[i].plmn))
      return false;
    _EQ_CHECK_INT(a->amf_region_info[i].amf_region_id, b->amf_region_info[i].amf_region_id);
  }

  return true;
}

static void free_xnap_plmn_support(xnap_plmn_support_t *plmn_support, uint8_t num_plmn)
{
  if (!plmn_support) return;
  for (int i = 0; i < num_plmn; i++) {
    free(plmn_support[i].nssai);
  }
  free(plmn_support);
}

static void free_xnap_tai_support(xnap_tai_support_t *tai_support, uint16_t num_tai)
{
  if (!tai_support) return;
  for (int i = 0; i < num_tai; i++) {
    free_xnap_plmn_support(tai_support[i].plmn_support,
                           tai_support[i].num_plmn);
  }
  free(tai_support);
}

/**
 * @brief XnAP Setup Request memory management
 */
void free_xnap_setup_request(const xnap_setup_req_t *msg)
{
  DevAssert(msg != NULL);
  free_xnap_tai_support(msg->tai_support, msg->num_tai);
  free(msg->amf_region_info);
}

/**
 * @brief XnAP Setup Response encoding
 */
XNAP_XnAP_PDU_t *encode_xn_setup_response(const xnap_setup_resp_t *resp)
{
  XNAP_XnAP_PDU_t *pdu = calloc_or_fail(1, sizeof(*pdu));

  /* PDU type */
  pdu->present = XNAP_XnAP_PDU_PR_successfulOutcome;
  asn1cCalloc(pdu->choice.successfulOutcome, succMsg);
  succMsg->procedureCode = XNAP_ProcedureCode_id_xnSetup;
  succMsg->criticality = XNAP_Criticality_reject;
  succMsg->value.present = XNAP_SuccessfulOutcome__value_PR_XnSetupResponse;

  XNAP_XnSetupResponse_t *out = &succMsg->value.choice.XnSetupResponse;

  /* Global NG-RAN Node ID (M) */
  asn1cSequenceAdd(out->protocolIEs.list, XNAP_XnSetupResponse_IEs_t, ie1);
  ie1->id = XNAP_ProtocolIE_ID_id_GlobalNG_RAN_node_ID;
  ie1->criticality = XNAP_Criticality_reject;
  ie1->value.present = XNAP_XnSetupResponse_IEs__value_PR_GlobalNG_RANNode_ID;

  XNAP_GlobalNG_RANNode_ID_t *global = &ie1->value.choice.GlobalNG_RANNode_ID;
  global->present = XNAP_GlobalNG_RANNode_ID_PR_gNB;
  asn1cCalloc(global->choice.gNB, gnb);

  MCC_MNC_TO_PLMNID(resp->plmn.mcc, resp->plmn.mnc, resp->plmn.mnc_digit_length, &gnb->plmn_id);
  gnb->gnb_id.present = XNAP_GNB_ID_Choice_PR_gnb_ID;
  MACRO_GNB_ID_TO_BIT_STRING(resp->gNB_id, &gnb->gnb_id.choice.gnb_ID);

  /* TAI Support List (M) */
  asn1cSequenceAdd(out->protocolIEs.list, XNAP_XnSetupResponse_IEs_t, ie2);
  ie2->id = XNAP_ProtocolIE_ID_id_TAISupport_list;
  ie2->criticality = XNAP_Criticality_reject;
  ie2->value.present = XNAP_XnSetupResponse_IEs__value_PR_TAISupport_List;

  encode_tai_support_list(&ie2->value.choice.TAISupport_List, resp->num_tai, resp->tai_support);
  if (resp->num_amf_regions) {
    asn1cSequenceAdd(out->protocolIEs.list, XNAP_XnSetupResponse_IEs_t, ie);
    ie->id = XNAP_ProtocolIE_ID_id_AMF_Region_Information;
    ie->criticality = XNAP_Criticality_reject;
    ie->value.present = XNAP_XnSetupResponse_IEs__value_PR_AMF_Region_Information;
    encode_amf_region_info(&ie->value.choice.AMF_Region_Information, resp->num_amf_regions, resp->amf_region_info);
  }

  return pdu;
}

/**
 * @brief XnAP Setup Response decoding
 */
bool decode_xn_setup_response(xnap_setup_resp_t *out, const XNAP_XnAP_PDU_t *pdu)
{
  /* Check presence of message type */
  _EQ_CHECK_INT(pdu->present, XNAP_XnAP_PDU_PR_successfulOutcome);
  AssertError(pdu->choice.successfulOutcome != NULL, return false, "successfulOutcome is NULL");
  _EQ_CHECK_LONG(pdu->choice.successfulOutcome->procedureCode, XNAP_ProcedureCode_id_xnSetup);
  _EQ_CHECK_INT(pdu->choice.successfulOutcome->value.present, XNAP_SuccessfulOutcome__value_PR_XnSetupResponse);

  /* XnSetupResponse container */
  XNAP_XnSetupResponse_t *in = &pdu->choice.successfulOutcome->value.choice.XnSetupResponse;
  XNAP_XnSetupResponse_IEs_t *ie;

  /* Check presence of mandatory IEs */
  XNAP_LIB_FIND_IE(XNAP_XnSetupResponse_IEs_t, ie, &in->protocolIEs.list, XNAP_ProtocolIE_ID_id_GlobalNG_RAN_node_ID, true);
  XNAP_LIB_FIND_IE(XNAP_XnSetupResponse_IEs_t, ie, &in->protocolIEs.list, XNAP_ProtocolIE_ID_id_TAISupport_list, true);

  /* Loop over all IEs */
  for (int i = 0; i < in->protocolIEs.list.count; i++) {
    AssertError(in->protocolIEs.list.array[i] != NULL, return false, "protocolIEs.list.array[i] is NULL");
    ie = in->protocolIEs.list.array[i];

    switch (ie->id) {

      case XNAP_ProtocolIE_ID_id_GlobalNG_RAN_node_ID: {
        _EQ_CHECK_INT(ie->value.present, XNAP_XnSetupResponse_IEs__value_PR_GlobalNG_RANNode_ID);
        XNAP_GlobalNG_RANNode_ID_t *global = &ie->value.choice.GlobalNG_RANNode_ID;
        AssertError(global->present == XNAP_GlobalNG_RANNode_ID_PR_gNB, return false, "Only gNB supported");
        AssertError(global->choice.gNB != NULL, return false, "gNB is NULL");

        PLMNID_TO_MCC_MNC(&global->choice.gNB->plmn_id, out->plmn.mcc, out->plmn.mnc, out->plmn.mnc_digit_length);
        AssertError(global->choice.gNB->gnb_id.present == XNAP_GNB_ID_Choice_PR_gnb_ID, return false, "Unsupported gNB ID");
        MACRO_BIT_STRING_TO_GNB_ID(&global->choice.gNB->gnb_id.choice.gnb_ID, out->gNB_id);
      } break;

      case XNAP_ProtocolIE_ID_id_TAISupport_list: {
        _EQ_CHECK_INT(ie->value.present, XNAP_XnSetupResponse_IEs__value_PR_TAISupport_List);
        decode_tai_support_list(&ie->value.choice.TAISupport_List, &out->num_tai, &out->tai_support);
      } break;

      case XNAP_ProtocolIE_ID_id_AMF_Region_Information:
        _EQ_CHECK_INT(ie->value.present, XNAP_XnSetupResponse_IEs__value_PR_AMF_Region_Information);
        decode_amf_region_info(&ie->value.choice.AMF_Region_Information, &out->num_amf_regions, &out->amf_region_info);
        break;

      default:
        AssertError(0, return false, "Unknown XnAP IE id %ld\n", ie->id);
        break;
    }
  }
  return true;
}

/**
 * @brief XnAP Setup Response main equality check
 */
bool eq_xnap_setup_response(const xnap_setup_resp_t *a, const xnap_setup_resp_t *b)
{
  _EQ_CHECK_UINT32(a->gNB_id, b->gNB_id);
  if (!eq_xnap_plmn(&a->plmn, &b->plmn)) return false;

  _EQ_CHECK_INT(a->num_tai, b->num_tai);
  for (int i = 0; i < a->num_tai; i++) {
    if (!eq_xnap_tai_support(&a->tai_support[i], &b->tai_support[i]))
      return false;
  }

  return true;
}

/**
 * @brief XnAP Setup Response memory management
 */
void free_xnap_setup_response(const xnap_setup_resp_t *msg)
{
  DevAssert(msg != NULL);
  free_xnap_tai_support(msg->tai_support, msg->num_tai);
  free(msg->amf_region_info);
}

/**
 * @brief XnAP Setup Failure encoding
 */
XNAP_XnAP_PDU_t *encode_xn_setup_failure(const xnap_setup_failure_t *fail)
{
  XNAP_XnAP_PDU_t *pdu = calloc_or_fail(1, sizeof(*pdu));

  /* Message type */
  pdu->present = XNAP_XnAP_PDU_PR_unsuccessfulOutcome;
  asn1cCalloc(pdu->choice.unsuccessfulOutcome, failMsg);
  failMsg->procedureCode = XNAP_ProcedureCode_id_xnSetup;
  failMsg->criticality = XNAP_Criticality_reject;
  failMsg->value.present = XNAP_UnsuccessfulOutcome__value_PR_XnSetupFailure;

  XNAP_XnSetupFailure_t *out = &failMsg->value.choice.XnSetupFailure;

  /* Cause (M) */
  asn1cSequenceAdd(out->protocolIEs.list, XNAP_XnSetupFailure_IEs_t, ie1);
  ie1->id = XNAP_ProtocolIE_ID_id_Cause;
  ie1->criticality = XNAP_Criticality_ignore;
  ie1->value.present = XNAP_XnSetupFailure_IEs__value_PR_Cause;
  xnap_gNB_set_cause(&ie1->value.choice.Cause, &fail->cause);
  
  return pdu;
}

/**
 * @brief XnAP Setup Failure decoding
 */
bool decode_xn_setup_failure(xnap_setup_failure_t *out, const XNAP_XnAP_PDU_t *pdu)
{
  /* Check message type */
  _EQ_CHECK_INT(pdu->present, XNAP_XnAP_PDU_PR_unsuccessfulOutcome);
  AssertError(pdu->choice.unsuccessfulOutcome != NULL, return false, "unsuccessfulOutcome is NULL");
  _EQ_CHECK_LONG(pdu->choice.unsuccessfulOutcome->procedureCode, XNAP_ProcedureCode_id_xnSetup);
  _EQ_CHECK_INT(pdu->choice.unsuccessfulOutcome->value.present, XNAP_UnsuccessfulOutcome__value_PR_XnSetupFailure);

  /* XnSetupFailure container */
  XNAP_XnSetupFailure_t *in = &pdu->choice.unsuccessfulOutcome->value.choice.XnSetupFailure;
  XNAP_XnSetupFailure_IEs_t *ie;

  /* Check presence of mandatory IE */
  XNAP_LIB_FIND_IE(XNAP_XnSetupFailure_IEs_t, ie, &in->protocolIEs.list, XNAP_ProtocolIE_ID_id_Cause, true);

  /* Decode Cause */
  _EQ_CHECK_INT(ie->value.present, XNAP_XnSetupFailure_IEs__value_PR_Cause);
  out->cause = decode_xnap_cause(&ie->value.choice.Cause);

  return true;
}

/**
 * @brief XnAP Setup Failure equality check
 */
bool eq_xnap_setup_failure(const xnap_setup_failure_t *a, const xnap_setup_failure_t *b)
{
  return eq_xnap_cause(&a->cause, &b->cause);
}

/**
 * @brief XnAP Setup Failure memory management
 */
void free_xnap_setup_failure(xnap_setup_failure_t *msg)
{
  // nothing to free
  UNUSED(msg);
}

/* NRNRB (TS 38.423 9.2.2.20) and TimeToWait (9.2.3.74) enumerations */
static const uint16_t nrb_values[] = {11,  18,  24,  25,  31,  32,  38,  51,  52,  65,  66,  78,  79,  93, 106,
                                      107, 121, 132, 133, 135, 160, 162, 189, 216, 217, 245, 264, 270, 273};
static const int time_to_wait_values[] = {1, 2, 5, 10, 20, 60};

/* Served Cells To Update NR (TS 38.423 9.2.2.17), with one TDD cell to modify */
static bool encode_served_cell_update(XNAP_ServedCellsToUpdate_NR_t *out, const xnap_served_cell_update_t *cell)
{
  int nrb = -1;
  for (int i = 0; i < (int)sizeofArray(nrb_values); i++)
    if (cell->nrb == nrb_values[i])
      nrb = i;
  if (nrb < 0 || cell->mtc_len == 0 || cell->mtc_len > XNAP_MAX_MTC_BYTES)
    return false;

  out->served_Cells_ToModify_NR = calloc_or_fail(1, sizeof(*out->served_Cells_ToModify_NR));
  asn1cSequenceAdd(out->served_Cells_ToModify_NR->list, XNAP_ServedCells_ToModify_NR_Item_t, item);
  MCC_MNC_TO_PLMNID(cell->plmn.mcc, cell->plmn.mnc, cell->plmn.mnc_digit_length, &item->old_NR_CGI.plmn_id);
  NR_CELL_ID_TO_BIT_STRING(cell->old_nci, &item->old_NR_CGI.nr_CI);

  XNAP_ServedCellInformation_NR_t *info = &item->served_cell_info_NR;
  info->nrPCI = cell->pci;
  MCC_MNC_TO_PLMNID(cell->plmn.mcc, cell->plmn.mnc, cell->plmn.mnc_digit_length, &info->cellID.plmn_id);
  NR_CELL_ID_TO_BIT_STRING(cell->nci, &info->cellID.nr_CI);
  INT24_TO_OCTET_STRING(cell->tac, &info->tac);
  asn1cSequenceAdd(info->broadcastPLMN.list, XNAP_PLMN_Identity_t, plmn);
  MCC_MNC_TO_PLMNID(cell->plmn.mcc, cell->plmn.mnc, cell->plmn.mnc_digit_length, plmn);
  info->nrModeInfo.present = XNAP_NRModeInfo_PR_tdd;
  asn1cCalloc(info->nrModeInfo.choice.tdd, tdd);
  tdd->nrFrequencyInfo.nrARFCN = cell->nr_arfcn;
  asn1cSequenceAdd(tdd->nrFrequencyInfo.frequencyBand_List.list, XNAP_NRFrequencyBandItem_t, band);
  band->nr_frequency_band = cell->band;
  tdd->nrTransmissonBandwidth.nRSCS = cell->scs;
  tdd->nrTransmissonBandwidth.nRNRB = nrb;
  OCTET_STRING_fromBuf(&info->measurementTimingConfiguration, (const char *)cell->mtc, cell->mtc_len);
  info->connectivitySupport.eNDC_Support = XNAP_Connectivity_Support__eNDC_Support_not_supported;
  return true;
}

static bool decode_served_cell_update(xnap_served_cell_update_t *cell, const XNAP_ServedCellsToUpdate_NR_t *in)
{
  /* only the modification of one cell is supported: adding or deleting cells is rejected */
  if (in->served_Cells_ToAdd_NR || in->served_Cells_ToDelete_NR || !in->served_Cells_ToModify_NR
      || in->served_Cells_ToModify_NR->list.count != 1)
    return false;
  const XNAP_ServedCells_ToModify_NR_Item_t *item = in->served_Cells_ToModify_NR->list.array[0];
  if (item->deactivation_indication)
    return false;
  const XNAP_ServedCellInformation_NR_t *info = &item->served_cell_info_NR;
  if (info->nrModeInfo.present != XNAP_NRModeInfo_PR_tdd || info->broadcastPLMN.list.count < 1
      || info->measurementTimingConfiguration.size == 0 || info->measurementTimingConfiguration.size > XNAP_MAX_MTC_BYTES)
    return false;
  const XNAP_NRModeInfoTDD_t *tdd = info->nrModeInfo.choice.tdd;
  if (tdd->nrFrequencyInfo.frequencyBand_List.list.count < 1 || tdd->nrTransmissonBandwidth.nRNRB < 0
      || tdd->nrTransmissonBandwidth.nRNRB >= (long)sizeofArray(nrb_values))
    return false;

  *cell = (xnap_served_cell_update_t){0};
  PLMNID_TO_MCC_MNC(&info->cellID.plmn_id, cell->plmn.mcc, cell->plmn.mnc, cell->plmn.mnc_digit_length);
  plmn_id_t old_plmn = {0};
  PLMNID_TO_MCC_MNC(&item->old_NR_CGI.plmn_id, old_plmn.mcc, old_plmn.mnc, old_plmn.mnc_digit_length);
  if (!eq_xnap_plmn(&old_plmn, &cell->plmn))
    return false;
  BIT_STRING_TO_NR_CELL_IDENTITY(&item->old_NR_CGI.nr_CI, cell->old_nci);
  BIT_STRING_TO_NR_CELL_IDENTITY(&info->cellID.nr_CI, cell->nci);
  cell->pci = info->nrPCI;
  OCTET_STRING_TO_INT24(&info->tac, cell->tac);
  cell->nr_arfcn = tdd->nrFrequencyInfo.nrARFCN;
  cell->band = tdd->nrFrequencyInfo.frequencyBand_List.list.array[0]->nr_frequency_band;
  cell->scs = tdd->nrTransmissonBandwidth.nRSCS;
  cell->nrb = nrb_values[tdd->nrTransmissonBandwidth.nRNRB];
  cell->mtc_len = info->measurementTimingConfiguration.size;
  memcpy(cell->mtc, info->measurementTimingConfiguration.buf, cell->mtc_len);
  return true;
}

/**
 * @brief NG-RAN node Configuration Update encoding (TS 38.423 9.1.3.4)
 */
XNAP_XnAP_PDU_t *encode_xn_configuration_update(const xnap_configuration_update_t *msg)
{
  XNAP_XnAP_PDU_t *pdu = calloc_or_fail(1, sizeof(*pdu));
  pdu->present = XNAP_XnAP_PDU_PR_initiatingMessage;
  asn1cCalloc(pdu->choice.initiatingMessage, initMsg);
  initMsg->procedureCode = XNAP_ProcedureCode_id_nGRANnodeConfigurationUpdate;
  initMsg->criticality = XNAP_Criticality_reject;
  initMsg->value.present = XNAP_InitiatingMessage__value_PR_NGRANNodeConfigurationUpdate;
  XNAP_NGRANNodeConfigurationUpdate_t *out = &initMsg->value.choice.NGRANNodeConfigurationUpdate;

  /* TAI Support List (O) */
  if (msg->num_tai > 0) {
    asn1cSequenceAdd(out->protocolIEs.list, XNAP_NGRANNodeConfigurationUpdate_IEs_t, ie);
    ie->id = XNAP_ProtocolIE_ID_id_TAISupport_list;
    ie->criticality = XNAP_Criticality_reject;
    ie->value.present = XNAP_NGRANNodeConfigurationUpdate_IEs__value_PR_TAISupport_List;
    encode_tai_support_list(&ie->value.choice.TAISupport_List, msg->num_tai, msg->tai_support);
  }

  /* Configuration Update Initiating Node Choice (M) */
  asn1cSequenceAdd(out->protocolIEs.list, XNAP_NGRANNodeConfigurationUpdate_IEs_t, ie);
  ie->id = XNAP_ProtocolIE_ID_id_ConfigurationUpdateInitiatingNodeChoice;
  ie->criticality = XNAP_Criticality_ignore;
  ie->value.present = XNAP_NGRANNodeConfigurationUpdate_IEs__value_PR_ConfigurationUpdateInitiatingNodeChoice;
  XNAP_ConfigurationUpdateInitiatingNodeChoice_t *choice = &ie->value.choice.ConfigurationUpdateInitiatingNodeChoice;
  choice->present = XNAP_ConfigurationUpdateInitiatingNodeChoice_PR_gNB;
  /* asn1c type of the ConfigurationUpdate-gNB container */
  XNAP_ProtocolIE_Container_8833P40_t *gnb = calloc_or_fail(1, sizeof(*gnb));
  choice->choice.gNB = (struct XNAP_ProtocolIE_Container *)gnb;
  if (msg->has_cell) {
    asn1cSequenceAdd(gnb->list, XNAP_ConfigurationUpdate_gNB_t, served);
    served->id = XNAP_ProtocolIE_ID_id_servedCellsToUpdate_NR;
    served->criticality = XNAP_Criticality_ignore;
    served->value.present = XNAP_ConfigurationUpdate_gNB__value_PR_ServedCellsToUpdate_NR;
    if (!encode_served_cell_update(&served->value.choice.ServedCellsToUpdate_NR, &msg->cell)) {
      ASN_STRUCT_FREE(asn_DEF_XNAP_XnAP_PDU, pdu);
      return NULL;
    }
  }

  /* AMF Region Information To Add (O) */
  if (msg->num_amf_regions_to_add > 0) {
    asn1cSequenceAdd(out->protocolIEs.list, XNAP_NGRANNodeConfigurationUpdate_IEs_t, ie);
    ie->id = XNAP_ProtocolIE_ID_id_AMF_Region_Information_To_Add;
    ie->criticality = XNAP_Criticality_reject;
    ie->value.present = XNAP_NGRANNodeConfigurationUpdate_IEs__value_PR_AMF_Region_Information;
    encode_amf_region_info(&ie->value.choice.AMF_Region_Information, msg->num_amf_regions_to_add, msg->amf_regions_to_add);
  }

  /* AMF Region Information To Delete (O) */
  if (msg->num_amf_regions_to_delete > 0) {
    asn1cSequenceAdd(out->protocolIEs.list, XNAP_NGRANNodeConfigurationUpdate_IEs_t, ie);
    ie->id = XNAP_ProtocolIE_ID_id_AMF_Region_Information_To_Delete;
    ie->criticality = XNAP_Criticality_reject;
    /* second IE of type AMF-Region-Information in the message: asn1c names it _1 */
    ie->value.present = XNAP_NGRANNodeConfigurationUpdate_IEs__value_PR_AMF_Region_Information_1;
    encode_amf_region_info(&ie->value.choice.AMF_Region_Information_1, msg->num_amf_regions_to_delete, msg->amf_regions_to_delete);
  }

  return pdu;
}

/**
 * @brief NG-RAN node Configuration Update decoding. Returns false for content that is not supported
 *        (e.g. served cells added or deleted), which must not be acknowledged.
 */
bool decode_xn_configuration_update(xnap_configuration_update_t *out, const XNAP_XnAP_PDU_t *pdu)
{
  _EQ_CHECK_INT(pdu->present, XNAP_XnAP_PDU_PR_initiatingMessage);
  AssertError(pdu->choice.initiatingMessage != NULL, return false, "pdu->choice.initiatingMessage is NULL");
  _EQ_CHECK_LONG(pdu->choice.initiatingMessage->procedureCode, XNAP_ProcedureCode_id_nGRANnodeConfigurationUpdate);
  _EQ_CHECK_INT(pdu->choice.initiatingMessage->value.present, XNAP_InitiatingMessage__value_PR_NGRANNodeConfigurationUpdate);
  const XNAP_NGRANNodeConfigurationUpdate_t *in = &pdu->choice.initiatingMessage->value.choice.NGRANNodeConfigurationUpdate;

  *out = (xnap_configuration_update_t){0};
  bool has_choice = false;
  for (int i = 0; i < in->protocolIEs.list.count; i++) {
    const XNAP_NGRANNodeConfigurationUpdate_IEs_t *ie = in->protocolIEs.list.array[i];
    switch (ie->id) {
      case XNAP_ProtocolIE_ID_id_TAISupport_list:
        if (ie->value.present != XNAP_NGRANNodeConfigurationUpdate_IEs__value_PR_TAISupport_List)
          goto error;
        if (out->tai_support)
          goto error;
        decode_tai_support_list(&ie->value.choice.TAISupport_List, &out->num_tai, &out->tai_support);
        break;

      case XNAP_ProtocolIE_ID_id_ConfigurationUpdateInitiatingNodeChoice: {
        if (ie->value.present != XNAP_NGRANNodeConfigurationUpdate_IEs__value_PR_ConfigurationUpdateInitiatingNodeChoice)
          goto error;
        if (has_choice)
          goto error;
        const XNAP_ConfigurationUpdateInitiatingNodeChoice_t *choice = &ie->value.choice.ConfigurationUpdateInitiatingNodeChoice;
        if (choice->present != XNAP_ConfigurationUpdateInitiatingNodeChoice_PR_gNB || choice->choice.gNB == NULL)
          goto error;
        const XNAP_ProtocolIE_Container_8833P40_t *gnb = (const void *)choice->choice.gNB;
        for (int j = 0; j < gnb->list.count; j++) {
          const XNAP_ConfigurationUpdate_gNB_t *gnb_ie = gnb->list.array[j];
          if (gnb_ie->id == XNAP_ProtocolIE_ID_id_servedCellsToUpdate_NR) {
            if (out->has_cell || gnb_ie->value.present != XNAP_ConfigurationUpdate_gNB__value_PR_ServedCellsToUpdate_NR
                || !decode_served_cell_update(&out->cell, &gnb_ie->value.choice.ServedCellsToUpdate_NR))
              goto error;
            out->has_cell = true;
          }
          /* the cell assistance information (criticality ignore) is ignored */
        }
        has_choice = true;
      } break;

      case XNAP_ProtocolIE_ID_id_AMF_Region_Information_To_Add:
        if (ie->value.present != XNAP_NGRANNodeConfigurationUpdate_IEs__value_PR_AMF_Region_Information)
          goto error;
        if (out->amf_regions_to_add)
          goto error;
        decode_amf_region_info(&ie->value.choice.AMF_Region_Information, &out->num_amf_regions_to_add, &out->amf_regions_to_add);
        break;

      case XNAP_ProtocolIE_ID_id_AMF_Region_Information_To_Delete:
        if (ie->value.present != XNAP_NGRANNodeConfigurationUpdate_IEs__value_PR_AMF_Region_Information_1)
          goto error;
        if (out->amf_regions_to_delete)
          goto error;
        decode_amf_region_info(&ie->value.choice.AMF_Region_Information_1,
                               &out->num_amf_regions_to_delete,
                               &out->amf_regions_to_delete);
        break;

      default:
        /* IEs that are not supported (e.g. TNL associations) cannot be applied when marked "reject" */
        if (ie->criticality == XNAP_Criticality_reject)
          goto error;
        break;
    }
  }
  if (has_choice)
    return true;

error:
  free_xnap_configuration_update(out);
  *out = (xnap_configuration_update_t){0};
  return false;
}

static bool eq_xnap_amf_region_info(int n, const xnap_amf_region_info_t *a, const xnap_amf_region_info_t *b)
{
  for (int i = 0; i < n; i++) {
    if (!eq_xnap_plmn(&a[i].plmn, &b[i].plmn))
      return false;
    _EQ_CHECK_INT(a[i].amf_region_id, b[i].amf_region_id);
  }
  return true;
}

bool eq_xnap_configuration_update(const xnap_configuration_update_t *a, const xnap_configuration_update_t *b)
{
  _EQ_CHECK_INT(a->num_tai, b->num_tai);
  for (int i = 0; i < a->num_tai; i++)
    if (!eq_xnap_tai_support(&a->tai_support[i], &b->tai_support[i]))
      return false;
  _EQ_CHECK_INT(a->num_amf_regions_to_add, b->num_amf_regions_to_add);
  if (!eq_xnap_amf_region_info(a->num_amf_regions_to_add, a->amf_regions_to_add, b->amf_regions_to_add))
    return false;
  _EQ_CHECK_INT(a->num_amf_regions_to_delete, b->num_amf_regions_to_delete);
  if (!eq_xnap_amf_region_info(a->num_amf_regions_to_delete, a->amf_regions_to_delete, b->amf_regions_to_delete))
    return false;
  _EQ_CHECK_INT(a->has_cell, b->has_cell);
  if (a->has_cell) {
    const xnap_served_cell_update_t *x = &a->cell, *y = &b->cell;
    if (!eq_xnap_plmn(&x->plmn, &y->plmn))
      return false;
    _EQ_CHECK_LONG(x->old_nci, y->old_nci);
    _EQ_CHECK_LONG(x->nci, y->nci);
    _EQ_CHECK_INT(x->pci, y->pci);
    _EQ_CHECK_INT(x->tac, y->tac);
    _EQ_CHECK_INT(x->nr_arfcn, y->nr_arfcn);
    _EQ_CHECK_INT(x->band, y->band);
    _EQ_CHECK_INT(x->scs, y->scs);
    _EQ_CHECK_INT(x->nrb, y->nrb);
    _EQ_CHECK_INT(x->mtc_len, y->mtc_len);
    if (memcmp(x->mtc, y->mtc, x->mtc_len) != 0)
      return false;
  }
  return true;
}

void free_xnap_configuration_update(const xnap_configuration_update_t *msg)
{
  free_xnap_tai_support(msg->tai_support, msg->num_tai);
  free(msg->amf_regions_to_add);
  free(msg->amf_regions_to_delete);
}

/**
 * @brief NG-RAN node Configuration Update Acknowledge (TS 38.423 9.1.3.5)
 */
XNAP_XnAP_PDU_t *encode_xn_configuration_update_ack(void)
{
  XNAP_XnAP_PDU_t *pdu = calloc_or_fail(1, sizeof(*pdu));
  pdu->present = XNAP_XnAP_PDU_PR_successfulOutcome;
  asn1cCalloc(pdu->choice.successfulOutcome, succMsg);
  succMsg->procedureCode = XNAP_ProcedureCode_id_nGRANnodeConfigurationUpdate;
  succMsg->criticality = XNAP_Criticality_reject;
  succMsg->value.present = XNAP_SuccessfulOutcome__value_PR_NGRANNodeConfigurationUpdateAcknowledge;
  XNAP_NGRANNodeConfigurationUpdateAcknowledge_t *out = &succMsg->value.choice.NGRANNodeConfigurationUpdateAcknowledge;

  /* Responding Node Type Configuration Update Acknowledge (M) */
  asn1cSequenceAdd(out->protocolIEs.list, XNAP_NGRANNodeConfigurationUpdateAcknowledge_IEs_t, ie);
  ie->id = XNAP_ProtocolIE_ID_id_RespondingNodeTypeConfigUpdateAck;
  ie->criticality = XNAP_Criticality_ignore;
  ie->value.present = XNAP_NGRANNodeConfigurationUpdateAcknowledge_IEs__value_PR_RespondingNodeTypeConfigUpdateAck;
  ie->value.choice.RespondingNodeTypeConfigUpdateAck.present = XNAP_RespondingNodeTypeConfigUpdateAck_PR_gNB;
  asn1cCalloc(ie->value.choice.RespondingNodeTypeConfigUpdateAck.choice.gNB, gnb);
  UNUSED(gnb);
  return pdu;
}

bool decode_xn_configuration_update_ack(const XNAP_XnAP_PDU_t *pdu)
{
  _EQ_CHECK_INT(pdu->present, XNAP_XnAP_PDU_PR_successfulOutcome);
  AssertError(pdu->choice.successfulOutcome != NULL, return false, "pdu->choice.successfulOutcome is NULL");
  _EQ_CHECK_LONG(pdu->choice.successfulOutcome->procedureCode, XNAP_ProcedureCode_id_nGRANnodeConfigurationUpdate);
  _EQ_CHECK_INT(pdu->choice.successfulOutcome->value.present,
                XNAP_SuccessfulOutcome__value_PR_NGRANNodeConfigurationUpdateAcknowledge);
  const XNAP_NGRANNodeConfigurationUpdateAcknowledge_t *in =
      &pdu->choice.successfulOutcome->value.choice.NGRANNodeConfigurationUpdateAcknowledge;
  XNAP_NGRANNodeConfigurationUpdateAcknowledge_IEs_t *ie;
  XNAP_LIB_FIND_IE(XNAP_NGRANNodeConfigurationUpdateAcknowledge_IEs_t,
                   ie,
                   &in->protocolIEs.list,
                   XNAP_ProtocolIE_ID_id_RespondingNodeTypeConfigUpdateAck,
                   true);
  return true;
}

/**
 * @brief NG-RAN node Configuration Update Failure (TS 38.423 9.1.3.6)
 */
XNAP_XnAP_PDU_t *encode_xn_configuration_update_failure(const xnap_configuration_update_failure_t *msg)
{
  XNAP_XnAP_PDU_t *pdu = calloc_or_fail(1, sizeof(*pdu));
  pdu->present = XNAP_XnAP_PDU_PR_unsuccessfulOutcome;
  asn1cCalloc(pdu->choice.unsuccessfulOutcome, unsuccMsg);
  unsuccMsg->procedureCode = XNAP_ProcedureCode_id_nGRANnodeConfigurationUpdate;
  unsuccMsg->criticality = XNAP_Criticality_reject;
  unsuccMsg->value.present = XNAP_UnsuccessfulOutcome__value_PR_NGRANNodeConfigurationUpdateFailure;
  XNAP_NGRANNodeConfigurationUpdateFailure_t *out = &unsuccMsg->value.choice.NGRANNodeConfigurationUpdateFailure;

  /* Cause (M) */
  asn1cSequenceAdd(out->protocolIEs.list, XNAP_NGRANNodeConfigurationUpdateFailure_IEs_t, ie);
  ie->id = XNAP_ProtocolIE_ID_id_Cause;
  ie->criticality = XNAP_Criticality_ignore;
  ie->value.present = XNAP_NGRANNodeConfigurationUpdateFailure_IEs__value_PR_Cause;
  xnap_gNB_set_cause(&ie->value.choice.Cause, &msg->cause);

  /* Time To Wait (O) */
  for (int i = 0; i < (int)sizeofArray(time_to_wait_values); i++) {
    if (msg->time_to_wait != time_to_wait_values[i])
      continue;
    asn1cSequenceAdd(out->protocolIEs.list, XNAP_NGRANNodeConfigurationUpdateFailure_IEs_t, wait);
    wait->id = XNAP_ProtocolIE_ID_id_TimeToWait;
    wait->criticality = XNAP_Criticality_ignore;
    wait->value.present = XNAP_NGRANNodeConfigurationUpdateFailure_IEs__value_PR_TimeToWait;
    wait->value.choice.TimeToWait = i;
  }
  return pdu;
}

bool decode_xn_configuration_update_failure(xnap_configuration_update_failure_t *out, const XNAP_XnAP_PDU_t *pdu)
{
  _EQ_CHECK_INT(pdu->present, XNAP_XnAP_PDU_PR_unsuccessfulOutcome);
  AssertError(pdu->choice.unsuccessfulOutcome != NULL, return false, "pdu->choice.unsuccessfulOutcome is NULL");
  _EQ_CHECK_LONG(pdu->choice.unsuccessfulOutcome->procedureCode, XNAP_ProcedureCode_id_nGRANnodeConfigurationUpdate);
  _EQ_CHECK_INT(pdu->choice.unsuccessfulOutcome->value.present,
                XNAP_UnsuccessfulOutcome__value_PR_NGRANNodeConfigurationUpdateFailure);
  const XNAP_NGRANNodeConfigurationUpdateFailure_t *in =
      &pdu->choice.unsuccessfulOutcome->value.choice.NGRANNodeConfigurationUpdateFailure;

  *out = (xnap_configuration_update_failure_t){0};
  XNAP_NGRANNodeConfigurationUpdateFailure_IEs_t *ie;
  XNAP_LIB_FIND_IE(XNAP_NGRANNodeConfigurationUpdateFailure_IEs_t, ie, &in->protocolIEs.list, XNAP_ProtocolIE_ID_id_Cause, true);
  for (int i = 0; i < in->protocolIEs.list.count; i++) {
    ie = in->protocolIEs.list.array[i];
    if (ie->id == XNAP_ProtocolIE_ID_id_Cause) {
      _EQ_CHECK_INT(ie->value.present, XNAP_NGRANNodeConfigurationUpdateFailure_IEs__value_PR_Cause);
      out->cause = decode_xnap_cause(&ie->value.choice.Cause);
    } else if (ie->id == XNAP_ProtocolIE_ID_id_TimeToWait) {
      _EQ_CHECK_INT(ie->value.present, XNAP_NGRANNodeConfigurationUpdateFailure_IEs__value_PR_TimeToWait);
      long t = ie->value.choice.TimeToWait;
      AssertError(t >= 0 && t < (long)sizeofArray(time_to_wait_values), return false, "invalid Time To Wait %ld\n", t);
      out->time_to_wait = time_to_wait_values[t];
    }
  }
  return true;
}

bool eq_xnap_configuration_update_failure(const xnap_configuration_update_failure_t *a,
                                          const xnap_configuration_update_failure_t *b)
{
  if (!eq_xnap_cause(&a->cause, &b->cause))
    return false;
  _EQ_CHECK_INT(a->time_to_wait, b->time_to_wait);
  return true;
}
