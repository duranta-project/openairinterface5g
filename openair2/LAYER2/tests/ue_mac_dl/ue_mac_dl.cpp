/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "ue_mac_dl.h"
#include <cstdlib>
#include <cstring>
extern "C" {
#include "common/platform_types.h"
#include "common/utils/ocp_itti/intertask_interface.h"
#include "executables/softmodem-common.h"
#include "openair2/LAYER2/NR_MAC_UE/mac_proto.h"
#include "openair2/LAYER2/nr_rlc/nr_rlc_oai_api.h"
}

namespace l2 {

static std::vector<UeMacDl::Sdu> *rlc_sink;

struct UeMacDl::Impl {
  NR_UE_MAC_INST_t *mac;
  NR_UE_UL_BWP_t ul_bwp;
  fapi_nr_rx_indication_t *rx_ind;
};

UeMacDl::UeMacDl() : impl_(new Impl())
{
  /* large: on the heap */
  impl_->mac = (NR_UE_MAC_INST_t *)calloc(1, sizeof(*impl_->mac));
  impl_->rx_ind = (fapi_nr_rx_indication_t *)calloc(1, sizeof(*impl_->rx_ind));
  NR_UE_MAC_INST_t *mac = impl_->mac;
  impl_->ul_bwp.scs = 1;
  mac->current_UL_BWP = &impl_->ul_bwp;
  mac->frame_structure.numb_slots_frame = 20;
  mac->tag_Id = 0;
  /* not connected: no RA on DL data with the time alignment timer stopped */
  mac->state = UE_NOT_SYNC;
  mac->ul_time_alignment.ta_command = -1;
}

UeMacDl::~UeMacDl()
{
  free(impl_->mac);
  free(impl_->rx_ind);
  delete impl_;
}

std::vector<UeMacDl::Sdu> UeMacDl::receive(uint8_t *tb, size_t len)
{
  fapi_nr_rx_indication_t *rx = impl_->rx_ind;
  rx->number_pdus = 1;
  rx->rx_indication_body[0].pdu_type = FAPI_NR_RX_PDU_TYPE_DLSCH;
  rx->rx_indication_body[0].pdsch_pdu.pdu = tb;
  rx->rx_indication_body[0].pdsch_pdu.pdu_length = len;
  nr_downlink_indication_t dl_info = {};
  dl_info.rx_ind = rx;
  std::vector<Sdu> out;
  rlc_sink = &out;
  nr_ue_send_sdu(impl_->mac, &dl_info, 0);
  rlc_sink = nullptr;
  return out;
}

int UeMacDl::ta_command() const
{
  return impl_->mac->ul_time_alignment.ta_command;
}

static void record(const nr_rlc_data_ind_t *data, int num_data)
{
  for (int i = 0; i < num_data; i++)
    if (rlc_sink)
      rlc_sink->push_back({(int)data[i].ch, std::vector<uint8_t>(data[i].buf, data[i].buf + data[i].len)});
}

} // namespace l2

/* upper layers of MAC_UE_NR, not exercised by DL-SCH reception */
extern "C" {
void nr_mac_rlc_data_ind(const module_id_t module_idP,
                         const uint16_t ue_id,
                         const bool gnb_flagP,
                         const nr_rlc_data_ind_t *data,
                         int num_data)
{
  UNUSED(module_idP);
  UNUSED(ue_id);
  UNUSED(gnb_flagP);
  l2::record(data, num_data);
}
static softmodem_params_t softmodem_params;
softmodem_params_t *get_softmodem_params(void)
{
  return &softmodem_params;
}
void nr_mac_rrc_ra_ind(const module_id_t mod_id, bool success)
{
  UNUSED(mod_id);
  UNUSED(success);
}
void nr_mac_rrc_msg3_ind(const module_id_t mod_id, const int rnti, bool prepare_payload)
{
  UNUSED(mod_id);
  UNUSED(rnti);
  UNUSED(prepare_payload);
}
void nr_mac_rlc_status_ind(uint16_t ue_id, frame_t frame, int n_ch, const logical_chan_id_t *ch, mac_rlc_status_resp_t *ret)
{
  UNUSED(ue_id);
  UNUSED(frame);
  UNUSED(n_ch);
  UNUSED(ch);
  UNUSED(ret);
}
void nr_mac_rrc_inactivity_timer_ind(const module_id_t mod_id)
{
  UNUSED(mod_id);
}
tbs_size_t nr_mac_rlc_data_req(const module_id_t module_idP,
                               const uint16_t ue_id,
                               const bool gnb_flagP,
                               const logical_chan_id_t channel_idP,
                               const tb_size_t tb_sizeP,
                               char *buffer_pP)
{
  UNUSED(module_idP);
  UNUSED(ue_id);
  UNUSED(gnb_flagP);
  UNUSED(channel_idP);
  UNUSED(tb_sizeP);
  UNUSED(buffer_pP);
  return 0;
}
void nr_mac_rrc_verification_failed(const module_id_t mod_id)
{
  UNUSED(mod_id);
}
bool nr_rlc_activate_srb0(int ue_id,
                          void *data,
                          void (*send_initial_ul_rrc_message)(int ue_id, const uint8_t *sdu, sdu_size_t sdu_len, void *data))
{
  UNUSED(ue_id);
  UNUSED(data);
  UNUSED(send_initial_ul_rrc_message);
  return true;
}
int nr_rlc_module_init(nr_rlc_op_mode_t mode)
{
  UNUSED(mode);
  return 0;
}
MessageDef *itti_alloc_new_message(task_id_t origin_task_id, instance_t originInstance, MessagesIds message_id)
{
  UNUSED(origin_task_id);
  UNUSED(originInstance);
  UNUSED(message_id);
  return NULL;
}
int itti_send_msg_to_task(task_id_t task_id, instance_t instance, MessageDef *message)
{
  UNUSED(task_id);
  UNUSED(instance);
  UNUSED(message);
  return 0;
}
typedef uint32_t channel_t;
int8_t nr_mac_rrc_data_ind_ue(const module_id_t module_id,
                              const int CC_id,
                              const uint8_t gNB_index,
                              const int hfn,
                              const frame_t frame,
                              const int slot,
                              const rnti_t rnti,
                              const uint32_t cellid,
                              const long arfcn,
                              const channel_t channel,
                              const uint8_t *pduP,
                              const sdu_size_t pdu_len)
{
  UNUSED(module_id);
  UNUSED(CC_id);
  UNUSED(gNB_index);
  UNUSED(hfn);
  UNUSED(frame);
  UNUSED(slot);
  UNUSED(rnti);
  UNUSED(cellid);
  UNUSED(arfcn);
  UNUSED(channel);
  UNUSED(pduP);
  UNUSED(pdu_len);
  return 0;
}
bool check_csi_report_consistency(const NR_CSI_MeasConfig_t *meas)
{
  UNUSED(meas);
  return true;
}
void nr_mac_rrc_meas_ind_ue(module_id_t module_id,
                            uint32_t gNB_index,
                            uint16_t Nid_cell,
                            bool csi_meas,
                            bool is_neighboring_cell,
                            int rsrp_dBm)
{
  UNUSED(module_id);
  UNUSED(gNB_index);
  UNUSED(Nid_cell);
  UNUSED(csi_meas);
  UNUSED(is_neighboring_cell);
  UNUSED(rsrp_dBm);
}
}
