// SPDX-License-Identifier: MIT
// Acceptance tests of Exercise 48.2: the backprojection as a gather, the exact adjoint.
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <random>
#include <vector>

#include "back.hpp"

namespace {

std::vector<float> uniform(std::size_t count, unsigned seed) {
  std::mt19937 rng(seed);
  std::uniform_real_distribution<float> u(0.0F, 1.0F);
  std::vector<float> v(count);
  for (auto& x : v) {
    x = u(rng);
  }
  return v;
}

std::vector<float> run(const ex::Geometry& g, const std::vector<float>& sino, unsigned threads,
                       simt::Report* report = nullptr, std::size_t* atomics = nullptr) {
  std::vector<float> image(g.pixels(), -1.0F);
  simt::Global<float> out(image, "image");
  const auto r = ex::back(g, simt::Global<const float>(sino, "sino"), out, threads);
  if (report != nullptr) {
    *report = r;
  }
  if (atomics != nullptr) {
    *atomics = out.atomics();
  }
  return image;
}

// <A x, y> = <x, A^T y>: what makes the pair a projector and its adjoint, in double.
TEST(Back, IsTheAdjointOfTheForwardProjection) {
  const ex::Geometry g;
  const auto x = uniform(g.pixels(), 1);
  const auto y = uniform(g.lines(), 2);
  const auto ax = ex::forward_cpu(g, x);
  const auto aty = run(g, y, 128);
  double left = 0.0;
  double right = 0.0;
  for (std::size_t i = 0; i < y.size(); ++i) {
    left += static_cast<double>(ax[i]) * static_cast<double>(y[i]);
  }
  for (std::size_t i = 0; i < x.size(); ++i) {
    right += static_cast<double>(x[i]) * static_cast<double>(aty[i]);
  }
  EXPECT_NEAR(left / right, 1.0, 1e-5) << "<Ax, y> = " << left << ", <x, A^T y> = " << right;
}

TEST(Back, IsTheScatterOfTheCpuToSinglePrecision) {
  const ex::Geometry g;
  const auto y = uniform(g.lines(), 3);
  const auto expected = ex::back_cpu(g, y);
  const double largest = *std::max_element(expected.begin(), expected.end());
  simt::Report r;
  std::size_t atomics = 1;
  const auto image = run(g, y, 256, &r, &atomics);
  EXPECT_TRUE(r.ok());
  EXPECT_EQ(atomics, 0U) << "a gather needs no atomics";
  double worst = 0.0;
  for (std::size_t p = 0; p < image.size(); ++p) {
    worst = std::max(worst, std::abs(static_cast<double>(image[p]) - expected[p]));
  }
  EXPECT_LT(worst, 1e-5 * largest)
      << "the largest difference, against a largest pixel of " << largest;
}

TEST(Back, TheSameBitsForEveryBlockSizeAndRun) {
  const ex::Geometry g;
  const auto y = uniform(g.lines(), 4);
  const auto first = run(g, y, 64);
  for (unsigned threads : {64U, 96U, 256U}) {
    EXPECT_EQ(run(g, y, threads), first) << "blocks of " << threads;
  }
}

}  // namespace
