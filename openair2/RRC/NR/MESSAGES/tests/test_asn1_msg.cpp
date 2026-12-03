/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include <gtest/gtest.h>
#include <cstring>
#ifdef __cplusplus
extern "C" {
#endif
#include "openair2/RRC/NR/MESSAGES/asn1_msg.h"
#include "common/ran_context.h"
#include <stdbool.h>
#include "common/utils/assertions.h"
#include "common/utils/LOG/log.h"
#include "NR_DRB-ToAddMod.h"
#include "NR_DRB-ToAddModList.h"
#include "NR_DL-DCCH-Message.h"
#include "NR_UL-CCCH-Message.h"
#include "NR_UL-DCCH-Message.h"
#include "NR_SRB-ToAddModList.h"
#include "NR_InterFreqCarrierFreqInfo.h"
#include "ds/byte_array.h"
#include "common/utils/nr/nr_common.h"
#include "common/utils/oai_asn1.h"
#include "NR_SIB2.h"
#include "NR_SIB3.h"
#include "NR_SIB4.h"
#include "NR_IntraFreqNeighCellInfo.h"
#include "NR_IntraFreqNeighCellList.h"
#include "NR_InterFreqCarrierFreqInfo.h"
#include "NR_InterFreqNeighCellInfo.h"
#include "NR_InterFreqNeighCellList.h"
#include "asn_application.h"
#include "NR_PCCH-Message.h"
#include "NR_PagingRecord.h"
#include "openair3/UTILS/conversions.h"
RAN_CONTEXT_t RC;
#ifdef __cplusplus
}
#endif

static NR_SIB2_t *encode_and_decode_sib2(const NR_SIB2_t *sib2, byte_array_t *ba_out)
{
  *ba_out = do_SIB2_NR(sib2);
  EXPECT_GT(ba_out->len, 0);
  EXPECT_NE(ba_out->buf, nullptr);

  NR_SIB2_t *decoded = nullptr;
  asn_dec_rval_t dec = uper_decode(nullptr, &asn_DEF_NR_SIB2, (void **)&decoded, ba_out->buf, ba_out->len, 0, 0);
  EXPECT_EQ(dec.code, RC_OK);
  EXPECT_NE(decoded, nullptr);
  return decoded;
}

static NR_SIB3_t *encode_and_decode_sib3(const NR_SIB3_t *sib3, byte_array_t *ba_out)
{
  *ba_out = do_SIB3_NR(sib3);
  EXPECT_GT(ba_out->len, 0);
  EXPECT_NE(ba_out->buf, nullptr);

  NR_SIB3_t *decoded = nullptr;
  asn_dec_rval_t dec = uper_decode(nullptr, &asn_DEF_NR_SIB3, (void **)&decoded, ba_out->buf, ba_out->len, 0, 0);
  EXPECT_EQ(dec.code, RC_OK);
  EXPECT_NE(decoded, nullptr);
  return decoded;
}

static NR_SIB4_t *encode_and_decode_sib4(NR_SIB4_t *sib4, byte_array_t *ba_out)
{
  *ba_out = do_SIB4_NR(sib4);
  EXPECT_GT(ba_out->len, 0);
  EXPECT_NE(ba_out->buf, nullptr);

  NR_SIB4_t *decoded = nullptr;
  asn_dec_rval_t dec = uper_decode(nullptr, &asn_DEF_NR_SIB4, (void **)&decoded, ba_out->buf, ba_out->len, 0, 0);
  EXPECT_EQ(dec.code, RC_OK);
  EXPECT_NE(decoded, nullptr);
  return decoded;
}

TEST(nr_asn1, rrc_reject)
{
  unsigned char buf[1000];
  EXPECT_GT(do_RRCReject(buf), 0);
}

TEST(nr_asn1, sa_capability_enquiry)
{
  unsigned char buf[1000];
  EXPECT_GT(do_NR_SA_UECapabilityEnquiry(buf, 0, 78), 0);
}

TEST(nr_asn1, rrc_reconfiguration_complete_for_nsa)
{
  unsigned char buf[1000];
  EXPECT_GT(do_NR_RRCReconfigurationComplete_for_nsa(buf, 1000, 0), 0);
}

TEST(nr_asn1, ul_information_transfer)
{
  unsigned char *buf = NULL;
  unsigned char pdu[20] = {0};
  EXPECT_GT(do_NR_ULInformationTransfer(&buf, 20, pdu), 0);
  EXPECT_NE(buf, nullptr);
  free(buf);
}

