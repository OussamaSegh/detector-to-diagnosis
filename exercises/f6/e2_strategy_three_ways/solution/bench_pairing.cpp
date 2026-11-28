// The three forms of Exercise F6.2, measured on the same million singles.
#include <benchmark/benchmark.h>

#include <cstdint>
#include <memory>
#include <vector>

#include "pairing.hpp"

namespace {

const std::vector<std::int64_t>& times() {
  static const std::vector<std::int64_t> t = [] {
    std::vector<std::int64_t> v;
    std::int64_t now = 0;
    for (std::int64_t i = 0; i < 1'000'000; ++i) v.push_back(now += (i * 7919) % 9'000);
    return v;
  }();
  return t;
}

void BM_Virtual(benchmark::State& state) {
  // Behind a pointer, as a policy chosen from the configuration would be.
  const std::unique_ptr<ex::WindowPolicy> w = std::make_unique<ex::FixedWindow>(4'500);
  for (auto _ : state) benchmark::DoNotOptimize(ex::count_pairs(times(), *w));
  state.SetItemsProcessed(state.iterations() * static_cast<std::int64_t>(times().size()));
}

void BM_Template(benchmark::State& state) {
  const ex::FixedWindowFn w{4'500};
  for (auto _ : state) benchmark::DoNotOptimize(ex::count_pairs_with(times(), w));
  state.SetItemsProcessed(state.iterations() * static_cast<std::int64_t>(times().size()));
}

void BM_Function(benchmark::State& state) {
  const std::function<bool(std::int64_t)> w = ex::FixedWindowFn{4'500};
  for (auto _ : state) benchmark::DoNotOptimize(ex::count_pairs_fn(times(), w));
  state.SetItemsProcessed(state.iterations() * static_cast<std::int64_t>(times().size()));
}

}  // namespace

BENCHMARK(BM_Virtual);
BENCHMARK(BM_Template);
BENCHMARK(BM_Function);
