/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/*!
 * \brief m3ap interface management for MME
 */

#include "m3ap_common.h"
#include "m3ap_encoder.h"
#include "m3ap_decoder.h"
#include "m3ap_itti_messaging.h"
#include "m3ap_MME_interface_management.h"

#include "conversions.h"

#include "M3AP_ECGI.h"

extern m3ap_setup_req_t *m3ap_mme_data_from_mce;

/*
 * MBMS Session start
 */
int MME_send_MBMS_SESSION_START_REQUEST(instance_t instance /*, sctp_assoc_t assoc_id*/,
                                        m3ap_session_start_req_t *m3ap_session_start_req)
{
  M3AP_M3AP_PDU_t          pdu; 
  M3AP_MBMSSessionStartRequest_t       *out;
  M3AP_MBMSSessionStartRequest_IEs_t   *ie;

  uint8_t *buffer;
  uint32_t len;

  /* Create */
  /* 0. pdu Type */
  memset(&pdu, 0, sizeof(pdu));
  pdu.present = M3AP_M3AP_PDU_PR_initiatingMessage;
  pdu.choice.initiatingMessage.procedureCode = M3AP_ProcedureCode_id_mBMSsessionStart;
  pdu.choice.initiatingMessage.criticality   = M3AP_Criticality_reject;
  pdu.choice.initiatingMessage.value.present = M3AP_InitiatingMessage__value_PR_MBMSSessionStartRequest;
  out = &pdu.choice.initiatingMessage.value.choice.MBMSSessionStartRequest; 

  /* mandatory */
  /* c1. MME_MBMS_M3AP_ID (integer value) */ //long
  ie = (M3AP_MBMSSessionStartRequest_IEs_t *)calloc(1, sizeof(M3AP_MBMSSessionStartRequest_IEs_t));
  ie->id                        = M3AP_ProtocolIE_ID_id_MME_MBMS_M3AP_ID;
  ie->criticality               = M3AP_Criticality_reject;
  ie->value.present             = M3AP_MBMSSessionStartRequest_IEs__value_PR_MME_MBMS_M3AP_ID;
  asn1cSeqAdd(&out->protocolIEs.list, ie);

  /* mandatory */
  /* c2. TMGI */ 
  ie = (M3AP_MBMSSessionStartRequest_IEs_t *)calloc(1, sizeof(M3AP_MBMSSessionStartRequest_IEs_t));
  ie->id                        = M3AP_ProtocolIE_ID_id_TMGI; 
  ie->criticality               = M3AP_Criticality_reject;
  ie->value.present             = M3AP_MBMSSessionStartRequest_IEs__value_PR_TMGI;
  M3AP_TMGI_t	*tmgi 		= &ie->value.choice.TMGI;
  {
	  MCC_MNC_TO_PLMNID(0,0,3,&tmgi->pLMNidentity);
	  uint8_t TMGI[5] = {4,3,2,1,0};
	  OCTET_STRING_fromBuf(&tmgi->serviceID,(const char*)&TMGI[2],3);
  }
  asn1cSeqAdd(&out->protocolIEs.list, ie);
  /* optional */
  /* c2. MBMS_Session_ID */
  if(0){
	  ie = (M3AP_MBMSSessionStartRequest_IEs_t *)calloc(1, sizeof(M3AP_MBMSSessionStartRequest_IEs_t));
	  ie->id                        = M3AP_ProtocolIE_ID_id_MBMS_Session_ID;
	  ie->criticality               = M3AP_Criticality_ignore;
	  ie->value.present             = M3AP_MBMSSessionStartRequest_IEs__value_PR_MBMS_Session_ID;

	  asn1cSeqAdd(&out->protocolIEs.list, ie);
  }
  /* mandatory */
  /* c2. MBMS_E_RAB_QoS_Parameters */ 
  ie = (M3AP_MBMSSessionStartRequest_IEs_t *)calloc(1, sizeof(M3AP_MBMSSessionStartRequest_IEs_t));
  ie->id                        = M3AP_ProtocolIE_ID_id_MBMS_E_RAB_QoS_Parameters; 
  ie->criticality               = M3AP_Criticality_reject;
  ie->value.present             = M3AP_MBMSSessionStartRequest_IEs__value_PR_MBMS_E_RAB_QoS_Parameters;
  M3AP_MBMS_E_RAB_QoS_Parameters_t * mbms_e_rab_qos_parameters = &ie->value.choice.MBMS_E_RAB_QoS_Parameters;
  {
	mbms_e_rab_qos_parameters->qCI = 1;
  }

  asn1cSeqAdd(&out->protocolIEs.list, ie);
  /* mandatory */
  /* c2. MBMS_Session_Duration */ 
  ie = (M3AP_MBMSSessionStartRequest_IEs_t *)calloc(1, sizeof(M3AP_MBMSSessionStartRequest_IEs_t));
  ie->id                        = M3AP_ProtocolIE_ID_id_MBMS_Session_Duration; 
  ie->criticality               = M3AP_Criticality_reject;
  ie->value.present             = M3AP_MBMSSessionStartRequest_IEs__value_PR_MBMS_Session_Duration; 
  M3AP_MBMS_Session_Duration_t * mbms_session_duration = &ie->value.choice.MBMS_Session_Duration;
  {
	uint8_t duration[5] = {4,3,2,1,0};
	OCTET_STRING_fromBuf(mbms_session_duration,(const char*)&duration[2],3);
  }
  asn1cSeqAdd(&out->protocolIEs.list, ie);
  /* mandatory */
  /* c2 MBMS_Service_Area */
  ie = (M3AP_MBMSSessionStartRequest_IEs_t *)calloc(1, sizeof(M3AP_MBMSSessionStartRequest_IEs_t));
  ie->id                        = M3AP_ProtocolIE_ID_id_MBMS_Service_Area;
  ie->criticality               = M3AP_Criticality_ignore;
  ie->value.present             = M3AP_MBMSSessionStartRequest_IEs__value_PR_MBMS_Service_Area;
  M3AP_MBMS_Service_Area_t * mbms_service_area = &ie->value.choice.MBMS_Service_Area;
  {
	uint8_t duration[5] = {4,3,2,1,0};
	OCTET_STRING_fromBuf(mbms_service_area,(const char*)&duration[2],1);
  }
  asn1cSeqAdd(&out->protocolIEs.list, ie);
  /* mandatory */
  /* c2 MinimumTimeToMBMSDataTransfer */
  ie = (M3AP_MBMSSessionStartRequest_IEs_t *)calloc(1, sizeof(M3AP_MBMSSessionStartRequest_IEs_t));
  ie->id                        = M3AP_ProtocolIE_ID_id_MinimumTimeToMBMSDataTransfer; 
  ie->criticality               = M3AP_Criticality_reject;
  ie->value.present             = M3AP_MBMSSessionStartRequest_IEs__value_PR_MinimumTimeToMBMSDataTransfer; 
  M3AP_MinimumTimeToMBMSDataTransfer_t * minimumtimetombmsdatatransfer = &ie->value.choice.MinimumTimeToMBMSDataTransfer;
  {
	uint8_t duration[5] = {4,3,2,1,0};
	OCTET_STRING_fromBuf(minimumtimetombmsdatatransfer,(const char*)&duration[2],1);
  }

  asn1cSeqAdd(&out->protocolIEs.list, ie);
  /* mandatory */
  /* c2 TNL_Information */
  ie = (M3AP_MBMSSessionStartRequest_IEs_t *)calloc(1, sizeof(M3AP_MBMSSessionStartRequest_IEs_t));
  ie->id                        = M3AP_ProtocolIE_ID_id_TNL_Information; 
  ie->criticality               = M3AP_Criticality_ignore;
  ie->value.present             = M3AP_MBMSSessionStartRequest_IEs__value_PR_TNL_Information; 
  M3AP_TNL_Information_t * tnl_information = &ie->value.choice.TNL_Information;
  {
	uint32_t gtp_dlteid = 1;
  PACK_OCTET_STRING(gtp_dlteid, &tnl_information->gTP_DLTEID, 4);
  uint32_t ip = (224U << 24) | (0) << 16 | (0) << 8 | (2);
  PACK_OCTET_STRING(ip, &tnl_information->iPMCAddress, 4);
  ip = (224U << 24) | (0) << 16 | (0) << 8 | (2);
  PACK_OCTET_STRING(ip, &tnl_information->iPSourceAddress, 4);
  }
  asn1cSeqAdd(&out->protocolIEs.list, ie);
  /* optional */
  /* c2 Time_ofMBMS_DataTransfer */
  if(0){
	  ie = (M3AP_MBMSSessionStartRequest_IEs_t *)calloc(1, sizeof(M3AP_MBMSSessionStartRequest_IEs_t));
	  ie->id                        = M3AP_ProtocolIE_ID_id_Time_ofMBMS_DataTransfer; 
	  ie->criticality               = M3AP_Criticality_ignore;
	  ie->value.present             = M3AP_MBMSSessionStartRequest_IEs__value_PR_Absolute_Time_ofMBMS_Data; 
	  asn1cSeqAdd(&out->protocolIEs.list, ie);
  }
  /* optional */
  /* c2 MBMS_Cell_List */
  if(0){
	  ie = (M3AP_MBMSSessionStartRequest_IEs_t *)calloc(1, sizeof(M3AP_MBMSSessionStartRequest_IEs_t));
	  ie->id                        = M3AP_ProtocolIE_ID_id_MBMS_Cell_List; 
	  ie->criticality               = M3AP_Criticality_ignore;
	  ie->value.present             = M3AP_MBMSSessionStartRequest_IEs__value_PR_MBMS_Cell_List; 
	  M3AP_MBMS_Cell_List_t * mbms_cell_list = &ie->value.choice.MBMS_Cell_List;
	  M3AP_ECGI_t * ecgi = (M3AP_ECGI_t*)calloc(1,sizeof(M3AP_ECGI_t));	
	  {
		asn1cSeqAdd(&mbms_cell_list->list,ecgi);
	  }
	  asn1cSeqAdd(&out->protocolIEs.list, ie);
  }

  /* encode */
  if (m3ap_encode_pdu(&pdu,&buffer,&len) < 0){
        return -1;
  }

  m3ap_MME_itti_send_sctp_data_req(instance, m3ap_mme_data_from_mce->assoc_id, buffer, len, 0);
  
  return 0;
}