TEST(nr_asn1, rrc_reestablishment_request)
{
  unsigned char buf[1000];
  const uint16_t c_rnti = 1;
  const uint32_t cell_id = 177;
  EXPECT_GT(do_RRCReestablishmentRequest(buf, NR_ReestablishmentCause_reconfigurationFailure, cell_id, c_rnti, 0), 0);
}

TEST(nr_asn1, rrc_reestablishment)
{
  unsigned char buf[1000];
  const uint8_t nh_ncc = 0;
  EXPECT_GT(do_RRCReestablishment(nh_ncc, buf, 1000, 0), 0);
}

TEST(nr_asn1, rrc_resume_request)
{
  const uint32_t short_i_rnti = 0x123456;
  const uint32_t i_rnti = 0xAB000000 | short_i_rnti; // bits above the 24-bit shortI-RNTI must not be encoded
  const uint16_t resume_mac_i = 0xBEEF;
  byte_array_t ba = do_RRCResumeRequest(i_rnti, resume_mac_i, NR_ResumeCause_mt_Access);
  ASSERT_NE(ba.buf, nullptr);
  ASSERT_EQ(ba.len, 6u); // must fit the 48-bit CCCH

  NR_UL_CCCH_Message_t *msg = nullptr;
  asn_dec_rval_t dec = uper_decode_complete(nullptr, &asn_DEF_NR_UL_CCCH_Message, (void **)&msg, ba.buf, ba.len);
  ASSERT_EQ(dec.code, RC_OK);
  ASSERT_EQ(msg->message.present, NR_UL_CCCH_MessageType_PR_c1);
  ASSERT_EQ(msg->message.choice.c1->present, NR_UL_CCCH_MessageType__c1_PR_rrcResumeRequest);
  const NR_RRCResumeRequest_IEs_t *ies = &msg->message.choice.c1->choice.rrcResumeRequest->rrcResumeRequest;
  EXPECT_EQ(BIT_STRING_to_uint64(&ies->resumeIdentity), short_i_rnti);
  EXPECT_EQ(BIT_STRING_to_uint64(&ies->resumeMAC_I), resume_mac_i);
  EXPECT_EQ(ies->resumeCause, NR_ResumeCause_mt_Access);
  ASN_STRUCT_FREE(asn_DEF_NR_UL_CCCH_Message, msg);
  free_byte_array(ba);
}

/* Decode a DL-DCCH message of the given type; nullptr on failure, else to be freed by the caller */
static NR_DL_DCCH_Message_t *decode_dl_dcch(const uint8_t *buf, size_t size, NR_DL_DCCH_MessageType__c1_PR type)
{
  NR_DL_DCCH_Message_t *msg = nullptr;
  asn_dec_rval_t dec = uper_decode_complete(nullptr, &asn_DEF_NR_DL_DCCH_Message, (void **)&msg, buf, size);
  if (dec.code == RC_OK && msg->message.present == NR_DL_DCCH_MessageType_PR_c1 && msg->message.choice.c1->present == type)
    return msg;
  ASN_STRUCT_FREE(asn_DEF_NR_DL_DCCH_Message, msg);
  return nullptr;
}

