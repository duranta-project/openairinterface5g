/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#ifndef L2_UE_MAC_DL_H
#define L2_UE_MAC_DL_H

#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace l2 {

/* A UE MAC instance (MAC_UE_NR) that takes DL-SCH transport blocks through
 * nr_ue_send_sdu(), as the PHY gives them, with the upper layers stubbed:
 * the MAC SDUs it passes to RLC are recorded. One instance at a time. */
class UeMacDl {
 public:
  struct Sdu {
    int lcid;
    std::vector<uint8_t> data;
  };
  UeMacDl();
  ~UeMacDl();
  UeMacDl(const UeMacDl &) = delete;
  UeMacDl &operator=(const UeMacDl &) = delete;

  /* MAC SDUs passed to RLC for this transport block, in PDU order */
  std::vector<Sdu> receive(uint8_t *tb, size_t len);
  /* Timing Advance Command of the last TA MAC CE received, -1 if none */
  int ta_command() const;

 private:
  struct Impl;
  Impl *impl_;
};

} // namespace l2

#endif