int MME_handle_MBMS_SESSION_START_RESPONSE(instance_t instance, sctp_assoc_t assoc_id, uint32_t stream, M3AP_M3AP_PDU_t *pdu)
{
  LOG_D(M3AP, "MME_handle_MBMS_SESSION_START_RESPONSE\n");

   AssertFatal(pdu->present == M3AP_M3AP_PDU_PR_successfulOutcome,
               "pdu->present != M3AP_M3AP_PDU_PR_successfulOutcome\n");
   AssertFatal(pdu->choice.successfulOutcome.procedureCode  == M3AP_ProcedureCode_id_mBMSsessionStart,
               "pdu->choice.successfulOutcome->procedureCode != M3AP_ProcedureCode_id_sessionStart\n");
   AssertFatal(pdu->choice.successfulOutcome.criticality  == M3AP_Criticality_reject,
               "pdu->choice.successfulOutcome->criticality != M3AP_Criticality_reject\n");
   AssertFatal(pdu->choice.successfulOutcome.value.present  == M3AP_SuccessfulOutcome__value_PR_MBMSSessionStartResponse,
               "pdu->choice.successfulOutcome.value.present != M3AP_SuccessfulOutcome__value_PR_MBMSSessionStartResponse\n");


  M3AP_MBMSSessionStartResponse_t    *in = &pdu->choice.successfulOutcome.value.choice.MBMSSessionStartResponse;
  M3AP_MBMSSessionStartResponse_IEs_t  *ie;
  int MME_MBMS_M3AP_ID=-1;
  int MCE_MBMS_M3AP_ID=-1;


  MessageDef *msg_g = itti_alloc_new_message(TASK_M3AP_MME, 0,M3AP_MBMS_SESSION_START_RESP); //TODO

  LOG_D(M3AP, "M3AP: SessionStart-Resp: protocolIEs.list.count %d\n",
         in->protocolIEs.list.count);
  for (int i=0;i < in->protocolIEs.list.count; i++) {
     ie = in->protocolIEs.list.array[i];
     switch (ie->id) {
     case M3AP_ProtocolIE_ID_id_MME_MBMS_M3AP_ID:
       AssertFatal(ie->criticality == M3AP_Criticality_reject,
                   "ie->criticality != M3AP_Criticality_reject\n");
       AssertFatal(ie->value.present == M3AP_MBMSSessionStartResponse_IEs__value_PR_MME_MBMS_M3AP_ID,
                   "ie->value.present != M3AP_sessionStartResponse_IEs__value_PR_MME_MBMS_M3AP_ID\n");
       MME_MBMS_M3AP_ID=ie->value.choice.MME_MBMS_M3AP_ID;
       LOG_D(M3AP, "M3AP: SessionStart-Resp: MME_MBMS_M3AP_ID %d\n",
             MME_MBMS_M3AP_ID);
       break;
      case M3AP_ProtocolIE_ID_id_MCE_MBMS_M3AP_ID:
       AssertFatal(ie->criticality == M3AP_Criticality_reject,
                   "ie->criticality != M3AP_Criticality_reject\n");
       AssertFatal(ie->value.present == M3AP_MBMSSessionStartResponse_IEs__value_PR_MCE_MBMS_M3AP_ID,
                   "ie->value.present != M3AP_sessionStartResponse_IEs__value_PR_MCE_MBMS_M3AP_ID\n");
       MCE_MBMS_M3AP_ID=ie->value.choice.MCE_MBMS_M3AP_ID;
       LOG_D(M3AP, "M3AP: SessionStart-Resp: MCE_MBMS_M3AP_ID %d\n",
             MCE_MBMS_M3AP_ID);
       break;
     }
  }

  itti_send_msg_to_task(TASK_MME_APP, ENB_MODULE_ID_TO_INSTANCE(assoc_id), msg_g);
  return 0;
}
int MME_handle_MBMS_SESSION_START_FAILURE(instance_t instance, sctp_assoc_t assoc_id, uint32_t stream, M3AP_M3AP_PDU_t *pdu)
{
  AssertFatal(1==0,"Not implemented yet\n");
}

