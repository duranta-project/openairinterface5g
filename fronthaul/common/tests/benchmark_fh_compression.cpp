/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include <benchmark/benchmark.h>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>
#include "fh_compression.h"

extern "C" void exit_function(const char *file, const char *function, const int line, const char *s, const int assertflag)
{
  fprintf(stderr, "Error at %s:%s:%d - %s\n", file, function, line, s ? s : "None");
  exit(1);
}

static std::vector<int16_t> random_iq(int n_prb)
{
  std::mt19937 gen(42);
  std::uniform_int_distribution<int> dist(INT16_MIN, INT16_MAX);
  std::vector<int16_t> v(n_prb * FH_VALS_PER_PRB);
  for (auto &x : v)
    x = (int16_t)dist(gen);
  return v;
}

// Args: iq_bits, n_prb. The counter gives the time per PRB.
static void BM_bfp_compress(benchmark::State &state)
{
  const int iq_bits = state.range(0);
  const int n_prb = state.range(1);
  const std::vector<int16_t> src = random_iq(n_prb);
  std::vector<int8_t> dst(n_prb * FH_COMP_PRB_BYTES(iq_bits));
  for (auto _ : state) {
    fh_compress_prbs(FH_COMP_BFP, iq_bits, n_prb, src.data(), dst.data());
    benchmark::DoNotOptimize(dst.data());
    benchmark::ClobberMemory();
  }
  state.counters["s_per_prb"] =
      benchmark::Counter(n_prb, benchmark::Counter::kIsIterationInvariantRate | benchmark::Counter::kInvert);
}

static void BM_bfp_decompress(benchmark::State &state)
{
  const int iq_bits = state.range(0);
  const int n_prb = state.range(1);
  const std::vector<int16_t> iq = random_iq(n_prb);
  std::vector<int8_t> src(n_prb * FH_COMP_PRB_BYTES(iq_bits));
  fh_compress_prbs(FH_COMP_BFP, iq_bits, n_prb, iq.data(), src.data());
  std::vector<int16_t> dst(n_prb * FH_VALS_PER_PRB);
  for (auto _ : state) {
    fh_decompress_prbs(FH_COMP_BFP, iq_bits, n_prb, src.data(), dst.data());
    benchmark::DoNotOptimize(dst.data());
    benchmark::ClobberMemory();
  }
  state.counters["s_per_prb"] =
      benchmark::Counter(n_prb, benchmark::Counter::kIsIterationInvariantRate | benchmark::Counter::kInvert);
}

static void bfp_args(benchmark::internal::Benchmark *b)
{
  for (int iq_bits : {8, 9, 12, 14, 16})
    for (int n_prb : {106, 273})
      b->Args({iq_bits, n_prb});
}

BENCHMARK(BM_bfp_compress)->Apply(bfp_args);
BENCHMARK(BM_bfp_decompress)->Apply(bfp_args);

BENCHMARK_MAIN();
