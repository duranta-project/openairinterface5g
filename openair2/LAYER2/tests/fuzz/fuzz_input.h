/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#ifndef L2_FUZZ_INPUT_H
#define L2_FUZZ_INPUT_H

#include <cstddef>
#include <cstdint>
#include <vector>

namespace l2 {

/* A fuzz input: a configuration byte, then PDUs, each preceded by its
 * length byte (the last one may be shorter than its length byte says). */
class FuzzInput {
 public:
  FuzzInput(const uint8_t *data, size_t size) : p_(data), end_(data + size)
  {
  }
  uint8_t config()
  {
    return p_ < end_ ? *p_++ : 0;
  }
  /* copy: the PDU is given to code that may modify it in place */
  bool next_pdu(std::vector<uint8_t> &pdu)
  {
    if (p_ >= end_)
      return false;
    size_t len = *p_++;
    if (len > (size_t)(end_ - p_))
      len = end_ - p_;
    pdu.assign(p_, p_ + len);
    p_ += len;
    return true;
  }

 private:
  const uint8_t *p_;
  const uint8_t *end_;
};

/* OAI logging initialized and disabled */
void fuzz_init_oai();

} // namespace l2

#endif
