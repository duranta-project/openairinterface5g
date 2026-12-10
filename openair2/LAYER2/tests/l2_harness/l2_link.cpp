/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "l2_link.h"

namespace l2 {

void Link::enqueue(Bytes pdu)
{
  uint64_t due = clock_.now() + cfg_.delay_ms;
  if (cfg_.reorder_max_ms > 0 && rng_.chance(cfg_.reorder))
    due += 1 + rng_.below(cfg_.reorder_max_ms);
  queue_.emplace(std::make_pair(due, seq_++), std::move(pdu));
}

void Link::send(Bytes pdu)
{
  counters_.sent++;
  if (rng_.chance(cfg_.loss)) {
    counters_.lost++;
    return;
  }
  if (rng_.chance(cfg_.dup)) {
    counters_.duplicated++;
    enqueue(pdu);
  }
  enqueue(std::move(pdu));
}

size_t Link::deliver_due(uint64_t now, const std::function<void(const Bytes &)> &rx)
{
  size_t n = 0;
  while (!queue_.empty() && queue_.begin()->first.first <= now) {
    Bytes pdu = std::move(queue_.begin()->second);
    queue_.erase(queue_.begin());
    counters_.delivered++;
    n++;
    rx(pdu);
  }
  return n;
}

} // namespace l2
