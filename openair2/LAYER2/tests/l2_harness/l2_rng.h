/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#ifndef L2_RNG_H
#define L2_RNG_H

#include <cstdint>

namespace l2 {

/* L2_SEED from the environment if set, else a hash of the running gtest
 * "Suite.Name". Inside a gtest test, the seed is printed if the test fails. */
uint64_t test_seed();

/* xoshiro256** seeded through splitmix64: same sequence on every platform */
class Rng {
 public:
  Rng() : Rng(test_seed())
  {
  }
  explicit Rng(uint64_t seed);
  uint64_t seed() const
  {
    return seed_;
  }
  uint64_t next();
  /* uniform in [0, n), n > 0 */
  uint64_t below(uint64_t n);
  /* uniform in [0, 1) */
  double uniform();
  bool chance(double p)
  {
    return uniform() < p;
  }

 private:
  uint64_t seed_;
  uint64_t s_[4];
};

} // namespace l2

#endif
