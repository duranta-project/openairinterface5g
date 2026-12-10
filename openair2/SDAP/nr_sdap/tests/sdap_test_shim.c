/* SPDX-License-Identifier: LicenseRef-CSSL-1.0 */

#include "sdap_test_shim.h"
#include <arpa/inet.h>
#include <string.h>
#include "openair2/SDAP/nr_sdap/nr_sdap.h"
#include "openair2/SDAP/nr_sdap/nr_sdap_entity.h"
#include "openair2/LAYER2/nr_pdcp/nr_pdcp_oai_api.h"
#include "openair2/LAYER2/nr_l2_pool/nr_l2_pool.h"
#include "openair3/ocp-gtpu/gtp_itf.h"
#include "executables/softmodem-common.h"
#include "openair2/LAYER2/RLC/rlc.h"

/* stubs of what nr_sdap links against */

bool nr_pdcp_data_req_drb(protocol_ctxt_t *ctxt_pP,
                          const srb_flag_t srb_flagP,
                          const rb_id_t rb_id,
                          const mui_t muiP,
                          const confirm_t confirmP,
                          const sdu_size_t sdu_buffer_size,
                          unsigned char *const sdu_buffer,
                          const pdcp_transmission_mode_t mode,
                          const uint32_t *const sourceL2Id,
                          const uint32_t *const destinationL2Id)
{
  (void)srb_flagP;
  (void)muiP;
  (void)confirmP;
  (void)mode;
  (void)sourceL2Id;
  (void)destinationL2Id;
  test_on_pdcp(ctxt_pP->rntiMaybeUEid, rb_id, sdu_buffer, sdu_buffer_size);
  return test_pdcp_accept;
}

int test_pdcp_headroom;
bool test_pdcp_borrowed;

bool nr_pdcp_data_req_drb_pkt(protocol_ctxt_t *ctxt_pP, const rb_id_t rb_id, const mui_t muiP, pkt_t *sdu)
{
  (void)muiP;
  test_pdcp_headroom = pkt_headroom(sdu);
  test_pdcp_borrowed = pkt_is_borrowed(sdu);
  test_on_pdcp(ctxt_pP->rntiMaybeUEid, rb_id, pkt_data(sdu), pkt_len(sdu));
  pkt_free(sdu);
  return test_pdcp_accept;
}

void gtpv1uSendDirect(instance_t instance,
                      ue_id_t ue_id,
                      int bearer_id,
                      uint8_t *buf,
                      size_t len,
                      bool seqNumFlag,
                      bool npduNumFlag,
                      bool send_ddds,
                      uint32_t desired_buffer_size)
{
  (void)instance;
  (void)seqNumFlag;
  (void)npduNumFlag;
  (void)send_ddds;
  (void)desired_buffer_size;
  test_on_gtp(ue_id, bearer_id, -1, buf, len);
}

void gtpv1uSendDirectWithQFI(instance_t instance, ue_id_t ue_id, int bearer_id, int qfi, uint8_t *buf, size_t len)
{
  (void)instance;
  test_on_gtp(ue_id, bearer_id, qfi, buf, len);
}

static softmodem_params_t softmodem_params;
softmodem_params_t *get_softmodem_params(void)
{
  return &softmodem_params;
}

/* shim */

static instance_t gtp_instance;

void shim_init(void)
{
  N3GTPUInst = &gtp_instance;
}

static nr_sdap_entity_t *entity_of(uint64_t ue_id, int pdusession_id)
{
  nr_sdap_entity_t *entity = nr_sdap_get_entity(ue_id, pdusession_id);
  AssertFatal(entity != NULL, "no SDAP entity for UE %lu PDU session %d\n", ue_id, pdusession_id);
  return entity;
}

void shim_add_drb(bool is_gnb, uint64_t ue_id, int pdusession_id, const shim_drb_t *drb)
{
  NR_QFI_t qfis[SDAP_MAX_QFI];
  NR_QFI_t *qfi_ptrs[SDAP_MAX_QFI];
  for (int i = 0; i < drb->num_qfis; i++) {
    qfis[i] = drb->qfis[i];
    qfi_ptrs[i] = &qfis[i];
  }
  struct NR_SDAP_Config__mappedQoS_FlowsToAdd to_add = {0};
  to_add.list.array = qfi_ptrs;
  to_add.list.count = drb->num_qfis;
  to_add.list.size = drb->num_qfis;
  NR_SDAP_Config_t config = {
      .pdu_Session = pdusession_id,
      .sdap_HeaderDL = drb->hdr_dl ? NR_SDAP_Config__sdap_HeaderDL_present : NR_SDAP_Config__sdap_HeaderDL_absent,
      .sdap_HeaderUL = drb->hdr_ul ? NR_SDAP_Config__sdap_HeaderUL_present : NR_SDAP_Config__sdap_HeaderUL_absent,
      .defaultDRB = drb->default_drb,
      .mappedQoS_FlowsToAdd = drb->num_qfis ? &to_add : NULL,
  };
  sdap_config_t sdap = nr_sdap_get_config(is_gnb, &config, drb->drb_id);
  nr_sdap_addmod_entity(is_gnb, ue_id, &sdap);
}

