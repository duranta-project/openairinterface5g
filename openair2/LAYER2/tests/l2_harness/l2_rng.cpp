/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "l2_rng.h"
#include <cstdlib>
#include <string>
#include <gtest/gtest.h>

namespace l2 {

namespace {

class SeedPrinter : public testing::EmptyTestEventListener {
 public:
  void OnTestStart(const testing::TestInfo &) override
  {
    used_ = false;
  }
  void OnTestEnd(const testing::TestInfo &info) override
  {
    if (used_ && info.result()->Failed())
      printf("[ L2 SEED  ] %s.%s: replay with L2_SEED=%llu\n", info.test_suite_name(), info.name(), (unsigned long long)seed_);
  }
  void used(uint64_t seed)
  {
    used_ = true;
    seed_ = seed;
  }

 private:
  bool used_ = false;
  uint64_t seed_ = 0;
};

uint64_t fnv1a(const std::string &s)
{
  uint64_t h = 0xcbf29ce484222325ULL;
  for (unsigned char c : s) {
    h ^= c;
    h *= 0x100000001b3ULL;
  }
  return h;
}

uint64_t splitmix64(uint64_t &x)
{
  uint64_t z = (x += 0x9e3779b97f4a7c15ULL);
  z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
  z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
  return z ^ (z >> 31);
}

uint64_t rotl(uint64_t x, int k)
{
  return (x << k) | (x >> (64 - k));
}

} // namespace

uint64_t test_seed()
{
  const testing::TestInfo *info = testing::UnitTest::GetInstance()->current_test_info();
  const char *env = getenv("L2_SEED");
  uint64_t seed;
  if (env && *env)
    seed = strtoull(env, nullptr, 0);
  else
    seed = fnv1a(info ? std::string(info->test_suite_name()) + "." + info->name() : std::string());
  if (info) {
    /* the listener is created on first use so tests need no custom main() */
    static SeedPrinter *printer = [] {
      auto *p = new SeedPrinter;
      testing::UnitTest::GetInstance()->listeners().Append(p);
      return p;
    }();
    printer->used(seed);
    testing::Test::RecordProperty("l2_seed", std::to_string(seed));
  }
  return seed;
}

Rng::Rng(uint64_t seed) : seed_(seed)
{
  uint64_t x = seed;
  for (auto &s : s_)
    s = splitmix64(x);
}

uint64_t Rng::next()
{
  uint64_t result = rotl(s_[1] * 5, 7) * 9;
  uint64_t t = s_[1] << 17;
  s_[2] ^= s_[0];
  s_[3] ^= s_[1];
  s_[1] ^= s_[2];
  s_[0] ^= s_[3];
  s_[2] ^= t;
  s_[3] = rotl(s_[3], 45);
  return result;
}

uint64_t Rng::below(uint64_t n)
{
  /* rejection sampling: no modulo bias */
  uint64_t limit = UINT64_MAX - UINT64_MAX % n;
  uint64_t x;
  do {
    x = next();
  } while (x >= limit);
  return x % n;
}

double Rng::uniform()
{
  return (next() >> 11) * 0x1.0p-53;
}

} // namespace l2
