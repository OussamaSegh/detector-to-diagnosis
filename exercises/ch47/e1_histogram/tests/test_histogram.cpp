// SPDX-License-Identifier: MIT
// Acceptance tests of Exercise 47.1: an energy histogram with shared memory.
#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <random>
#include <vector>

#include "histogram.hpp"

namespace {

std::vector<std::uint16_t> energies(std::size_t n, unsigned seed) {
  // A photopeak near channel 2000 over a flat background, in 12 bits.
  std::mt19937 rng(seed);
  std::normal_distribution<double> peak(2000.0, 90.0);
  std::uniform_int_distribution<int> flat(0, 4095);
  std::vector<std::uint16_t> e(n);
  for (auto& v : e) {
    const double x = (rng() % 3 == 0) ? flat(rng) : peak(rng);
    v = static_cast<std::uint16_t>(x < 0 ? 0 : (x > 4095 ? 4095 : x));
  }
  return e;
}

std::array<std::uint32_t, ex::kBins> reference(const std::vector<std::uint16_t>& e) {
  std::array<std::uint32_t, ex::kBins> h{};
  for (auto v : e) {
    ++h[v >> ex::kShift];
  }
  return h;
}

struct Run {
  std::array<std::uint32_t, ex::kBins> bins{};
  simt::Report report;
  std::size_t global_atomics = 0;
};

Run run(const std::vector<std::uint16_t>& e, unsigned blocks, unsigned threads) {
  Run r;
  simt::Global<const std::uint16_t> in(e, "energies");
  simt::Global<std::uint32_t> out(r.bins, "bins");
  r.report = ex::histogram(in, out, blocks, threads);
  r.global_atomics = out.atomics();
  return r;
}

TEST(Histogram, CountsEveryEnergy) {
  for (auto [n, blocks, threads] :
       {std::array<unsigned, 3>{50'000, 8, 128}, std::array<unsigned, 3>{12'345, 3, 96},
        std::array<unsigned, 3>{1, 1, 32}, std::array<unsigned, 3>{4'000, 20, 256}}) {
    const auto e = energies(n, n);
    const auto r = run(e, blocks, threads);
    EXPECT_TRUE(r.report.ok()) << n << " energies on " << blocks << " x " << threads;
    EXPECT_EQ(r.bins, reference(e)) << n << " energies on " << blocks << " x " << threads;
  }
}

TEST(Histogram, AddsToGlobalMemoryOncePerBinPerBlock) {
  const auto e = energies(50'000, 7);
  const auto r = run(e, 8, 128);
  ASSERT_EQ(r.bins, reference(e));
  EXPECT_LE(r.global_atomics, 8U * ex::kBins) << "global atomics for 50,000 energies";
  EXPECT_GE(r.report.shared_atomics, e.size()) << "the counting is done in shared memory";
}

TEST(Histogram, AnEnergyAboveTwelveBitsIsCountedInTheLastBin) {
  // 65535 >> 6 is 1023: without a bound the kernel writes past its 64 shared counters.
  const std::vector<std::uint16_t> e{0, 4095, 4096, 65535, 100};
  const auto r = run(e, 2, 32);
  EXPECT_TRUE(r.report.ok()) << "no access outside the shared histogram";
  EXPECT_EQ(r.bins[0], 1U);
  EXPECT_EQ(r.bins[1], 1U);
  EXPECT_EQ(r.bins[ex::kBins - 1], 3U);
}

TEST(Histogram, AnEmptyInputAddsNothing) {
  const std::vector<std::uint16_t> e;
  const auto r = run(e, 4, 64);
  EXPECT_TRUE(r.report.ok());
  EXPECT_EQ(r.bins, (std::array<std::uint32_t, ex::kBins>{}));
  EXPECT_EQ(r.global_atomics, 0U);
}

}  // namespace
