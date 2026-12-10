<!-- SPDX-License-Identifier: CC-BY-4.0 -->

# L2 test harness

Small helpers for L2 (RLC, PDCP, SDAP, NR-UP) unit tests, built when
`ENABLE_TESTS=ON`. Library `l2_harness` (C++17, links `GTest::gtest`) and
object library `l2_alloc`.

- `l2_hex.h`: `l2::Bytes` (`std::vector<uint8_t>`), `from_hex()` (whitespace
  ignored, throws on bad input), `to_hex()`, `load_golden(path)` (one PDU per
  line, `#` comments and blank lines skipped).
- `l2_rng.h`: `l2::Rng`, xoshiro256** seeded through splitmix64, identical on
  every platform. `next()`, `below(n)`, `uniform()`, `chance(p)`. The default
  constructor uses `l2::test_seed()`: `L2_SEED` from the environment if set,
  else a hash of the running gtest `Suite.Name`. When a test that took a seed
  fails, the seed is printed (`replay with L2_SEED=...`) and it is recorded as
  the `l2_seed` property in the gtest XML output.
- `l2_clock.h`: `l2::Clock`, a fake millisecond clock. `on_tick(cb)` registers
  a callback, `advance(ms)` ticks one millisecond at a time and calls every
  callback with the new time, e.g.
  `clock.on_tick([e](uint64_t now) { e->set_time(e, now); });`.
- `l2_link.h`: `l2::Link`, a one-direction PDU pipe with loss, duplication,
  fixed delay and random extra delay (reordering), see `Link::Config`.
  `send()`, `deliver_due(now, rx)` / `deliver_due(rx)`, `in_flight()`,
  `counters()` (sent, lost, duplicated, delivered). Two links make a
  bidirectional channel.
- `l2_alloc.h` (C and C++): `l2_alloc_reset()`, `l2_alloc_count()`: number of
  malloc/calloc/realloc calls of the calling thread, through
  `-Wl,--wrap`. Allocations from shared libraries are not seen.

CMake helpers:

```cmake
add_executable(test_foo test_foo.cpp)
target_link_libraries(test_foo PRIVATE l2_harness GTest::gtest_main)
l2_add_alloc_counting(test_foo)   # optional
l2_add_test(test_foo test_foo)    # add_test, LABELS l2, tests dependency
```

`ctest -L l2` runs the L2 unit tests; L2 benchmarks are labeled `benchmark`.
`test_l2_harness` tests the harness itself.
