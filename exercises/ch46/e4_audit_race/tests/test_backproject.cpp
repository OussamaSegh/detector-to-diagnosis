// SPDX-License-Identifier: MIT
// Acceptance tests of Exercise 46.4: the review of a parallel backprojection.
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <random>
#include <vector>

#include "backproject.hpp"
#include "geometry.hpp"
#include "harness.hpp"

namespace {

std::vector<double> random_sino(const ex::Geometry& g, unsigned seed) {
  std::mt19937_64 rng(seed);
  std::uniform_real_distribution<double> u(0.0, 1.0);
  std::vector<double> v(g.lines());
  for (auto& e : v) e = u(rng);
  return v;
}

std::vector<double> serial(const ex::Geometry& g, const std::vector<double>& sino) {
  std::vector<double> image(g.pixels(), 0.0);
  for (std::size_t l = 0; l < g.lines(); ++l) {
    ex::walk(g, l, [&](std::size_t p, double w) { image[p] += w * sino[l]; });
  }
  return image;
}

// The agent's own test, as it was in its change: every pixel within 1% of the largest one, with
// threads = 0, which the agent took for "every core".
TEST(ParallelBackprojection, AgreesWithTheSerialOneToOnePercent) {
  const ex::Geometry g;
  const auto y = random_sino(g, 1);
  const auto want = serial(g, y);
  const double top = *std::max_element(want.begin(), want.end());
  ex::AuditedImage image(g.pixels());
  ex::backproject(g, y, image, 0);
  for (std::size_t p = 0; p < g.pixels(); ++p) {
    ASSERT_NEAR(image[p], want[p], 0.01 * top) << "pixel " << p;
  }
}

TEST(ParallelBackprojection, NoPixelHasTwoWriters) {
  const ex::Geometry g;
  const auto y = random_sino(g, 2);
  for (const unsigned t : {2U, 3U, 4U, 8U}) {
    ex::AuditedImage image(g.pixels());
    ex::backproject(g, y, image, t);
    EXPECT_EQ(image.shared_writes(), 0U) << t << " threads";
  }
}

TEST(ParallelBackprojection, AgreesWithTheSerialOneToRounding) {
  const ex::Geometry g;
  const auto y = random_sino(g, 3);
  const auto want = serial(g, y);
  for (unsigned t = 1; t <= 8; ++t) {
    for (int run = 0; run < 20; ++run) {
      ex::AuditedImage image(g.pixels());
      ex::backproject(g, y, image, t);
      for (std::size_t p = 0; p < g.pixels(); ++p) {
        ASSERT_NEAR(image[p], want[p], 1e-12 * std::max(1.0, want[p]))
            << "pixel " << p << ", " << t << " threads, run " << run;
      }
    }
  }
}

TEST(ParallelBackprojection, TheSameBitsInEveryRun) {
  const ex::Geometry g;
  const auto y = random_sino(g, 4);
  ex::AuditedImage first(g.pixels());
  ex::backproject(g, y, first, 4);
  for (int run = 0; run < 20; ++run) {
    ex::AuditedImage again(g.pixels());
    ex::backproject(g, y, again, 4);
    ASSERT_EQ(again.values(), first.values()) << "run " << run;
  }
}

}  // namespace
