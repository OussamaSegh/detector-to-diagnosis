// SPDX-License-Identifier: MIT
// Acceptance tests of Exercise 48.1: the forward projection as a kernel.
#include <gtest/gtest.h>

#include <random>
#include <vector>

#include "forward.hpp"

namespace {

std::vector<float> phantom(const ex::Geometry& g) {
  // A disc of activity 1 with a hot spot of 4, and a little noise.
  std::mt19937 rng(48);
  std::uniform_real_distribution<float> noise(0.0F, 0.1F);
  std::vector<float> image(g.pixels());
  for (unsigned r = 0; r < g.n; ++r) {
    for (unsigned c = 0; c < g.n; ++c) {
      const float x = static_cast<float>(c) - g.half();
      const float y = static_cast<float>(r) - g.half();
      float v = (x * x) + (y * y) < 26.0F * 26.0F ? 1.0F : 0.0F;
      v += ((x - 8) * (x - 8)) + ((y + 5) * (y + 5)) < 16.0F ? 3.0F : 0.0F;
      image[(r * g.n) + c] = v + noise(rng);
    }
  }
  return image;
}

TEST(Forward, HasTheBitsOfTheCpuOracle) {
  const ex::Geometry g;
  const auto image = phantom(g);
  const auto expected = ex::forward_cpu(g, image);
  for (unsigned threads : {64U, 128U, 256U}) {
    std::vector<float> sino(g.lines(), -1.0F);
    simt::Global<float> out(sino, "sino");
    const auto r = ex::forward(g, simt::Global<const float>(image, "image"), out, threads);
    EXPECT_TRUE(r.ok()) << "blocks of " << threads;
    EXPECT_EQ(sino, expected) << "blocks of " << threads;
    EXPECT_EQ(out.atomics(), 0U);
  }
}

TEST(Forward, OneThreadPerLineAndOneStoreEach) {
  const ex::Geometry g;
  const auto image = phantom(g);
  std::vector<float> sino(g.lines());
  simt::Global<float> out(sino, "sino");
  const auto r = ex::forward(g, simt::Global<const float>(image, "image"), out, 128);
  EXPECT_GE(r.threads, g.lines()) << "threads launched for " << g.lines() << " lines";
  EXPECT_LT(r.threads, g.lines() + 128);
  EXPECT_EQ(out.stores(), g.lines());
}

}  // namespace
