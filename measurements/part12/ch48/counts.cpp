// SPDX-License-Identifier: MIT
// Chapter 48 measurements: what the emulator shows of one variant (starter or solution) of
// Exercises 48.2 and 48.4. run.sh builds it against each.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numbers>
#include <random>
#include <vector>

#include "back.hpp"
#include "backproject.hpp"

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

// Events from a source at the center, of radius 15 mm, on a ring of 90 mm (as the tests).
std::vector<ex::Event> events(std::size_t count, unsigned seed) {
  std::mt19937 rng(seed);
  std::uniform_real_distribution<float> angle(0.0F, std::numbers::pi_v<float>);
  std::uniform_real_distribution<float> disc(-15.0F, 15.0F);
  std::normal_distribution<float> tof(0.0F, ex::kSigmaMm);
  std::vector<ex::Event> out;
  while (out.size() < count) {
    const float px = disc(rng);
    const float py = disc(rng);
    const float a = angle(rng);
    const float dx = std::cos(a);
    const float dy = std::sin(a);
    const float b = (px * dx) + (py * dy);
    const float root = std::sqrt((b * b) - ((px * px) + (py * py) - (90.0F * 90.0F)));
    const float t0 = -b - root;
    const float t1 = -b + root;
    out.push_back({px + (t0 * dx), py + (t0 * dy), px + (t1 * dx), py + (t1 * dy),
                   -((t0 + t1) / 2.0F) + tof(rng)});
  }
  return out;
}

}  // namespace

int main() {
  const ex::Geometry g;
  {
    const auto x = uniform(g.pixels(), 1);
    const auto y = uniform(g.lines(), 2);
    const auto ax = ex::forward_cpu(g, x);
    std::vector<float> aty(g.pixels());
    simt::Global<const float> sino(y);
    ex::back(g, sino, simt::Global<float>(aty), 128);
    double left = 0.0;
    double right = 0.0;
    for (std::size_t i = 0; i < y.size(); ++i) {
      left += static_cast<double>(ax[i]) * static_cast<double>(y[i]);
    }
    for (std::size_t i = 0; i < x.size(); ++i) {
      right += static_cast<double>(x[i]) * static_cast<double>(aty[i]);
    }
    std::printf("back: <Ax, y> / <x, A^T y> - 1 = %.2e; sinogram loads per pixel per view %.2f "
                "(%u views, %u bins, %u x %u pixels)\n",
                (left / right) - 1.0,
                static_cast<double>(sino.loads()) / static_cast<double>(g.pixels() * g.views),
                g.views, g.bins, g.n, g.n);
  }
  {
    const auto e = events(2'000, 1);
    const auto expected = ex::back_listmode_cpu(g, e);
    const double largest = *std::max_element(expected.begin(), expected.end());
    std::vector<float> first;
    int different = 0;
    for (int run = 0; run < 11; ++run) {
      std::vector<float> image(g.pixels(), 0.0F);
      ex::back_listmode(g, simt::Global<const ex::Event>(e), simt::Global<float>(image), 128);
      if (run == 0) {
        first = image;
      } else {
        different += image == first ? 0 : 1;
      }
    }
    double worst = 0.0;
    std::size_t bad = 0;
    std::size_t bad_edge = 0;
    for (std::size_t p = 0; p < first.size(); ++p) {
      const double d = std::abs(static_cast<double>(first[p]) - expected[p]);
      worst = std::max(worst, d);
      if (d > 1e-5 * largest) {
        ++bad;
        const std::size_t col = p % g.n;
        bad_edge += (col == 0 || col == g.n - 1) ? 1 : 0;
      }
    }
    std::printf("list mode: 2000 events of a central source; 10 runs, %d differ from the first; "
                "%zu pixels beyond 1e-5 of the largest, %zu of them in the first or last column; "
                "worst %.2e of the largest\n",
                different, bad, bad_edge, worst / largest);
  }
  return 0;
}
