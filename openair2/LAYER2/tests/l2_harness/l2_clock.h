/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#ifndef L2_CLOCK_H
#define L2_CLOCK_H

#include <cstdint>
#include <functional>
#include <vector>

namespace l2 {

/* Fake millisecond clock. Callbacks run in registration order on every tick,
 * e.g. clock.on_tick([e](uint64_t now) { e->set_time(e, now); }); */
class Clock {
 public:
  explicit Clock(uint64_t start_ms = 0) : now_(start_ms)
  {
  }
  uint64_t now() const
  {
    return now_;
  }
  void on_tick(std::function<void(uint64_t now)> cb)
  {
    callbacks_.push_back(std::move(cb));
  }
  /* one tick per millisecond, so no timer expiry is skipped */
  void advance(uint64_t ms)
  {
    for (uint64_t i = 0; i < ms; i++) {
      now_++;
      for (auto &cb : callbacks_)
        cb(now_);
    }
  }

 private:
  uint64_t now_;
  std::vector<std::function<void(uint64_t)>> callbacks_;
};

} // namespace l2

#endif
