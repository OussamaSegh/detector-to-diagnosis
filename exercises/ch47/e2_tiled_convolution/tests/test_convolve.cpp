// SPDX-License-Identifier: MIT
// Acceptance tests of Exercise 47.2: a convolution with a tile in shared memory.
#include <gtest/gtest.h>

#include <cstddef>
#include <random>
#include <vector>

#include "convolve.hpp"

namespace {

const std::vector<float> kWeights = {0.02F, 0.05F, 0.1F, 0.15F, 0.36F, 0.15F, 0.1F, 0.05F, 0.02F};

std::vector<float> signal(std::size_t n) {
  std::mt19937 rng(static_cast<unsigned>(n));
  std::uniform_real_distribution<float> u(0.0F, 100.0F);
  std::vector<float> x(n);
  for (auto& v : x) {
    v = u(rng);
  }
  return x;
}

// The same sum in the same order, on the CPU: the bits must agree.
std::vector<float> reference(const std::vector<float>& x) {
  const auto n = static_cast<long long>(x.size());
  const auto r = static_cast<long long>(ex::kRadius);
  std::vector<float> y(x.size());
  for (long long i = 0; i < n; ++i) {
    float sum = 0.0F;
    for (long long j = -r; j <= r; ++j) {
      const long long k = i + j;
      sum += kWeights[static_cast<std::size_t>(j + r)] *
             (k >= 0 && k < n ? x[static_cast<std::size_t>(k)] : 0.0F);
    }
    y[static_cast<std::size_t>(i)] = sum;
  }
  return y;
}

struct Run {
  std::vector<float> y;
  simt::Report report;
  std::size_t x_loads = 0;
};

Run run(const std::vector<float>& x, unsigned threads) {
  Run r;
  r.y.assign(x.size(), -1.0F);
  simt::Global<const float> gx(x, "x");
  simt::Global<const float> gw(kWeights, "w");
  simt::Global<float> gy(r.y, "y");
  r.report = ex::convolve(gx, gw, gy, threads);
  r.x_loads = gx.loads();
  return r;
}

TEST(Convolve, IsTheCpuConvolutionBitForBit) {
  for (auto [n, threads] :
       {std::pair<std::size_t, unsigned>{1000, 128}, {1, 32}, {7, 32}, {256, 64}, {1023, 256}}) {
    const auto x = signal(n);
    const auto r = run(x, threads);
    EXPECT_TRUE(r.report.ok()) << n << " values in blocks of " << threads;
    EXPECT_EQ(r.y, reference(x)) << n << " values in blocks of " << threads;
  }
}

TEST(Convolve, ReadsEachInputFromGlobalMemoryAboutOnce) {
  const std::size_t n = 4096;
  const unsigned threads = 128;
  const auto r = run(signal(n), threads);
  ASSERT_TRUE(r.report.ok());
  // Each block reads its tile and a halo of kRadius on each side.
  const std::size_t blocks = n / threads;
  EXPECT_LE(r.x_loads, n + (blocks * 2 * ex::kRadius)) << "loads of x for " << n << " outputs";
}

}  // namespace