/*
 * MBMS Session stop
 */
int MME_send_MBMS_SESSION_STOP_REQUEST(instance_t instance, m3ap_session_stop_req_t* m3ap_session_stop_req){

  M3AP_M3AP_PDU_t          pdu; 
  M3AP_MBMSSessionStopRequest_t        *out;
  M3AP_MBMSSessionStopRequest_IEs_t    *ie;

  uint8_t *buffer;
  uint32_t len;

  /* Create */
  /* 0. pdu Type */
  memset(&pdu, 0, sizeof(pdu));
  pdu.present = M3AP_M3AP_PDU_PR_initiatingMessage;
  pdu.choice.initiatingMessage.procedureCode = M3AP_ProcedureCode_id_mBMSsessionStop;
  pdu.choice.initiatingMessage.criticality   = M3AP_Criticality_reject;
  pdu.choice.initiatingMessage.value.present = M3AP_InitiatingMessage__value_PR_MBMSSessionStopRequest;
  out = &pdu.choice.initiatingMessage.value.choice.MBMSSessionStopRequest; 

  /* mandatory */
  /* c1. MME_MBMS_M3AP_ID (integer value) */ //long
  ie = (M3AP_MBMSSessionStopRequest_IEs_t *)calloc(1, sizeof(M3AP_MBMSSessionStopRequest_IEs_t));
  ie->id                        = M3AP_ProtocolIE_ID_id_MME_MBMS_M3AP_ID;
  ie->criticality               = M3AP_Criticality_reject;
  ie->value.present             = M3AP_MBMSSessionStopRequest_IEs__value_PR_MME_MBMS_M3AP_ID;
  asn1cSeqAdd(&out->protocolIEs.list, ie);

  /* mandatory */
  /* c2. MCE_MBMS_M3AP_ID (integer value) */ //long
  ie = (M3AP_MBMSSessionStopRequest_IEs_t *)calloc(1, sizeof(M3AP_MBMSSessionStopRequest_IEs_t));
  ie->id                        = M3AP_ProtocolIE_ID_id_MCE_MBMS_M3AP_ID;
  ie->criticality               = M3AP_Criticality_reject;
  ie->value.present             = M3AP_MBMSSessionStopRequest_IEs__value_PR_MCE_MBMS_M3AP_ID;

  asn1cSeqAdd(&out->protocolIEs.list, ie);


  /* encode */
  if (m3ap_encode_pdu(&pdu,&buffer,&len) < 0){
        return -1;
  }

  m3ap_MME_itti_send_sctp_data_req(instance, m3ap_mme_data_from_mce->assoc_id,buffer,len,0);
  return 0;
}