/* RRCRelease without and with suspendConfig */
TEST(nr_asn1, rrc_suspend)
{
  const uint64_t cell_ids[] = {0x123456789, 0xFEDCBA987}; // 36 bits
  nr_rrc_release_suspend_params_t suspend = {};
  suspend.full_i_rnti = 0xA1B2C3D4E5;
  suspend.cell_ids = cell_ids;
  suspend.n_cells = sizeofArray(cell_ids);
  suspend.next_hop_chaining_count = 5;
  suspend.ran_paging_cycle_rf = 64;

  for (bool with_suspend : {false, true}) {
    SCOPED_TRACE(with_suspend ? "with suspendConfig" : "without suspendConfig");
    uint8_t buf[1000];
    const int size = do_NR_RRCRelease(buf, sizeof(buf), 2, with_suspend ? &suspend : nullptr);
    ASSERT_GT(size, 0);

    NR_DL_DCCH_Message_t *msg = decode_dl_dcch(buf, size, NR_DL_DCCH_MessageType__c1_PR_rrcRelease);
    ASSERT_NE(msg, nullptr);
    const NR_RRCRelease_t *release = msg->message.choice.c1->choice.rrcRelease;
    EXPECT_EQ(release->rrc_TransactionIdentifier, 2);
    ASSERT_EQ(release->criticalExtensions.present, NR_RRCRelease__criticalExtensions_PR_rrcRelease);
    const NR_RRCRelease_IEs_t *ies = release->criticalExtensions.choice.rrcRelease;
    const NR_SuspendConfig_t *sc = ies->suspendConfig;
    if (with_suspend) {
      EXPECT_EQ(ies->deprioritisationReq, nullptr);
      ASSERT_NE(sc, nullptr);
      EXPECT_EQ(BIT_STRING_to_uint64(&sc->fullI_RNTI), suspend.full_i_rnti);
      EXPECT_EQ(BIT_STRING_to_uint64(&sc->shortI_RNTI), 0xC3D4E5U);
      EXPECT_EQ(sc->ran_PagingCycle, NR_PagingCycle_rf64);
      EXPECT_EQ(sc->nextHopChainingCount, suspend.next_hop_chaining_count);
      ASSERT_NE(sc->ran_NotificationAreaInfo, nullptr);
      ASSERT_EQ(sc->ran_NotificationAreaInfo->present, NR_RAN_NotificationAreaInfo_PR_cellList);
      const NR_PLMN_RAN_AreaCellList_t *cell_list = sc->ran_NotificationAreaInfo->choice.cellList;
      ASSERT_EQ(cell_list->list.count, 1);
      const NR_PLMN_RAN_AreaCell_t *plmn_cells = cell_list->list.array[0];
      EXPECT_EQ(plmn_cells->plmn_Identity, nullptr);
      ASSERT_EQ(plmn_cells->ran_AreaCells.list.count, 2);
      for (int i = 0; i < 2; i++)
        EXPECT_EQ(BIT_STRING_to_uint64(plmn_cells->ran_AreaCells.list.array[i]), cell_ids[i]);
    } else {
      EXPECT_EQ(sc, nullptr);
      const auto *req = ies->deprioritisationReq;
      ASSERT_NE(req, nullptr);
      EXPECT_EQ(req->deprioritisationType, NR_RRCRelease_IEs__deprioritisationReq__deprioritisationType_nr);
      EXPECT_EQ(req->deprioritisationTimer, NR_RRCRelease_IEs__deprioritisationReq__deprioritisationTimer_min10);
    }
    ASN_STRUCT_FREE(asn_DEF_NR_DL_DCCH_Message, msg);
  }
}

static NR_DRB_ToAddModList_t *make_drb_config_list(void)
{
  NR_DRB_ToAddModList_t *list = (NR_DRB_ToAddModList_t *)calloc_or_fail(1, sizeof(*list));
  for (int i = 1; i <= 2; i++) {
    NR_DRB_ToAddMod_t *drb = (NR_DRB_ToAddMod_t *)calloc_or_fail(1, sizeof(*drb));
    ASN_SEQUENCE_ADD(&list->list, drb);
    drb->drb_Identity = i;
    drb->reestablishPDCP = (long *)calloc_or_fail(1, sizeof(*drb->reestablishPDCP));
    *drb->reestablishPDCP = 0;
  }
  return list;
}

