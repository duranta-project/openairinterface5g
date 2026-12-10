/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "l2_hex.h"
#include <cctype>
#include <fstream>
#include <stdexcept>

namespace l2 {

static int nibble(char c)
{
  if (c >= '0' && c <= '9')
    return c - '0';
  if (c >= 'a' && c <= 'f')
    return c - 'a' + 10;
  if (c >= 'A' && c <= 'F')
    return c - 'A' + 10;
  return -1;
}

Bytes from_hex(std::string_view hex)
{
  Bytes out;
  int high = -1;
  for (char c : hex) {
    if (std::isspace(static_cast<unsigned char>(c)))
      continue;
    int n = nibble(c);
    if (n < 0)
      throw std::invalid_argument("bad hex character '" + std::string(1, c) + "'");
    if (high < 0) {
      high = n;
    } else {
      out.push_back(static_cast<uint8_t>(high << 4 | n));
      high = -1;
    }
  }
  if (high >= 0)
    throw std::invalid_argument("odd number of hex digits");
  return out;
}

std::string to_hex(const uint8_t *data, size_t len)
{
  static const char digits[] = "0123456789abcdef";
  std::string out;
  out.reserve(2 * len);
  for (size_t i = 0; i < len; i++) {
    out.push_back(digits[data[i] >> 4]);
    out.push_back(digits[data[i] & 0xf]);
  }
  return out;
}

std::string to_hex(const Bytes &data)
{
  return to_hex(data.data(), data.size());
}

std::vector<Bytes> load_golden(const std::string &path)
{
  std::ifstream f(path);
  if (!f)
    throw std::runtime_error("cannot open golden file " + path);
  std::vector<Bytes> pdus;
  std::string line;
  while (std::getline(f, line)) {
    size_t first = line.find_first_not_of(" \t\r");
    if (first == std::string::npos || line[first] == '#')
      continue;
    pdus.push_back(from_hex(line));
  }
  return pdus;
}

} // namespace l2
