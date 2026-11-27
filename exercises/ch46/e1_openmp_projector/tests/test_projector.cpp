// SPDX-License-Identifier: MIT
// Acceptance tests of Exercise 46.1: the projector on an OpenMP team.
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <numeric>
#include <random>
#include <vector>

#include "geometry.hpp"
#include "projector.hpp"

namespace {

std::vector<double> random_vector(std::size_t size, unsigned seed) {
  std::mt19937_64 rng(seed);
  std::uniform_real_distribution<double> u(0.0, 1.0);
  std::vector<double> v(size);
  for (auto& e : v) e = u(rng);
  return v;
}

// The backprojection of lines [first, last) into a zeroed image, on one thread.
std::vector<double> back_lines(const ex::Geometry& g, const std::vector<double>& sino,
                               std::size_t first, std::size_t last) {
  std::vector<double> image(g.pixels(), 0.0);
  for (std::size_t l = first; l < last; ++l) {
    ex::walk(g, l, [&](std::size_t p, double w) { image[p] += w * sino[l]; });
  }
  return image;
}

TEST(OpenMpProjector, ForwardIsTheSameBitsForEveryThreadCount) {
  const ex::Geometry g;
  const auto x = random_vector(g.pixels(), 1);
  std::vector<double> one(g.lines());
  for (std::size_t l = 0; l < g.lines(); ++l) {
    ex::walk(g, l, [&](std::size_t p, double w) { one[l] += x[p] * w; });
  }
  for (unsigned t = 0; t <= 8; ++t) {
    std::vector<double> out(g.lines(), -1.0);
    ex::forward(g, x, out, t);
    EXPECT_EQ(out, one) << t << " threads";
  }
}

TEST(OpenMpProjector, BackIsTheSumOfItsChunksInOrder) {
  const ex::Geometry g;  // 3120 lines: chunks of different sizes for 7 threads
  const auto y = random_vector(g.lines(), 2);
  for (unsigned t = 1; t <= 8; ++t) {
    std::vector<double> want(g.pixels(), 0.0);
    for (unsigned c = 0; c < t; ++c) {
      const auto part = back_lines(g, y, g.lines() * c / t, g.lines() * (c + 1) / t);
      std::transform(want.begin(), want.end(), part.begin(), want.begin(), std::plus<>());
    }
    std::vector<double> got(g.pixels(), -1.0);
    ex::back(g, y, got, t);
    EXPECT_EQ(got, want) << t << " threads, a team of " << ex::team_size(t);
  }
}

TEST(OpenMpProjector, BackIsTheAdjointOfForward) {
  const ex::Geometry g;
  const auto x = random_vector(g.pixels(), 3);
  const auto y = random_vector(g.lines(), 4);
  std::vector<double> ax(g.lines());
  std::vector<double> aty(g.pixels());
  ex::forward(g, x, ax, 4);
  ex::back(g, y, aty, 4);
  const double lhs = std::inner_product(ax.begin(), ax.end(), y.begin(), 0.0);
  const double rhs = std::inner_product(x.begin(), x.end(), aty.begin(), 0.0);
  EXPECT_NEAR(lhs / rhs, 1.0, 1e-12);
}

TEST(OpenMpProjector, TheTeamIsAsAskedWithOpenMpAndOneWithout) {
  EXPECT_EQ(ex::team_size(1), 1U);
#if defined(_OPENMP)
  EXPECT_EQ(ex::team_size(3), 3U);  // unless OMP_THREAD_LIMIT says less
#else
  EXPECT_EQ(ex::team_size(3), 1U);
#endif
}

}  // namespace