/* SRB2 and the DRBs must be re-established on resume (TS 38.331 clause 6.3.2, reestablishPDCP) */
TEST(nr_asn1, rrc_resume)
{
  NR_SRB_ToAddModList_t *srbs = (NR_SRB_ToAddModList_t *)calloc_or_fail(1, sizeof(*srbs));
  NR_SRB_ToAddMod_t *srb2 = (NR_SRB_ToAddMod_t *)calloc_or_fail(1, sizeof(*srb2));
  srb2->srb_Identity = 2;
  srb2->reestablishPDCP = (long *)calloc_or_fail(1, sizeof(*srb2->reestablishPDCP));
  *srb2->reestablishPDCP = NR_SRB_ToAddMod__reestablishPDCP_true;
  ASSERT_EQ(asn_sequence_add(&srbs->list, srb2), 0);

  uint8_t cgc[] = {0x01, 0x02, 0x03};
  nr_rrc_resume_params_t params = {};
  params.transaction_id = 1;
  params.masterCellGroup = {.len = sizeof(cgc), .buf = cgc};
  params.srb_config_list = srbs;
  params.drb_config_list = make_drb_config_list();
  byte_array_t ba = do_RRCResume(&params);
  ASSERT_NE(ba.buf, nullptr);
  ASSERT_GT(ba.len, 0u);

  NR_DL_DCCH_Message_t *msg = decode_dl_dcch(ba.buf, ba.len, NR_DL_DCCH_MessageType__c1_PR_rrcResume);
  ASSERT_NE(msg, nullptr);
  const NR_RRCResume_t *resume = msg->message.choice.c1->choice.rrcResume;
  EXPECT_EQ(resume->rrc_TransactionIdentifier, params.transaction_id);
  ASSERT_EQ(resume->criticalExtensions.present, NR_RRCResume__criticalExtensions_PR_rrcResume);
  const NR_RRCResume_IEs_t *ies = resume->criticalExtensions.choice.rrcResume;
  ASSERT_NE(ies->masterCellGroup, nullptr);
  ASSERT_EQ(ies->masterCellGroup->size, sizeof(cgc));
  EXPECT_EQ(memcmp(ies->masterCellGroup->buf, cgc, sizeof(cgc)), 0);
  const NR_RadioBearerConfig_t *rbc = ies->radioBearerConfig;
  ASSERT_NE(rbc, nullptr);
  ASSERT_NE(rbc->srb_ToAddModList, nullptr);
  ASSERT_EQ(rbc->srb_ToAddModList->list.count, 1);
  const NR_SRB_ToAddMod_t *srb = rbc->srb_ToAddModList->list.array[0];
  EXPECT_EQ(srb->srb_Identity, 2);
  ASSERT_NE(srb->reestablishPDCP, nullptr);
  EXPECT_EQ(*srb->reestablishPDCP, NR_SRB_ToAddMod__reestablishPDCP_true);
  ASSERT_NE(rbc->drb_ToAddModList, nullptr);
  ASSERT_EQ(rbc->drb_ToAddModList->list.count, 2);
  for (int i = 0; i < 2; i++) {
    const NR_DRB_ToAddMod_t *drb = rbc->drb_ToAddModList->list.array[i];
    EXPECT_EQ(drb->drb_Identity, i + 1);
    ASSERT_NE(drb->reestablishPDCP, nullptr);
    EXPECT_EQ(*drb->reestablishPDCP, NR_DRB_ToAddMod__reestablishPDCP_true);
  }
  ASN_STRUCT_FREE(asn_DEF_NR_DL_DCCH_Message, msg);
  free_byte_array(ba);
}

TEST(nr_asn1, rrc_resume_complete)
{
  byte_array_t ba = do_RRCResumeComplete(2);
  ASSERT_NE(ba.buf, nullptr);
  ASSERT_GT(ba.len, 0u);

  NR_UL_DCCH_Message_t *msg = nullptr;
  asn_dec_rval_t dec = uper_decode_complete(nullptr, &asn_DEF_NR_UL_DCCH_Message, (void **)&msg, ba.buf, ba.len);
  ASSERT_EQ(dec.code, RC_OK);
  ASSERT_EQ(msg->message.present, NR_UL_DCCH_MessageType_PR_c1);
  ASSERT_EQ(msg->message.choice.c1->present, NR_UL_DCCH_MessageType__c1_PR_rrcResumeComplete);
  const NR_RRCResumeComplete_t *complete = msg->message.choice.c1->choice.rrcResumeComplete;
  EXPECT_EQ(complete->rrc_TransactionIdentifier, 2);
  EXPECT_EQ(complete->criticalExtensions.present, NR_RRCResumeComplete__criticalExtensions_PR_rrcResumeComplete);
  ASN_STRUCT_FREE(asn_DEF_NR_UL_DCCH_Message, msg);
  free_byte_array(ba);
}

static void encode_decode_paging(nr_paging_params_t params, nr_paging_params_t *decoded_params)
{
  byte_array_t msg = do_NR_Paging(1, &params);
  ASSERT_NE(msg.buf, nullptr);
  ASSERT_GT(msg.len, 0u);

  int count = 0;
  int dec_ret = nr_pcch_decode(msg, decoded_params, &count);
  ASSERT_EQ(dec_ret, 0);
  ASSERT_GE(count, 1);

  free_byte_array(msg);
}

