/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/* the input is one DL-SCH transport block, demultiplexed by the UE MAC
 * (nr_ue_send_sdu() -> nr_ue_process_mac_pdu()) */

#include <vector>
#include "fuzz_input.h"
#include "ue_mac_dl.h"

extern "C" int LLVMFuzzerInitialize(int *argc, char ***argv)
{
  (void)argc;
  (void)argv;
  l2::fuzz_init_oai();
  return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
  /* exactly the input bytes: no slack for an overread to hide in */
  std::vector<uint8_t> tb(data, data + size);
  l2::UeMacDl mac;
  mac.receive(tb.data(), tb.size());
  return 0;
}
