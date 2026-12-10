/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/* PDCP entity receiving PDUs (recv_pdu), then t-Reordering expiring.
 * Configuration byte:
 *   bits 0-1: 0 DRB AM 12-bit SN, 1 DRB AM 18-bit SN, 2 DRB UM 12-bit SN, 3 SRB
 *   bit 2: ciphering and integrity protection on (NEA2, NIA2)
 *   bit 3: DRB with an SDAP header */

#include <vector>
#include "fuzz_input.h"
extern "C" {
#include "openair2/LAYER2/nr_pdcp/nr_pdcp_entity.h"
#include "openair2/LAYER2/nr_l2_pool/nr_l2_pool.h"
}

static void deliver_sdu(void *data, nr_pdcp_entity_t *entity, pkt_t *sdu, const nr_pdcp_integrity_data_t *mi)
{
  char *buf = (char *)pkt_data(sdu);
  int size = pkt_len(sdu);
  (void)data;
  (void)entity;
  (void)mi;
  volatile char sum = 0;
  for (int i = 0; i < size; i++)
    sum += buf[i];
  pkt_free(sdu);
}

extern "C" int LLVMFuzzerInitialize(int *argc, char ***argv)
{
  (void)argc;
  (void)argv;
  l2::fuzz_init_oai();
  return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
  l2::FuzzInput in(data, size);
  const uint8_t config = in.config();
  static const nr_pdcp_entity_type_t types[4] = {NR_PDCP_DRB_AM, NR_PDCP_DRB_AM, NR_PDCP_DRB_UM, NR_PDCP_SRB};
  const nr_pdcp_entity_type_t type = types[config & 3];
  const int sn_size = (config & 3) == 1 ? 18 : 12;
  const bool sdap = type != NR_PDCP_SRB && (config & 8);
  nr_pdcp_entity_security_keys_and_algos_t sec = {};
  if (config & 4) {
    sec.ciphering_algorithm = 2;
    sec.integrity_algorithm = 2;
    for (int i = 0; i < NR_K_KEY_SIZE; i++) {
      sec.ciphering_key[i] = 0x10 + i;
      sec.integrity_key[i] = 0x80 + i;
    }
  }
  nr_pdpc_max_count_reached_data_t mcr = {};
  nr_pdcp_entity_t *e =
      new_nr_pdcp_entity(type, 0, 1, 1, sdap, sdap, deliver_sdu, NULL, NULL, mcr, UINT32_MAX, sn_size, 50, -1, &sec);
  uint64_t now = 1;
  e->set_time(e, now);
  std::vector<uint8_t> pdu;
  while (in.next_pdu(pdu)) {
    pkt_t *p = pkt_copy_in(nr_l2_pool(false), 0, pdu.data(), pdu.size());
    if (p != NULL)
      e->recv_pdu(e, p);
  }
  for (int i = 0; i < 3; i++) {
    now += 60;
    e->set_time(e, now);
  }
  e->delete_entity(e);
  return 0;
}