/* Encode NR Paging (PCCH) with do_NR_Paging, validate with nr_pcch_decode (same decoder as UE). */
TEST(nr_asn1, paging)
{
  nr_paging_params_t decoded_params[NR_PCCH_MAX_PAGING_RECORDS];

  /* Full 48-bit identity (AMF Set ID + Pointer + M-TMSI) */
  {
    const uint64_t fiveg_s_tmsi = nr_construct_5g_s_tmsi(1, 0, 0xc00006f8U);
    EXPECT_EQ(fiveg_s_tmsi, 0x0040c00006f8ULL);
    nr_paging_params_t params = {.ue_identity_type = NR_PagingUE_Identity_PR_ng_5G_S_TMSI,
                                 .ue_identity = {.fiveg_s_tmsi = fiveg_s_tmsi},
                                 .access_type = false,
                                 .paging_cause = NULL};
    encode_decode_paging(params, decoded_params);
    EXPECT_EQ(decoded_params[0].ue_identity.fiveg_s_tmsi, fiveg_s_tmsi);
  }

  /* accessType enc/dec: encode with access_type true */
  {
    nr_paging_params_t params = {.ue_identity_type = NR_PagingUE_Identity_PR_ng_5G_S_TMSI,
                                 .ue_identity = {.fiveg_s_tmsi = nr_construct_5g_s_tmsi(0, 0, 0xDEADBEEFU)},
                                 .access_type = true,
                                 .paging_cause = NULL};
    encode_decode_paging(params, decoded_params);
    EXPECT_TRUE(decoded_params[0].access_type);
  }

  /* 3 PagingRecords in one PCCH */
  {
    const uint64_t tmsi[] = {nr_construct_5g_s_tmsi(1, 0, 0xc00006f8U),
                             nr_construct_5g_s_tmsi(2, 1, 0xdeadbeefU),
                             nr_construct_5g_s_tmsi(0, 0, 0x12345678U)};
    nr_paging_params_t params[3] = {
        {.ue_identity_type = NR_PagingUE_Identity_PR_ng_5G_S_TMSI, .ue_identity = {.fiveg_s_tmsi = tmsi[0]}},
        {.ue_identity_type = NR_PagingUE_Identity_PR_ng_5G_S_TMSI,
         .ue_identity = {.fiveg_s_tmsi = tmsi[1]},
         .access_type = true},
        {.ue_identity_type = NR_PagingUE_Identity_PR_ng_5G_S_TMSI, .ue_identity = {.fiveg_s_tmsi = tmsi[2]}},
    };

    byte_array_t msg = do_NR_Paging(3, params);
    ASSERT_NE(msg.buf, nullptr);
    ASSERT_GT(msg.len, 0u);

    int count = 0;
    ASSERT_EQ(nr_pcch_decode(msg, decoded_params, &count), 0);
    ASSERT_EQ(count, 3);
    for (int i = 0; i < 3; i++) {
      EXPECT_EQ(decoded_params[i].ue_identity.fiveg_s_tmsi, tmsi[i]);
      EXPECT_EQ(decoded_params[i].access_type, params[i].access_type);
    }

    free_byte_array(msg);
  }

  /* fullI-RNTI (40 bits): encode/decode roundtrip */
  const uint8_t test_full_i_rntis[][NR_PAGING_FULL_I_RNTI_SIZE] = {
      {0x00, 0x00, 0x00, 0x00, 0x00},
      {0xFF, 0xFF, 0xFF, 0xFF, 0xFF},
      {0x12, 0x34, 0x56, 0x78, 0x9A},
  };

  for (size_t i = 0; i < sizeofArray(test_full_i_rntis); i++) {
    nr_paging_params_t params = {.ue_identity_type = NR_PagingUE_Identity_PR_fullI_RNTI,
                                 .ue_identity = {.full_i_rnti = {0}},
                                 .access_type = false,
                                 .paging_cause = NULL};
    memcpy(params.ue_identity.full_i_rnti, test_full_i_rntis[i], NR_PAGING_FULL_I_RNTI_SIZE);

    encode_decode_paging(params, decoded_params);
    ASSERT_EQ(decoded_params[0].ue_identity_type, NR_PagingUE_Identity_PR_fullI_RNTI);
    ASSERT_EQ(memcmp(decoded_params[0].ue_identity.full_i_rnti, test_full_i_rntis[i], NR_PAGING_FULL_I_RNTI_SIZE), 0)
        << "Decoded fullI-RNTI should match original";
  }
}

void free_RRCReconfiguration_params(nr_rrc_reconfig_param_t params)
{
  ASN_STRUCT_FREE(asn_DEF_NR_MeasConfig, params.meas_config);
  ASN_STRUCT_FREE(asn_DEF_NR_DRB_ToAddModList, params.drb_config_list);
  ASN_STRUCT_FREE(asn_DEF_NR_SRB_ToAddModList, params.srb_config_list);
  ASN_STRUCT_FREE(asn_DEF_NR_SecurityConfig, params.security_config);
  for (int i = 0; i < params.num_nas_msg; i++)
    FREE_AND_ZERO_BYTE_ARRAY(params.dedicated_NAS_msg_list[i]);
}