int MME_handle_MBMS_SESSION_STOP_RESPONSE(instance_t instance, sctp_assoc_t assoc_id, uint32_t stream, M3AP_M3AP_PDU_t *pdu)
{
  LOG_D(M3AP, "eNB_handle_MBMS_SESSION_STOP_RESPONSE\n");

   AssertFatal(pdu->present == M3AP_M3AP_PDU_PR_successfulOutcome,
	       "pdu->present != M3AP_M3AP_PDU_PR_successfulOutcome\n");
   AssertFatal(pdu->choice.successfulOutcome.procedureCode  == M3AP_ProcedureCode_id_mBMSsessionStop,
	       "pdu->choice.successfulOutcome->procedureCode != M3AP_ProcedureCode_id_sessionStop\n");
   AssertFatal(pdu->choice.successfulOutcome.criticality  == M3AP_Criticality_reject,
	       "pdu->choice.successfulOutcome->criticality != M3AP_Criticality_reject\n");
   AssertFatal(pdu->choice.successfulOutcome.value.present  == M3AP_SuccessfulOutcome__value_PR_MBMSSessionStopResponse,
	       "pdu->choice.successfulOutcome->value.present != M3AP_SuccessfulOutcome__value_PR_MBMSSessionStopResponse\n");


  M3AP_MBMSSessionStopResponse_t    *in = &pdu->choice.successfulOutcome.value.choice.MBMSSessionStopResponse;
  M3AP_MBMSSessionStopResponse_IEs_t  *ie;
  int MME_MBMS_M3AP_ID=-1;
  int MCE_MBMS_M3AP_ID=-1;


  MessageDef *msg_g = itti_alloc_new_message(TASK_M3AP_MME, 0,M3AP_MBMS_SESSION_STOP_RESP); //TODO

  LOG_D(M3AP, "M3AP: MBMSSessionStop-Resp: protocolIEs.list.count %d\n",
         in->protocolIEs.list.count);
  for (int i=0;i < in->protocolIEs.list.count; i++) {
     ie = in->protocolIEs.list.array[i];
     switch (ie->id) {
     case M3AP_ProtocolIE_ID_id_MME_MBMS_M3AP_ID:
       AssertFatal(ie->criticality == M3AP_Criticality_reject,
                   "ie->criticality != M3AP_Criticality_reject\n");
       AssertFatal(ie->value.present == M3AP_MBMSSessionStopResponse_IEs__value_PR_MME_MBMS_M3AP_ID,
                   "ie->value.present != M3AP_MBMSStopResponse_IEs__value_PR_MME_MBMS_M3AP_ID\n");
       MME_MBMS_M3AP_ID=ie->value.choice.MME_MBMS_M3AP_ID;
       LOG_D(M3AP, "M3AP: MBMSSessionStop-Resp: MME_MBMS_M3AP_ID %d\n",
             MME_MBMS_M3AP_ID);
       break;
      case M3AP_ProtocolIE_ID_id_MCE_MBMS_M3AP_ID:
       AssertFatal(ie->criticality == M3AP_Criticality_reject,
                   "ie->criticality != M3AP_Criticality_reject\n");
       AssertFatal(ie->value.present == M3AP_MBMSSessionStopResponse_IEs__value_PR_MCE_MBMS_M3AP_ID,
                   "ie->value.present != M3AP_MBMSStopResponse_IEs__value_PR_MCE_MBMS_M3AP_ID\n");
       MCE_MBMS_M3AP_ID=ie->value.choice.MCE_MBMS_M3AP_ID;
       LOG_D(M3AP, "M3AP: MBMSSessionStop-Resp: MCE_MBMS_M3AP_ID %d\n",
             MCE_MBMS_M3AP_ID);
       break;
     }
  }

   itti_send_msg_to_task(TASK_MME_APP, ENB_MODULE_ID_TO_INSTANCE(assoc_id), msg_g);
	return 0;
}

int MME_handle_MBMS_SESSION_STOP_FAILURE(instance_t instance, sctp_assoc_t assoc_id, uint32_t stream, M3AP_M3AP_PDU_t *pdu)
{
  AssertFatal(1==0,"Not implemented yet\n");
                      
}

/*
 * Reset
 */

int MME_send_RESET(instance_t instance, m3ap_reset_t * m3ap_reset) {
  AssertFatal(1==0,"Not implemented yet\n");
                        
}

int MME_handle_RESET_ACKKNOWLEDGE(instance_t instance, sctp_assoc_t assoc_id, uint32_t stream, M3AP_M3AP_PDU_t *pdu)
{
  AssertFatal(1==0,"Not implemented yet\n");

}

