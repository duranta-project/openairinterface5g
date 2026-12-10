/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "golden_vectors.h"
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace l2 {

const std::string &Fields::str(const std::string &k) const
{
  auto it = kv_.find(k);
  if (it == kv_.end())
    throw std::out_of_range("no field " + k);
  return it->second;
}

long Fields::num(const std::string &k) const
{
  return std::stol(str(k));
}

Bytes Fields::bytes(const std::string &k) const
{
  return from_hex(str(k));
}

static Fields parse_fields(const std::string &s)
{
  Fields f;
  std::istringstream in(s);
  std::string item;
  while (in >> item) {
    size_t eq = item.find('=');
    if (eq == std::string::npos)
      throw std::invalid_argument("bad field " + item);
    f.kv_[item.substr(0, eq)] = item.substr(eq + 1);
  }
  return f;
}

std::vector<GoldenPdu> load_golden_pdus(const std::string &name)
{
  const std::string path = std::string(L2_VECTORS_DIR) + "/" + name;
  std::ifstream in(path);
  if (!in)
    throw std::runtime_error("cannot open " + path);
  static const std::string fields_tag = "# fields:";
  static const std::string part_tag = "# part:";
  std::vector<GoldenPdu> out;
  GoldenPdu cur;
  std::string line;
  while (std::getline(in, line)) {
    if (line.empty())
      continue;
    if (line.compare(0, fields_tag.size(), fields_tag) == 0) {
      cur.fields = parse_fields(line.substr(fields_tag.size()));
    } else if (line.compare(0, part_tag.size(), part_tag) == 0) {
      cur.parts.push_back(parse_fields(line.substr(part_tag.size())));
    } else if (line[0] == '#') {
      cur.desc = line.substr(line.find_first_not_of("# "));
    } else {
      cur.pdu = from_hex(line);
      out.push_back(cur);
      cur = GoldenPdu();
    }
  }
  return out;
}

} // namespace l2