void shim_delete_ue(uint64_t ue_id)
{
  nr_sdap_delete_ue_entities(ue_id);
}

int shim_rule_drb(uint64_t ue_id, int pdusession_id, uint8_t qfi)
{
  return entity_of(ue_id, pdusession_id)->qfi2drb_table[qfi].drb_id;
}

int shim_map_drb(uint64_t ue_id, int pdusession_id, uint8_t qfi)
{
  nr_sdap_entity_t *entity = entity_of(ue_id, pdusession_id);
  const qfi2drb_t *map = entity->qfi2drb_map(entity, qfi);
  return map ? map->drb_id : -1;
}

void shim_tun_bind(uint64_t ue_id, int pdusession_id, int fd, int qfi)
{
  nr_sdap_tun_bind(entity_of(ue_id, pdusession_id), fd, qfi);
}

void shim_tun_writer(uint64_t ue_id, int pdusession_id, bool start)
{
  nr_sdap_entity_t *e = entity_of(ue_id, pdusession_id);
  if (start)
    nr_sdap_tun_start_writer(e);
  else
    nr_sdap_tun_stop_writer(e);
}

bool shim_tun_read_ul(uint64_t ue_id, int pdusession_id)
{
  static char rx_buf[NL_MAX_PAYLOAD];
  return nr_sdap_tun_read_ul(entity_of(ue_id, pdusession_id), rx_buf, sizeof(rx_buf));
}

void shim_qos_rule_ipv4_remote(uint64_t ue_id, int pdusession_id, uint8_t rule_id, uint8_t qfi, uint32_t addr_be)
{
  packet_filter_decoded_t pf = {.pf_id = 1, .direction = PF_DIR_UPLINK, .num_components = 1};
  pf.components[0].type = PF_COMP_IPV4_REMOTE_ADDR;
  pf.components[0].value.ipv4.addr.s_addr = addr_be;
  pf.components[0].value.ipv4.mask.s_addr = 0xffffffff;
  nr_sdap_qos_rule_add(ue_id, pdusession_id, rule_id, qfi, 1, false, &pf, 1);
}

bool shim_data_req(uint64_t ue_id, int pdusession_id, const uint8_t *buf, int size, uint8_t qfi, bool rqi)
{
  protocol_ctxt_t ctxt = {.enb_flag = 1, .rntiMaybeUEid = ue_id};
  return sdap_data_req(&ctxt,
                       ue_id,
                       SRB_FLAG_NO,
                       RLC_MUI_UNDEFINED,
                       RLC_SDU_CONFIRM_NO,
                       size,
                       (unsigned char *)buf,
                       PDCP_TRANSMISSION_MODE_DATA,
                       NULL,
                       NULL,
                       qfi,
                       rqi,
                       pdusession_id);
}

void shim_data_ind(bool is_gnb, uint64_t ue_id, int pdusession_id, int drb_id, const uint8_t *buf, int size)
{
  sdap_data_ind(drb_id, is_gnb, pdusession_id, ue_id, pkt_copy_in(nr_l2_pool(false), 0, buf, size));
}

uint8_t shim_dl_hdr(uint8_t qfi, bool rqi, bool rdi)
{
  nr_sdap_dl_hdr_t hdr = {.QFI = qfi, .RQI = rqi, .RDI = rdi};
  uint8_t byte;
  memcpy(&byte, &hdr, 1);
  return byte;
}

uint8_t shim_ul_hdr(uint8_t qfi, bool dc)
{
  nr_sdap_ul_hdr_t hdr = {.QFI = qfi, .R = 0, .DC = dc};
  uint8_t byte;
  memcpy(&byte, &hdr, 1);
  return byte;
}

uint8_t shim_ctrl_pdu(uint8_t qfi)
{
  nr_sdap_ul_hdr_t hdr = nr_sdap_construct_ctrl_pdu(qfi);
  uint8_t byte;
  memcpy(&byte, &hdr, 1);
  return byte;
}

void shim_parse_dl_hdr(uint8_t byte, uint8_t *qfi, bool *rqi, bool *rdi)
{
  nr_sdap_dl_hdr_t hdr;
  memcpy(&hdr, &byte, 1);
  *qfi = hdr.QFI;
  *rqi = hdr.RQI;
  *rdi = hdr.RDI;
}

void shim_parse_ul_hdr(uint8_t byte, uint8_t *qfi, bool *r, bool *dc)
{
  nr_sdap_ul_hdr_t hdr;
  memcpy(&hdr, &byte, 1);
  *qfi = hdr.QFI;
  *r = hdr.R;
  *dc = hdr.DC;
}
