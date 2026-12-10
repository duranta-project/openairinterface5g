/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#ifndef L2_HEX_H
#define L2_HEX_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace l2 {

using Bytes = std::vector<uint8_t>;

/* whitespace between digits is ignored; throws std::invalid_argument on a
 * non-hex character or an odd number of digits */
Bytes from_hex(std::string_view hex);
std::string to_hex(const uint8_t *data, size_t len);
std::string to_hex(const Bytes &data);

/* one PDU per line; blank lines and lines starting with '#' are skipped;
 * throws std::runtime_error if the file cannot be opened */
std::vector<Bytes> load_golden(const std::string &path);

} // namespace l2

#endif
