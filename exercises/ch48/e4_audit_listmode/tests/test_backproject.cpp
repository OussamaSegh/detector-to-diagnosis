// SPDX-License-Identifier: MIT
// Acceptance tests of Exercise 48.4: the agent's list-mode backprojection, reviewed.
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <numeric>
#include <random>
#include <vector>

#include "backproject.hpp"

namespace {

constexpr float kRing = 90.0F;  // mm: the detector ring, around the image's 64 mm half-width

// Events from a source at (sx, sy) of radius `spread`, in random directions, with the time of
// flight's position measured to kSigmaMm; the source's points outside the ring are left out.
std::vector<ex::Event> events(std::size_t count, float sx, float sy, float spread, unsigned seed) {
  std::mt19937 rng(seed);
  std::uniform_real_distribution<float> angle(0.0F, std::numbers::pi_v<float>);
  std::uniform_real_distribution<float> disc(-spread, spread);
  std::normal_distribution<float> tof(0.0F, ex::kSigmaMm);
  std::vector<ex::Event> out;
  while (out.size() < count) {
    const float px = sx + disc(rng);
    const float py = sy + disc(rng);
    const float a = angle(rng);
    if ((px * px) + (py * py) >= kRing * kRing) {
      continue;  // a point of the source outside the ring: no line through it reaches two
    }
    const float dx = std::cos(a);
    const float dy = std::sin(a);
    // The two points where p + t d meets the ring.
    const float b = (px * dx) + (py * dy);
    const float c = (px * px) + (py * py) - (kRing * kRing);
    const float root = std::sqrt((b * b) - c);
    const float t0 = -b - root;
    const float t1 = -b + root;
    const float mid = (t0 + t1) / 2.0F;
    out.push_back(
        {px + (t0 * dx), py + (t0 * dy), px + (t1 * dx), py + (t1 * dy), -mid + tof(rng)});
  }
  return out;
}

std::vector<float> run(const ex::Geometry& g, const std::vector<ex::Event>& e,
                       simt::Report* report = nullptr) {
  std::vector<float> image(g.pixels(), 0.0F);
  const auto r = ex::back_listmode(g, simt::Global<const ex::Event>(e, "events"),
                                   simt::Global<float>(image, "image"), 128);
  if (report != nullptr) {
    *report = r;
  }
  return image;
}

// The agent's test: a source at the center; the total activity agrees with the CPU's to 0.1%.
TEST(ListMode, AgentsTestTheTotalIsRight) {
  const ex::Geometry g;
  const auto e = events(2'000, 0.0F, 0.0F, 10.0F, 1);
  const auto image = run(g, e);
  const auto expected = ex::back_listmode_cpu(g, e);
  const double total = std::accumulate(image.begin(), image.end(), 0.0);
  const double want = std::accumulate(expected.begin(), expected.end(), 0.0);
  EXPECT_NEAR(total / want, 1.0, 1e-3);
}

TEST(ListMode, EveryPixelIsTheCpusForSourcesAnywhere) {
  const ex::Geometry g;
  for (auto [sx, sy] : {std::pair{0.0F, 0.0F}, {50.0F, -20.0F}, {-60.0F, 55.0F}}) {
    const auto e = events(2'000, sx, sy, 15.0F, 2);
    simt::Report r;
    const auto image = run(g, e, &r);
    EXPECT_TRUE(r.ok()) << "source at " << sx << ", " << sy;
    const auto expected = ex::back_listmode_cpu(g, e);
    const double largest = *std::max_element(expected.begin(), expected.end());
    double worst = 0.0;
    for (std::size_t p = 0; p < image.size(); ++p) {
      worst = std::max(worst, std::abs(static_cast<double>(image[p]) - expected[p]));
    }
    EXPECT_LT(worst, 1e-5 * largest) << "source at " << sx << ", " << sy;
  }
}

TEST(ListMode, TheSameBitsInEveryRun) {
  const ex::Geometry g;
  const auto e = events(3'000, 10.0F, 5.0F, 30.0F, 3);
  const auto first = run(g, e);
  int different = 0;
  for (int i = 0; i < 10; ++i) {
    different += run(g, e) == first ? 0 : 1;
  }
  EXPECT_EQ(different, 0) << "runs of 10 that differ from the first";
}

}  // namespace
