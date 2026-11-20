/* SPDX-License-Identifier: LicenseRef-CSSL-1.0 */

#include "NR_MAC_UE/mac_proto.h"

static NR_UE_MAC_INST_t mac;

NR_UE_MAC_INST_t *__wrap_get_mac_inst(module_id_t module_id)
{
  DevAssert(module_id == 0);
  return &mac;
}

int main(void)
{
  logInit();
  pthread_mutex_init(&mac.if_mutex, NULL);
  nr_ue_prs_configuration_t *configuration = calloc_or_fail(1, sizeof(*configuration));
  configuration->source = NR_PRS_SOURCE_POS_SIB;
  configuration->num_targets = 2;
  for (int g = 0; g < 2; g++) {
    nr_ue_prs_target_config_t *target = &configuration->targets[g];
    target->num_resources = 2;
    target->period = 40960;
    target->offset = 3;
    target->repetition = 2;
    target->time_gap = 4;
    for (int r = 0; r < 2; r++) {
      target->resources[r] = (nr_ue_prs_target_resource_t){
          .slot_offset = r + 1,
          .pdu = {.subcarrier_spacing = 2,
                  .num_rbs = 24,
                  .num_symbols = 6,
                  .first_symbol = 2,
                  .start_rb = 8,
                  .comb_size = 4,
                  .comb_offset = r,
                  .nid_prs = 100 + g * 2 + r}};
    }
  }
  nr_rrc_mac_config_prs(0, configuration);
  DevAssert(mac.prs_num_gnbs == 2);
  for (int g = 0; g < 2; g++) {
    const nr_ue_prs_config_t *c = mac.prs_config[g];
    DevAssert(c->num_resources == 2 && c->period == 40960 && c->offset == 3);
    DevAssert(c->repetition == 2 && c->time_gap == 4);
    for (int r = 0; r < 2; r++) {
      const nr_ue_prs_resource_t *resource = &c->resource[r];
      DevAssert(c->resource[r].slot_offset == r + 1);
      DevAssert(resource->sequence_id == 100 + g * 2 + r && resource->comb_offset == r);
      DevAssert(c->comb_size == 4 && resource->num_symbols == 6 && resource->first_symbol == 2);
      DevAssert(c->num_rb == 24 && c->start_rb == 8);
      DevAssert(c->cp_type == 0);
    }
  }
  configuration->num_targets = 1;
  configuration->targets[0].num_resources = 1;
  configuration->targets[0].resources[0].pdu.nid_prs = 4095;
  nr_rrc_mac_config_prs(0, configuration);
  DevAssert(mac.prs_num_gnbs == 1 && mac.prs_config[0]->num_resources == 1);
  DevAssert(mac.prs_config[0]->resource[0].sequence_id == 4095);
  configuration->num_targets = 0;
  nr_rrc_mac_config_prs(0, configuration);
  DevAssert(mac.prs_num_gnbs == 0);
  nr_ue_free_prs_config(&mac);
  free(configuration);
  pthread_mutex_destroy(&mac.if_mutex);
  logTerm();
  return 0;
}
