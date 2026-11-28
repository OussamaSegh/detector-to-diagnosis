// SPDX-License-Identifier: MIT
// Exercise 46.1: the scaling curve. Forward and back of MiniDAQ's size (192 views of 227 lines,
// 128 x 128 pixels) on 1, 2, 3 and 4 threads. Build with -DMINIDAQ_BUILD_OPENMP=ON, else every
// thread count runs on one thread:
//   build/<preset>/exercises/ch46/ch46_e1_openmp_projector_solution_bench
#include <benchmark/benchmark.h>

#include <cstddef>
#include <vector>

#include "geometry.hpp"
#include "projector.hpp"

namespace {

ex::Geometry big() {
  ex::Geometry g;
  g.views = 192;
  g.bins = 227;
  g.n = 128;
  g.bin_mm = 1.2;
  return g;
}

void BM_Forward(benchmark::State& state) {
  const ex::Geometry g = big();
  const std::vector<double> x(g.pixels(), 1.0);
  std::vector<double> y(g.lines());
  for (auto _ : state) {
    ex::forward(g, x, y, static_cast<unsigned>(state.range(0)));
    benchmark::DoNotOptimize(y.data());
  }
}
BENCHMARK(BM_Forward)->DenseRange(1, 4)->Unit(benchmark::kMillisecond)->UseRealTime();

void BM_Back(benchmark::State& state) {
  const ex::Geometry g = big();
  const std::vector<double> y(g.lines(), 1.0);
  std::vector<double> x(g.pixels());
  for (auto _ : state) {
    ex::back(g, y, x, static_cast<unsigned>(state.range(0)));
    benchmark::DoNotOptimize(x.data());
  }
}
BENCHMARK(BM_Back)->DenseRange(1, 4)->Unit(benchmark::kMillisecond)->UseRealTime();

}  // namespace