int MME_handle_RESET(instance_t instance, sctp_assoc_t assoc_id, uint32_t stream, M3AP_M3AP_PDU_t *pdu)
{
  AssertFatal(1==0,"Not implemented yet\n");
}

int MME_send_RESET_ACKNOWLEDGE(instance_t instance, M3AP_ResetAcknowledge_t *ResetAcknowledge) {
  AssertFatal(1==0,"Not implemented yet\n");
}

/*
 *    M3 Setup
 */
int MME_handle_M3_SETUP_REQUEST(instance_t instance, sctp_assoc_t assoc_id, uint32_t stream, M3AP_M3AP_PDU_t *pdu)
{
  LOG_D(M2AP, "MCE_handle_M3_SETUP_REQUEST assoc_id %d\n",assoc_id);

    MessageDef                         *message_p;
    message_p = itti_alloc_new_message(TASK_M3AP_MME, 0, M3AP_SETUP_REQ); 
    M3AP_SETUP_REQ(message_p).assoc_id = assoc_id;
    *m3ap_mme_data_from_mce = M3AP_SETUP_REQ(message_p);
    itti_send_msg_to_task(TASK_MME_APP, ENB_MODULE_ID_TO_INSTANCE(instance), message_p);
    return 0;
}

int MME_send_M3_SETUP_RESPONSE(instance_t instance, /*sctp_assoc_t assoc_id,*/
                               m3ap_setup_resp_t *m3ap_setup_resp)
{
 M3AP_M3AP_PDU_t           pdu;
 M3AP_M3SetupResponse_t    *out;
 M3AP_M3SetupResponseIEs_t *ie;

 uint8_t  *buffer;
 uint32_t  len;

 /* Create */
 /* 0. Message Type */
 memset(&pdu, 0, sizeof(pdu));
 pdu.present = M3AP_M3AP_PDU_PR_successfulOutcome;
 pdu.choice.successfulOutcome.procedureCode = M3AP_ProcedureCode_id_m3Setup;
 pdu.choice.successfulOutcome.criticality   = M3AP_Criticality_reject;
 pdu.choice.successfulOutcome.value.present = M3AP_SuccessfulOutcome__value_PR_M3SetupResponse;
 out = &pdu.choice.successfulOutcome.value.choice.M3SetupResponse;

 /* mandatory */
  /* c4. CriticalityDiagnostics*/
  if (0) {
    ie = (M3AP_M3SetupResponseIEs_t *)calloc(1, sizeof(M3AP_M3SetupResponseIEs_t));
    ie->id                        = M3AP_ProtocolIE_ID_id_CriticalityDiagnostics;
    ie->criticality               = M3AP_Criticality_ignore;
    ie->value.present             = M3AP_M3SetupResponseIEs__value_PR_CriticalityDiagnostics;
    ie->value.choice.CriticalityDiagnostics.procedureCode = (M3AP_ProcedureCode_t *)calloc(1, sizeof(M3AP_ProcedureCode_t));
    *ie->value.choice.CriticalityDiagnostics.procedureCode = M3AP_ProcedureCode_id_m3Setup;
    ie->value.choice.CriticalityDiagnostics.triggeringMessage = (M3AP_TriggeringMessage_t *)calloc(1, sizeof(M3AP_TriggeringMessage_t));
    *ie->value.choice.CriticalityDiagnostics.triggeringMessage = M3AP_TriggeringMessage_initiating_message;
    ie->value.choice.CriticalityDiagnostics.procedureCriticality = (M3AP_Criticality_t *)calloc(1, sizeof(M3AP_Criticality_t));
    *ie->value.choice.CriticalityDiagnostics.procedureCriticality = M3AP_Criticality_reject;
    asn1cSeqAdd(&out->protocolIEs.list, ie);
  }

  /* encode */
  if (m3ap_encode_pdu(&pdu, &buffer, &len) < 0) {
    LOG_E(M3AP, "Failed to encode M3 response\n");
    return -1;
  }

  m3ap_MME_itti_send_sctp_data_req(instance,m3ap_mme_data_from_mce->assoc_id,buffer,len,0);

  return 0;
}

int MME_send_M3_SETUP_FAILURE(instance_t instance,m3ap_setup_failure_t* m3ap_setup_failure) {
  AssertFatal(1==0,"Not implemented yet\n");

  return 0;
}

/*
 * MME Configuration Update
 */

int MME_handle_MME_CONFIGURATION_UPDATE_FAILURE(instance_t instance, sctp_assoc_t assoc_id, uint32_t stream, M3AP_M3AP_PDU_t *pdu)
{
  AssertFatal(1==0,"Not implemented yet\n");
}

int MME_handle_MME_CONFIGURATION_UPDATE_ACKNOWLEDGE(instance_t instance,
                                                    sctp_assoc_t assoc_id,
                                                    uint32_t stream,
                                                    M3AP_M3AP_PDU_t *pdu)
{
  AssertFatal(1==0,"Not implemented yet\n");
}


/*
 * MCE Configuration Update
 */

int MME_handle_MCE_CONFIGURATION_UPDATE(instance_t instance, sctp_assoc_t assoc_id, uint32_t stream, M3AP_M3AP_PDU_t *pdu)
{
  AssertFatal(1==0,"Not implemented yet\n");
}


/*
 * Error Indication
 */

