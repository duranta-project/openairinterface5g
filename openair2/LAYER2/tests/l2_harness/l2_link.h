/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#ifndef L2_LINK_H
#define L2_LINK_H

#include <cstdint>
#include <functional>
#include <map>
#include <utility>
#include "l2_clock.h"
#include "l2_hex.h"
#include "l2_rng.h"

namespace l2 {

/* One-direction impaired PDU pipe; two links make a bidirectional channel.
 * Each PDU is lost with probability loss; a surviving PDU is duplicated with
 * probability dup. Every copy is due delay_ms after send(), plus with
 * probability reorder a uniform extra delay in [1, reorder_max_ms]. PDUs due at
 * the same time are delivered in send order. */
class Link {
 public:
  struct Config {
    double loss = 0;
    double dup = 0;
    double reorder = 0;
    uint64_t reorder_max_ms = 0;
    uint64_t delay_ms = 0;
  };
  struct Counters {
    uint64_t sent = 0;
    uint64_t lost = 0;
    uint64_t duplicated = 0;
    uint64_t delivered = 0;
  };

  Link(Rng &rng, const Clock &clock, Config cfg) : rng_(rng), clock_(clock), cfg_(cfg)
  {
  }
  void send(Bytes pdu);
  void send(const uint8_t *data, size_t len)
  {
    send(Bytes(data, data + len));
  }
  /* calls rx for every PDU due at or before now; rx may send on any link */
  size_t deliver_due(uint64_t now, const std::function<void(const Bytes &)> &rx);
  size_t deliver_due(const std::function<void(const Bytes &)> &rx)
  {
    return deliver_due(clock_.now(), rx);
  }
  size_t in_flight() const
  {
    return queue_.size();
  }
  const Counters &counters() const
  {
    return counters_;
  }

 private:
  void enqueue(Bytes pdu);

  Rng &rng_;
  const Clock &clock_;
  Config cfg_;
  Counters counters_;
  uint64_t seq_ = 0;
  /* key: (due time, send sequence) */
  std::map<std::pair<uint64_t, uint64_t>, Bytes> queue_;
};

} // namespace l2

#endif
