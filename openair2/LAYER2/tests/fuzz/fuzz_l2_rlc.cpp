/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/* RLC AM (FUZZ_RLC_AM) or UM entity receiving PDUs (recv_pdu), its timers
 * expiring, and the PDUs it then generates (STATUS, retransmissions).
 * Configuration byte:
 *   bit 0: long SN (AM 18 bits, else 12; UM 12 bits, else 6)
 *   bit 1: AM: SDUs transmitted before, for the STATUS PDUs to act on
 *   bit 2: generate PDUs after each received PDU */

#include <vector>
#include "fuzz_input.h"
extern "C" {
#include "openair2/LAYER2/nr_rlc/nr_rlc_entity.h"
}

static void deliver_sdu(void *data, nr_rlc_entity_t *entity, pkt_t *sdu)
{
  char *buf = (char *)pkt_data(sdu);
  int size = pkt_len(sdu);
  (void)data;
  (void)entity;
  /* read it all */
  volatile char sum = 0;
  for (int i = 0; i < size; i++)
    sum += buf[i];
  pkt_free(sdu);
}

[[maybe_unused]] static void successful_delivery(void *data, nr_rlc_entity_t *entity, int sdu_id)
{
  (void)data;
  (void)entity;
  (void)sdu_id;
}

[[maybe_unused]] static void max_retx_reached(void *data, nr_rlc_entity_t *entity)
{
  (void)data;
  (void)entity;
}

static void generate(nr_rlc_entity_t *e, int count)
{
  char pdu[300];
  for (int i = 0; i < count; i++)
    if (e->generate_pdu(e, pdu, sizeof(pdu)) <= 0)
      return;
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
#ifdef FUZZ_RLC_AM
  nr_rlc_entity_t *e = new_nr_rlc_entity_am(100000,
                                            100000,
                                            deliver_sdu,
                                            NULL,
                                            successful_delivery,
                                            NULL,
                                            max_retx_reached,
                                            NULL,
                                            45,
                                            35,
                                            0,
                                            -1,
                                            -1,
                                            4,
                                            config & 1 ? 18 : 12);
#else
  nr_rlc_entity_t *e = new_nr_rlc_entity_um(100000, 100000, deliver_sdu, NULL, 35, config & 1 ? 12 : 6);
#endif
  uint64_t now = 1;
  e->set_time(e, now);
  if (config & 2) {
    for (int i = 0; i < 4; i++) {
      char sdu[40] = {(char)i};
      { pkt_t tx_ = pkt_borrow(sdu, sizeof(sdu)); e->recv_sdu(e, &tx_, i); }
    }
    generate(e, 8);
  }
  std::vector<uint8_t> pdu;
  while (in.next_pdu(pdu)) {
    { pkt_t rx_ = pkt_borrow(pdu.data(), pdu.size()); e->recv_pdu(e, &rx_); }
    if (config & 4)
      generate(e, 4);
  }
  for (int i = 0; i < 4; i++) {
    now += 50;
    e->set_time(e, now);
    generate(e, 16);
  }
  e->delete_entity(e);
  return 0;
}
