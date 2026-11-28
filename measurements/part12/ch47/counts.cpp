// SPDX-License-Identifier: MIT
// Chapter 47 measurements: what the SIMT emulator counts for one variant (starter or solution) of
// Exercises 47.1, 47.2 and 47.4. run.sh builds it twice, once against each variant.
#include <cstdint>
#include <cstdio>
#include <numeric>
#include <random>
#include <vector>

#include "convolve.hpp"
#include "histogram.hpp"
#include "reduce.hpp"

int main() {
  std::mt19937 rng(47);
  {
    std::vector<std::uint16_t> e(50'000);
    for (auto& v : e) {
      v = static_cast<std::uint16_t>(rng() & 0xFFFU);
    }
    std::vector<std::uint32_t> bins(ex::kBins, 0);
    simt::Global<const std::uint16_t> in(e);
    simt::Global<std::uint32_t> out(bins);
    const auto r = ex::histogram(in, out, 8, 128);
    std::printf(
        "histogram: 50000 energies, 8 x 128 threads: %zu global atomics, %zu shared "
        "atomics, checks %s\n",
        out.atomics(), r.shared_atomics, r.ok() ? "clean" : "REPORT");
  }
  {
    std::vector<float> x(4096, 1.0F);
    std::vector<float> w(9, 0.1F);
    std::vector<float> y(x.size());
    simt::Global<const float> gx(x);
    const auto r = ex::convolve(gx, simt::Global<const float>(w), simt::Global<float>(y), 128);
    std::printf(
        "convolution: 4096 values, blocks of 128: %zu global loads of x (%.2f per "
        "output), checks %s\n",
        gx.loads(), static_cast<double>(gx.loads()) / 4096.0, r.ok() ? "clean" : "REPORT");
  }
  {
    std::vector<std::uint32_t> c(16'384);
    std::poisson_distribution<std::uint32_t> poisson(40.0);
    for (auto& v : c) {
      v = poisson(rng);
    }
    const auto total = std::accumulate(c.begin(), c.end(), std::uint64_t{0});
    int wrong = 0;
    std::size_t races = 0;
    std::size_t memory = 0;
    for (int run = 0; run < 20; ++run) {
      std::vector<std::uint64_t> sums(64, 0);
      const auto r = ex::block_sums(simt::Global<const std::uint32_t>(c),
                                    simt::Global<std::uint64_t>(sums), 256);
      wrong += std::accumulate(sums.begin(), sums.end(), std::uint64_t{0}) != total ? 1 : 0;
      races += r.races.empty() ? 0 : 1;
      memory += r.memory_errors.empty() ? 0 : 1;
    }
    std::printf(
        "block sums: 16384 counts, blocks of 256, 20 runs: %d wrong totals, %zu runs "
        "with hazards, %zu with memory errors\n",
        wrong, races, memory);
  }
  return 0;
}
