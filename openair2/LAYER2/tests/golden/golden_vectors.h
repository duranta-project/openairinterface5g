/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#ifndef L2_GOLDEN_VECTORS_H
#define L2_GOLDEN_VECTORS_H

#include <map>
#include <string>
#include <vector>
#include "l2_hex.h"

namespace l2 {

/* key=value pairs of a "# fields:" or "# part:" comment line */
class Fields {
 public:
  bool has(const std::string &k) const
  {
    return kv_.count(k) != 0;
  }
  const std::string &str(const std::string &k) const;
  long num(const std::string &k) const;
  Bytes bytes(const std::string &k) const;
  std::map<std::string, std::string> kv_;
};

/* a PDU of a golden file of tests/vectors and its field comments */
struct GoldenPdu {
  std::string desc;
  Fields fields;
  std::vector<Fields> parts;
  Bytes pdu;
};

/* file name relative to the tests/vectors directory */
std::vector<GoldenPdu> load_golden_pdus(const std::string &name);

} // namespace l2

#endif