int MME_handle_ERROR_INDICATION(instance_t instance, sctp_assoc_t assoc_id, uint32_t stream, M3AP_M3AP_PDU_t *pdu)
{
  AssertFatal(1==0,"Not implemented yet\n");
}

int MME_send_ERROR_INDICATION(instance_t instance, M3AP_ErrorIndication_t *ErrorIndication) {
  AssertFatal(1==0,"Not implemented yet\n");
}


/*
 * Session Update Request
 */
int MME_send_MBMS_SESSION_UPDATE_REQUEST(instance_t instance, m3ap_mbms_session_update_req_t * m3ap_mbms_session_update_req){
  M3AP_M3AP_PDU_t          pdu; 
  M3AP_MBMSSessionUpdateRequest_t        *out;
  M3AP_MBMSSessionUpdateRequest_IEs_t    *ie;

  uint8_t *buffer;
  uint32_t len;

  /* Create */
  /* 0. pdu Type */
  memset(&pdu, 0, sizeof(pdu));
  pdu.present = M3AP_M3AP_PDU_PR_initiatingMessage;
  pdu.choice.initiatingMessage.procedureCode = M3AP_ProcedureCode_id_mBMSsessionUpdate;
  pdu.choice.initiatingMessage.criticality   = M3AP_Criticality_reject;
  pdu.choice.initiatingMessage.value.present = M3AP_InitiatingMessage__value_PR_MBMSSessionUpdateRequest;
  out = &pdu.choice.initiatingMessage.value.choice.MBMSSessionUpdateRequest; 

  /* mandatory */
  /* c1. MME_MBMS_M3AP_ID (integer value) */ //long
  ie = (M3AP_MBMSSessionUpdateRequest_IEs_t *)calloc(1, sizeof(M3AP_MBMSSessionUpdateRequest_IEs_t));
  ie->id                        = M3AP_ProtocolIE_ID_id_MME_MBMS_M3AP_ID;
  ie->criticality               = M3AP_Criticality_reject;
  ie->value.present             = M3AP_MBMSSessionUpdateRequest_IEs__value_PR_MME_MBMS_M3AP_ID;
  asn1cSeqAdd(&out->protocolIEs.list, ie);

  /* mandatory */
  /* c2. MCE_MBMS_M3AP_ID (integer value) */ //long
  ie = (M3AP_MBMSSessionUpdateRequest_IEs_t *)calloc(1, sizeof(M3AP_MBMSSessionUpdateRequest_IEs_t));
  ie->id                        = M3AP_ProtocolIE_ID_id_MCE_MBMS_M3AP_ID;
  ie->criticality               = M3AP_Criticality_reject;
  ie->value.present             = M3AP_MBMSSessionUpdateRequest_IEs__value_PR_MCE_MBMS_M3AP_ID;

  asn1cSeqAdd(&out->protocolIEs.list, ie);

   /* mandatory */
  /* c2. TMGI */ 
  ie = (M3AP_MBMSSessionUpdateRequest_IEs_t *)calloc(1, sizeof(M3AP_MBMSSessionUpdateRequest_IEs_t));
  ie->id                        = M3AP_ProtocolIE_ID_id_TMGI; 
  ie->criticality               = M3AP_Criticality_reject;
  ie->value.present             = M3AP_MBMSSessionUpdateRequest_IEs__value_PR_TMGI;
  M3AP_TMGI_t	*tmgi 		= &ie->value.choice.TMGI;
  {
	  MCC_MNC_TO_PLMNID(0,0,3,&tmgi->pLMNidentity);
	  uint8_t TMGI[5] = {4,3,2,1,0};
	  OCTET_STRING_fromBuf(&tmgi->serviceID,(const char*)&TMGI[2],3);
  }
  asn1cSeqAdd(&out->protocolIEs.list, ie);
  /* optional */
  /* c2. MBMS_Session_ID */
  if(0){
	  ie = (M3AP_MBMSSessionUpdateRequest_IEs_t *)calloc(1, sizeof(M3AP_MBMSSessionUpdateRequest_IEs_t));
	  ie->id                        = M3AP_ProtocolIE_ID_id_MBMS_Session_ID;
	  ie->criticality               = M3AP_Criticality_ignore;
	  ie->value.present             = M3AP_MBMSSessionUpdateRequest_IEs__value_PR_MBMS_Session_ID;

	  asn1cSeqAdd(&out->protocolIEs.list, ie);
  }
  /* mandatory */
  /* c2. MBMS_E_RAB_QoS_Parameters */ 
  ie = (M3AP_MBMSSessionUpdateRequest_IEs_t *)calloc(1, sizeof(M3AP_MBMSSessionUpdateRequest_IEs_t));
  ie->id                        = M3AP_ProtocolIE_ID_id_MBMS_E_RAB_QoS_Parameters; 
  ie->criticality               = M3AP_Criticality_reject;
  ie->value.present             = M3AP_MBMSSessionUpdateRequest_IEs__value_PR_MBMS_E_RAB_QoS_Parameters;
  M3AP_MBMS_E_RAB_QoS_Parameters_t * mbms_e_rab_qos_parameters = &ie->value.choice.MBMS_E_RAB_QoS_Parameters;
  {
	mbms_e_rab_qos_parameters->qCI=1;
  }

  asn1cSeqAdd(&out->protocolIEs.list, ie);
  /* mandatory */
  /* c2. MBMS_Session_Duration */ 
  ie = (M3AP_MBMSSessionUpdateRequest_IEs_t *)calloc(1, sizeof(M3AP_MBMSSessionUpdateRequest_IEs_t));
  ie->id                        = M3AP_ProtocolIE_ID_id_MBMS_Session_Duration; 
  ie->criticality               = M3AP_Criticality_reject;
  ie->value.present             = M3AP_MBMSSessionUpdateRequest_IEs__value_PR_MBMS_Session_Duration; 
  M3AP_MBMS_Session_Duration_t * mbms_session_duration = &ie->value.choice.MBMS_Session_Duration;
  {
	uint8_t duration[5] = {4,3,2,1,0};
	OCTET_STRING_fromBuf(mbms_session_duration,(const char*)&duration[2],3);
  }
  asn1cSeqAdd(&out->protocolIEs.list, ie);
  /* optional */
  /* c2 MBMS_Service_Area */
  if(0){
	  ie = (M3AP_MBMSSessionUpdateRequest_IEs_t *)calloc(1, sizeof(M3AP_MBMSSessionUpdateRequest_IEs_t));
	  ie->id                        = M3AP_ProtocolIE_ID_id_MBMS_Service_Area;
	  ie->criticality               = M3AP_Criticality_ignore;
	  ie->value.present             = M3AP_MBMSSessionUpdateRequest_IEs__value_PR_MBMS_Service_Area;

	  asn1cSeqAdd(&out->protocolIEs.list, ie);
  }
  /* mandatory */
  /* c2 MinimumTimeToMBMSDataTransfer */
  ie = (M3AP_MBMSSessionUpdateRequest_IEs_t *)calloc(1, sizeof(M3AP_MBMSSessionUpdateRequest_IEs_t));
  ie->id                        = M3AP_ProtocolIE_ID_id_MinimumTimeToMBMSDataTransfer; 
  ie->criticality               = M3AP_Criticality_reject;
  ie->value.present             = M3AP_MBMSSessionUpdateRequest_IEs__value_PR_MinimumTimeToMBMSDataTransfer; 
  M3AP_MinimumTimeToMBMSDataTransfer_t * minimumtimetombmsdatatransfer = &ie->value.choice.MinimumTimeToMBMSDataTransfer;
  {
	uint8_t duration[5] = {4,3,2,1,0};
	OCTET_STRING_fromBuf(minimumtimetombmsdatatransfer,(const char*)&duration[2],1);
  }

  asn1cSeqAdd(&out->protocolIEs.list, ie);
  /* optional */
  /* c2 TNL_Information */
  if(0){
	  ie = (M3AP_MBMSSessionUpdateRequest_IEs_t *)calloc(1, sizeof(M3AP_MBMSSessionUpdateRequest_IEs_t));
	  ie->id                        = M3AP_ProtocolIE_ID_id_TNL_Information; 
	  ie->criticality               = M3AP_Criticality_ignore;
	  ie->value.present             = M3AP_MBMSSessionUpdateRequest_IEs__value_PR_TNL_Information; 
	  M3AP_TNL_Information_t * tnl_information = &ie->value.choice.TNL_Information;
	  {
		OCTET_STRING_fromBuf(&tnl_information->iPMCAddress,"1204",strlen("1234"));
		OCTET_STRING_fromBuf(&tnl_information->iPSourceAddress,"1204",strlen("1234"));
		OCTET_STRING_fromBuf(&tnl_information->gTP_DLTEID,"1204",strlen("1234"));
	  }
	  asn1cSeqAdd(&out->protocolIEs.list, ie);
  }
  /* optional */
  /* c2 Time_ofMBMS_DataTransfer */
  if(0){
	  ie = (M3AP_MBMSSessionUpdateRequest_IEs_t *)calloc(1, sizeof(M3AP_MBMSSessionUpdateRequest_IEs_t));
	  ie->id                        = M3AP_ProtocolIE_ID_id_Time_ofMBMS_DataTransfer; 
	  ie->criticality               = M3AP_Criticality_ignore;
	  ie->value.present             = M3AP_MBMSSessionUpdateRequest_IEs__value_PR_Absolute_Time_ofMBMS_Data; 
	  asn1cSeqAdd(&out->protocolIEs.list, ie);
  }
  /* optional */
  /* c2 MBMS_Cell_List */
  if(0){
	  ie = (M3AP_MBMSSessionUpdateRequest_IEs_t *)calloc(1, sizeof(M3AP_MBMSSessionUpdateRequest_IEs_t));
	  ie->id                        = M3AP_ProtocolIE_ID_id_MBMS_Cell_List; 
	  ie->criticality               = M3AP_Criticality_ignore;
	  ie->value.present             = M3AP_MBMSSessionUpdateRequest_IEs__value_PR_MBMS_Cell_List; 
	  M3AP_MBMS_Cell_List_t * mbms_cell_list = &ie->value.choice.MBMS_Cell_List;
	  M3AP_ECGI_t * ecgi = (M3AP_ECGI_t*)calloc(1,sizeof(M3AP_ECGI_t));	
	  {
		asn1cSeqAdd(&mbms_cell_list->list,ecgi);
	  }
	  asn1cSeqAdd(&out->protocolIEs.list, ie);
  }

  /* encode */
  if (m3ap_encode_pdu(&pdu,&buffer,&len) < 0){
        return -1;
  }

  m3ap_MME_itti_send_sctp_data_req(instance, m3ap_mme_data_from_mce->assoc_id,buffer,len,0);
  return 0;
}

