// SPDX-License-Identifier: MIT
// Acceptance tests of Exercise 46.2: a reproducible parallel sum.
#include <gtest/gtest.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <random>
#include <vector>

#include "sum.hpp"

namespace {

// A million values from 1e-3 to 1e3 in magnitude, of both signs: the rounding of each
// addition depends on what was added before it.
std::vector<double> mixed(std::size_t size, unsigned seed) {
  std::mt19937_64 rng(seed);
  std::uniform_real_distribution<double> exponent(-3.0, 3.0);
  std::bernoulli_distribution sign(0.5);
  std::vector<double> v(size);
  for (auto& e : v) e = (sign(rng) ? 1.0 : -1.0) * std::pow(10.0, exponent(rng));
  return v;
}

TEST(ReproducibleSum, TheSameBitsForEveryThreadCount) {
  const auto v = mixed(1'000'003, 46);  // not a multiple of the block
  const double one = ex::sum(v, 1);
  for (unsigned t = 0; t <= 16; ++t) {
    EXPECT_EQ(std::bit_cast<std::uint64_t>(ex::sum(v, t)), std::bit_cast<std::uint64_t>(one))
        << t << " threads: " << ex::sum(v, t) << " against " << one;
  }
}

TEST(ReproducibleSum, LargeValuesThatCancelDoNotHideSmallOnes) {
  // The exact sum is 1000. Added left to right, 1e16 + 1 is 1e16 and every 1 is lost.
  std::vector<double> v{1e16};
  v.insert(v.end(), 1000, 1.0);
  v.push_back(-1e16);
  for (const unsigned t : {1U, 2U, 4U}) {
    EXPECT_EQ(ex::sum(v, t), 1000.0) << t << " threads";
  }
}

TEST(ReproducibleSum, ExactValuesSumExactly) {
  // Values that are exact in binary, so that the exact sum is known: k / 1024 for k = -N..N,
  // shuffled, plus one value of 0.5.
  std::vector<double> v;
  for (int k = -200'000; k <= 200'000; ++k) v.push_back(static_cast<double>(k) / 1024.0);
  v.push_back(0.5);
  std::shuffle(v.begin(), v.end(), std::mt19937_64(7));
  for (const unsigned t : {1U, 3U, 8U}) {
    EXPECT_EQ(ex::sum(v, t), 0.5) << t << " threads";
  }
}

TEST(ReproducibleSum, NothingSumsToZero) {
  EXPECT_EQ(ex::sum({}, 4), 0.0);
  const std::vector<double> one{2.5};
  EXPECT_EQ(ex::sum(one, 8), 2.5);
}

}  // namespace