static NR_SRB_ToAddModList_t *make_srb_config_list(void)
{
  NR_SRB_ToAddModList_t *list = (NR_SRB_ToAddModList_t *)calloc_or_fail(1, sizeof(*list));
  for (int i = 1; i <= 2; i++) {
    NR_SRB_ToAddMod_t *srb = (NR_SRB_ToAddMod_t *)calloc_or_fail(1, sizeof(*srb));
    ASN_SEQUENCE_ADD(&list->list, srb);
    srb->srb_Identity = i;
    srb->reestablishPDCP = (long *)calloc_or_fail(1, sizeof(*srb->reestablishPDCP));
    *srb->reestablishPDCP = 0;
  }
  return list;
}

// Encoding failure must not free caller-owned SRB/DRB lists.
TEST(nr_asn1, rrc_reconfiguration_encode_failure_keeps_params_owned)
{
  nr_rrc_reconfig_param_t params = {};
  params.srb_config_list = make_srb_config_list();
  params.drb_config_list = make_drb_config_list();

  int drb_rel[] = {3};
  params.drb_rel = drb_rel;
  params.n_drb_rel = 1;

  // A transaction ID outside 0..3 forces encoding failure.
  params.transaction_id = 4;

  byte_array_t msg = do_RRCReconfiguration(&params);

  EXPECT_EQ(msg.len, 0);
  free_byte_array(msg);

  free_RRCReconfiguration_params(params);
}

TEST(nr_asn1, rrc_reconfiguration)
{
  // nr_rrc_reconfig_param_t setup
  nr_rrc_reconfig_param_t params = {};
  params.srb_config_list = make_srb_config_list();
  params.drb_config_list = make_drb_config_list();
  int drb_rel[] = {3};
  params.drb_rel = drb_rel;
  params.n_drb_rel = 1;
  params.num_nas_msg = 2;
  params.masterKeyUpdate = false;
  params.nextHopChainingCount = 1;

  byte_array_t nas_pdu_1;
  nas_pdu_1.buf = (uint8_t *)malloc_or_fail(4);
  memcpy(nas_pdu_1.buf, "NAS1", 4);
  nas_pdu_1.len = 4;

  byte_array_t nas_pdu_2;
  nas_pdu_2.buf = (uint8_t *)malloc_or_fail(4);
  memcpy(nas_pdu_2.buf, "NAS2", 4);
  nas_pdu_2.len = 4;

  params.dedicated_NAS_msg_list[0] = nas_pdu_1;
  params.dedicated_NAS_msg_list[1] = nas_pdu_2;

  byte_array_t msg = do_RRCReconfiguration(&params);

  EXPECT_GT(msg.len, 0);
  EXPECT_NE(msg.buf, nullptr);

  LOG_D(NR_RRC, "RRCReconfiguration: Encoded (%ld bytes)\n", msg.len);

  free_byte_array(msg);
  free_RRCReconfiguration_params(params);
}

TEST(nr_asn1, rrc_reconfiguration_drb_release_only)
{
  int drb_rel[] = {3, 5};
  nr_rrc_reconfig_param_t params = {.drb_rel = drb_rel, .n_drb_rel = 2};
  byte_array_t msg = do_RRCReconfiguration(&params);

  NR_DL_DCCH_Message_t *dcch = nullptr;
  asn_dec_rval_t dec = uper_decode_complete(nullptr, &asn_DEF_NR_DL_DCCH_Message, (void **)&dcch, msg.buf, msg.len);
  const auto check_release = [&]() {
    ASSERT_EQ(dec.code, RC_OK);
    ASSERT_EQ(dcch->message.present, NR_DL_DCCH_MessageType_PR_c1);
    const auto *c1 = dcch->message.choice.c1;
    ASSERT_EQ(c1->present, NR_DL_DCCH_MessageType__c1_PR_rrcReconfiguration);
    const auto &ext = c1->choice.rrcReconfiguration->criticalExtensions;
    ASSERT_EQ(ext.present, NR_RRCReconfiguration__criticalExtensions_PR_rrcReconfiguration);
    const auto *rbc = ext.choice.rrcReconfiguration->radioBearerConfig;
    ASSERT_NE(rbc, nullptr);
    EXPECT_EQ(rbc->srb_ToAddModList, nullptr);
    EXPECT_EQ(rbc->drb_ToAddModList, nullptr);
    ASSERT_NE(rbc->drb_ToReleaseList, nullptr);
    const auto &list = rbc->drb_ToReleaseList->list;
    ASSERT_EQ(list.count, params.n_drb_rel);
    for (int i = 0; i < list.count; i++)
      EXPECT_EQ(*list.array[i], drb_rel[i]);
  };
  check_release();

  ASN_STRUCT_FREE(asn_DEF_NR_DL_DCCH_Message, dcch);
  free_byte_array(msg);
}