int MME_handle_MBMS_SESSION_UPDATE_RESPONSE(instance_t instance, sctp_assoc_t assoc_id, uint32_t stream, M3AP_M3AP_PDU_t *pdu)
{
  LOG_D(M3AP, "MME_handle_MBMS_SESSION_UPDATE_RESPONSE\n");

   AssertFatal(pdu->present == M3AP_M3AP_PDU_PR_successfulOutcome,
               "pdu->present != M3AP_M3AP_PDU_PR_successfulOutcome\n");
   AssertFatal(pdu->choice.successfulOutcome.procedureCode  == M3AP_ProcedureCode_id_mBMSsessionUpdate,
               "pdu->choice.successfulOutcome->procedureCode != M3AP_ProcedureCode_id_sessionUpdate\n");
   AssertFatal(pdu->choice.successfulOutcome.criticality  == M3AP_Criticality_reject,
               "pdu->choice.successfulOutcome->criticality != M3AP_Criticality_reject\n");
   AssertFatal(pdu->choice.successfulOutcome.value.present  == M3AP_SuccessfulOutcome__value_PR_MBMSSessionUpdateResponse,
               "pdu->choice.successfulOutcome.value.present != M3AP_SuccessfulOutcome__value_PR_MBMSSessionUpdateResponse\n");


  M3AP_MBMSSessionUpdateResponse_t    *in = &pdu->choice.successfulOutcome.value.choice.MBMSSessionUpdateResponse;
  M3AP_MBMSSessionUpdateResponse_IEs_t  *ie;
  int MME_MBMS_M3AP_ID=-1;
  int MCE_MBMS_M3AP_ID=-1;


  MessageDef *msg_g = itti_alloc_new_message(TASK_M3AP_MME, 0,M3AP_MBMS_SESSION_UPDATE_RESP); //TODO

  LOG_D(M3AP, "M3AP: SessionUpdate-Resp: protocolIEs.list.count %d\n",
         in->protocolIEs.list.count);
  for (int i=0;i < in->protocolIEs.list.count; i++) {
     ie = in->protocolIEs.list.array[i];
     switch (ie->id) {
     case M3AP_ProtocolIE_ID_id_MME_MBMS_M3AP_ID:
       AssertFatal(ie->criticality == M3AP_Criticality_reject,
                   "ie->criticality != M3AP_Criticality_reject\n");
       AssertFatal(ie->value.present == M3AP_MBMSSessionUpdateResponse_IEs__value_PR_MME_MBMS_M3AP_ID,
                   "ie->value.present != M3AP_sessionUpdateResponse_IEs__value_PR_MME_MBMS_M3AP_ID\n");
       MME_MBMS_M3AP_ID=ie->value.choice.MME_MBMS_M3AP_ID;
       LOG_D(M3AP, "M3AP: SessionUpdate-Resp: MME_MBMS_M3AP_ID %d\n",
             MME_MBMS_M3AP_ID);
       break;
      case M3AP_ProtocolIE_ID_id_MCE_MBMS_M3AP_ID:
       AssertFatal(ie->criticality == M3AP_Criticality_reject,
                   "ie->criticality != M3AP_Criticality_reject\n");
       AssertFatal(ie->value.present == M3AP_MBMSSessionUpdateResponse_IEs__value_PR_MCE_MBMS_M3AP_ID,
                   "ie->value.present != M3AP_sessionUpdateResponse_IEs__value_PR_MCE_MBMS_M3AP_ID\n");
       MCE_MBMS_M3AP_ID=ie->value.choice.MCE_MBMS_M3AP_ID;
       LOG_D(M3AP, "M3AP: SessionUpdate-Resp: MCE_MBMS_M3AP_ID %d\n",
             MCE_MBMS_M3AP_ID);
       break;
     }
  }

  itti_send_msg_to_task(TASK_MME_APP, ENB_MODULE_ID_TO_INSTANCE(assoc_id), msg_g);

  return 0;

}

