// SPDX-License-Identifier: MIT
// Acceptance tests of Exercise 47.4: the agent's block reduction, reviewed.
#include <gtest/gtest.h>

#include <cstdint>
#include <numeric>
#include <random>
#include <vector>

#include "reduce.hpp"

namespace {

std::vector<std::uint32_t> counts(std::size_t n) {
  std::mt19937 rng(static_cast<unsigned>(n));
  std::poisson_distribution<std::uint32_t> poisson(40.0);
  std::vector<std::uint32_t> c(n);
  for (auto& v : c) {
    v = poisson(rng);
  }
  return c;
}

struct Run {
  std::vector<std::uint64_t> sums;
  simt::Report report;
};

Run run(const std::vector<std::uint32_t>& c, unsigned threads) {
  Run r;
  r.sums.assign(simt::blocks_for(c.size(), threads), 0);
  r.report = ex::block_sums(simt::Global<const std::uint32_t>(c, "counts"),
                            simt::Global<std::uint64_t>(r.sums, "sums"), threads);
  return r;
}

// The agent's test, as it was in the change: one size, a multiple of the block, and the total.
TEST(BlockSums, AgentsTestTheTotalIsRight) {
  const auto c = counts(16'384);
  const auto r = run(c, 256);
  EXPECT_EQ(std::accumulate(r.sums.begin(), r.sums.end(), std::uint64_t{0}),
            std::accumulate(c.begin(), c.end(), std::uint64_t{0}));
}

TEST(BlockSums, RacecheckAndMemcheckFindNothing) {
  for (unsigned threads : {32U, 64U, 96U, 256U, 1000U}) {
    const auto r = run(counts(3'000), threads);
    EXPECT_TRUE(r.report.races.empty())
        << "blocks of " << threads << ": " << r.report.races.size()
        << " hazards, first: " << (r.report.races.empty() ? "" : r.report.races.front());
    EXPECT_TRUE(r.report.memory_errors.empty())
        << "blocks of " << threads << ": "
        << (r.report.memory_errors.empty() ? "" : r.report.memory_errors.front());
    EXPECT_TRUE(r.report.ok()) << "blocks of " << threads;
  }
}

TEST(BlockSums, EveryBlockSumIsExactForAnyBlockSize) {
  for (unsigned threads : {32U, 64U, 96U, 256U, 1000U}) {
    const auto c = counts(3'000);
    const auto r = run(c, threads);
    for (std::size_t b = 0; b < r.sums.size(); ++b) {
      const auto first = c.begin() + static_cast<std::ptrdiff_t>(b * threads);
      const auto last = c.begin() + static_cast<std::ptrdiff_t>(
                                        std::min<std::size_t>((b + 1) * threads, c.size()));
      EXPECT_EQ(r.sums[b], std::accumulate(first, last, std::uint64_t{0}))
          << "block " << b << " of " << threads;
    }
  }
}

}  // namespace