TEST(nr_asn1, sib2_basic_encode_decode)
{
  NR_SIB2_t *sib2 = (NR_SIB2_t *)calloc_or_fail(1, sizeof(*sib2));
  sib2->cellReselectionInfoCommon.q_Hyst = NR_SIB2__cellReselectionInfoCommon__q_Hyst_dB0;
  sib2->cellReselectionServingFreqInfo.cellReselectionPriority = 3;
  sib2->cellReselectionServingFreqInfo.threshServingLowP = 10;
  sib2->intraFreqCellReselectionInfo.q_RxLevMin = -56;
  sib2->intraFreqCellReselectionInfo.s_IntraSearchP = 22;
  sib2->intraFreqCellReselectionInfo.t_ReselectionNR = 1;
  sib2->intraFreqCellReselectionInfo.deriveSSB_IndexFromCell = true;

  byte_array_t ba = {};
  NR_SIB2_t *decoded = encode_and_decode_sib2(sib2, &ba);

  EXPECT_EQ(decoded->cellReselectionServingFreqInfo.cellReselectionPriority,
            sib2->cellReselectionServingFreqInfo.cellReselectionPriority);
  EXPECT_EQ(decoded->cellReselectionServingFreqInfo.threshServingLowP, sib2->cellReselectionServingFreqInfo.threshServingLowP);

  ASN_STRUCT_FREE(asn_DEF_NR_SIB2, sib2);
  ASN_STRUCT_FREE(asn_DEF_NR_SIB2, decoded);
  free_byte_array(ba);
}

TEST(nr_asn1, sib3_basic_encode_decode)
{
  NR_SIB3_t *sib3 = (NR_SIB3_t *)calloc_or_fail(1, sizeof(*sib3));
  sib3->intraFreqNeighCellList = (struct NR_IntraFreqNeighCellList *)calloc_or_fail(1, sizeof(*sib3->intraFreqNeighCellList));

  NR_IntraFreqNeighCellInfo_t *cell = (NR_IntraFreqNeighCellInfo_t *)calloc_or_fail(1, sizeof(*cell));
  cell->physCellId = 100;
  cell->q_OffsetCell = NR_Q_OffsetRange_dB0;
  ASN_SEQUENCE_ADD(&sib3->intraFreqNeighCellList->list, cell);

  byte_array_t ba = {};
  NR_SIB3_t *decoded = encode_and_decode_sib3(sib3, &ba);

  ASSERT_NE(decoded->intraFreqNeighCellList, nullptr);
  EXPECT_EQ(decoded->intraFreqNeighCellList->list.count, 1);
  EXPECT_EQ(decoded->intraFreqNeighCellList->list.array[0]->physCellId, cell->physCellId);

  ASN_STRUCT_FREE(asn_DEF_NR_SIB3, sib3);
  ASN_STRUCT_FREE(asn_DEF_NR_SIB3, decoded);
  free_byte_array(ba);
}

TEST(nr_asn1, sib4_basic_encode_decode)
{
  NR_SIB4_t *sib4 = (NR_SIB4_t *)calloc_or_fail(1, sizeof(*sib4));

  NR_InterFreqCarrierFreqInfo_t *carrier = (NR_InterFreqCarrierFreqInfo_t *)calloc_or_fail(1, sizeof(*carrier));
  carrier->dl_CarrierFreq = 2000;
  carrier->ssbSubcarrierSpacing = NR_SubcarrierSpacing_kHz15;
  carrier->deriveSSB_IndexFromCell = true;
  carrier->q_RxLevMin = -56;
  carrier->t_ReselectionNR = 1;
  carrier->threshX_HighP = 5;
  carrier->threshX_LowP = 3;
  carrier->interFreqNeighCellList = (struct NR_InterFreqNeighCellList *)calloc_or_fail(1, sizeof(*carrier->interFreqNeighCellList));

  NR_InterFreqNeighCellInfo_t *ncell = (NR_InterFreqNeighCellInfo_t *)calloc_or_fail(1, sizeof(*ncell));
  ncell->physCellId = 200;
  ncell->q_OffsetCell = NR_Q_OffsetRange_dB0;
  ASN_SEQUENCE_ADD(&carrier->interFreqNeighCellList->list, ncell);
  ASN_SEQUENCE_ADD(&sib4->interFreqCarrierFreqList.list, carrier);

  byte_array_t ba = {};
  NR_SIB4_t *decoded = encode_and_decode_sib4(sib4, &ba);

  ASSERT_GT(decoded->interFreqCarrierFreqList.list.count, 0);
  EXPECT_EQ(decoded->interFreqCarrierFreqList.list.array[0]->dl_CarrierFreq, carrier->dl_CarrierFreq);

  ASN_STRUCT_FREE(asn_DEF_NR_SIB4, sib4);
  ASN_STRUCT_FREE(asn_DEF_NR_SIB4, decoded);
  free_byte_array(ba);
}