int MME_handle_MBMS_SESSION_UPDATE_FAILURE(instance_t instance, sctp_assoc_t assoc_id, uint32_t stream, M3AP_M3AP_PDU_t *pdu)
{
  AssertFatal(1==0,"Not implemented yet\n");
}

int MME_handle_MBMS_SERVICE_COUNTING_RESPONSE(instance_t instance, sctp_assoc_t assoc_id, uint32_t stream, M3AP_M3AP_PDU_t *pdu)
{
  AssertFatal(1==0,"Not implemented yet\n");
}

int MME_handle_MBMS_SESSION_COUNTING_FAILURE(instance_t instance, sctp_assoc_t assoc_id, uint32_t stream, M3AP_M3AP_PDU_t *pdu)
{
  AssertFatal(1==0,"Not implemented yet\n");

}


/*
 * Service Counting Results Report
 */

int MME_handle_MBMS_SESSION_COUNTING_RESULTS_REPORT(instance_t instance,
                                                    sctp_assoc_t assoc_id,
                                                    uint32_t stream,
                                                    M3AP_M3AP_PDU_t *pdu)
{
  AssertFatal(1==0,"Not implemented yet\n");

}


/*
 * Overload Notification
 */
int MME_handle_MBMS_OVERLOAD_NOTIFICATION(instance_t instance, sctp_assoc_t assoc_id, uint32_t stream, M3AP_M3AP_PDU_t *pdu)
{
  AssertFatal(1==0,"Not implemented yet\n");
 
}