TEST(nr_asn1, inter_freq_carrier_freq_info_ranges)
{
  NR_SIB4_t *sib4 = (NR_SIB4_t *)calloc_or_fail(1, sizeof(*sib4));
  ASN_SEQUENCE_ADD(&sib4->interFreqCarrierFreqList.list,
                   (NR_InterFreqCarrierFreqInfo_t *)calloc_or_fail(1, sizeof(NR_InterFreqCarrierFreqInfo_t)));

  NR_InterFreqCarrierFreqInfo_t *carrier = sib4->interFreqCarrierFreqList.list.array[0];
  carrier->dl_CarrierFreq = 640000;
  carrier->ssbSubcarrierSpacing = NR_SubcarrierSpacing_kHz30;
  carrier->deriveSSB_IndexFromCell = 1;
  carrier->threshX_HighP = 0;
  carrier->threshX_LowP = 0;

  NR_Q_OffsetRange_t *qoff = (NR_Q_OffsetRange_t *)calloc_or_fail(1, sizeof(*qoff));
  *qoff = 15; // arbitrary valid Q-OffsetRange enum
  carrier->q_OffsetFreq = qoff;

  // Optional threshX_Q struct
  carrier->threshX_Q = (decltype(carrier->threshX_Q))calloc_or_fail(1, sizeof(*carrier->threshX_Q));
  carrier->threshX_Q->threshX_HighQ = 0;
  carrier->threshX_Q->threshX_LowQ = 0;

  auto try_encode = [](NR_SIB4_t *s, bool expect_success) {
    byte_array_t ba = do_SIB4_NR(s);
    int len = (int)ba.len;
    if (expect_success) {
      EXPECT_GT(len, 0);
      EXPECT_NE(ba.buf, nullptr);
    } else {
      EXPECT_LE(len, 0);
    }
    free_byte_array(ba);
  };

  // Valid lower bounds for all constrained scalars
  carrier->q_RxLevMin = -70;
  carrier->t_ReselectionNR = 0;
  carrier->threshX_HighP = 0;
  carrier->threshX_LowP = 0;
  carrier->threshX_Q->threshX_HighQ = 0;
  carrier->threshX_Q->threshX_LowQ = 0;
  *qoff = 15;
  try_encode(sib4, true);

  // Invalid q_RxLevMin (below ASN.1 range)
  carrier->q_RxLevMin = -80;
  carrier->t_ReselectionNR = 0;
  try_encode(sib4, false);

  // Invalid t_ReselectionNR (above ASN.1 range)
  carrier->q_RxLevMin = -70;
  carrier->t_ReselectionNR = 8;
  try_encode(sib4, false);

  // Restore valid q_RxLevMin / t_ReselectionNR
  carrier->q_RxLevMin = -70;
  carrier->t_ReselectionNR = 0;

  // Invalid threshX_HighP (below 0)
  carrier->threshX_HighP = -1;
  try_encode(sib4, false);
  carrier->threshX_HighP = 0;

  // Invalid threshX_LowP (below 0)
  carrier->threshX_LowP = -1;
  try_encode(sib4, false);
  carrier->threshX_LowP = 0;

  // Invalid threshX_HighQ (below 0)
  carrier->threshX_Q->threshX_HighQ = -1;
  try_encode(sib4, false);
  carrier->threshX_Q->threshX_HighQ = 0;

  // Invalid threshX_LowQ (below 0)
  carrier->threshX_Q->threshX_LowQ = -1;
  try_encode(sib4, false);
  carrier->threshX_Q->threshX_LowQ = 0;

  // Invalid q_OffsetFreq (outside [-24,24] enum range)
  *qoff = 99;
  try_encode(sib4, false);

  ASN_STRUCT_FREE(asn_DEF_NR_SIB4, sib4);
}

int main(int argc, char **argv)
{
  logInit();
  testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
