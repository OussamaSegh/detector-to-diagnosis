// SPDX-License-Identifier: MIT
// MDQ-PR-132: is 2n x 2^-24 a worst case for the GPU projector's forward projection in single
// precision? The program runs the released kernel (recon/include/recon/kernels.hpp) in float
// and in double on the same lines, for random images and for an image built against one line:
// at each step of that line, the pixel whose interpolation weight the single-precision
// crossing() rounds up is 1 and its neighbour is 0. The image holds only 0 and 1, so it is the
// same in both precisions, and the difference is the arithmetic's alone.
//
//   g++ -O2 -std=c++20 -ffp-contract=off -Irecon/include \
//       measurements/mdq-pr-132/weights_rounding.cpp -o weights_rounding
//   ./weights_rounding N PIXEL_MM
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <numbers>
#include <random>
#include <vector>

#include "recon/kernels.hpp"

namespace {

using recon::kernels::crossing;
using recon::kernels::forward_line;
using recon::kernels::Lines;

struct Geometry {
  std::size_t n;
  std::size_t views = 96;
  std::size_t bins;
  std::vector<double> s, cos_phi, sin_phi;
  std::vector<float> s_f, cos_f, sin_f;
  std::vector<unsigned char> along_x;
  Lines<double> d{};
  Lines<float> f{};

  Geometry(std::size_t pixels, double pixel_mm) : n{pixels}, bins{pixels} {
    for (std::size_t v = 0; v < views; ++v) {
      const double phi =
          (static_cast<double>(v) + 0.37) * std::numbers::pi / static_cast<double>(views);
      along_x.push_back(std::fabs(std::sin(phi)) > std::fabs(std::cos(phi)) ? 1 : 0);
      for (std::size_t b = 0; b < bins; ++b) {
        s.push_back(
            ((static_cast<double>(b) - (static_cast<double>(bins - 1) / 2.0)) * pixel_mm * 0.999) +
            0.123);
        cos_phi.push_back(std::cos(phi));
        sin_phi.push_back(std::sin(phi));
      }
    }
    s_f.assign(s.begin(), s.end());
    cos_f.assign(cos_phi.begin(), cos_phi.end());
    sin_f.assign(sin_phi.begin(), sin_phi.end());
    d = {s.data(), cos_phi.data(), sin_phi.data(), along_x.data(), nullptr,
         nullptr,  nullptr,        views,          bins,           n,
         pixel_mm};
    f = {s_f.data(),
         cos_f.data(),
         sin_f.data(),
         along_x.data(),
         nullptr,
         nullptr,
         nullptr,
         views,
         bins,
         n,
         static_cast<float>(pixel_mm)};
  }

  // The largest value of the forward projection, and the largest difference of the two precisions.
  void compare(const std::vector<double>& image, double& largest, double& difference) const {
    const std::vector<float> image_f(image.begin(), image.end());
    largest = 0;
    difference = 0;
    for (std::size_t v = 0; v < views; ++v) {
      for (std::size_t b = 0; b < bins; ++b) {
        const std::size_t l = (v * bins) + b;
        const double exact = forward_line(d, image.data(), v, l);
        const double single = forward_line(f, image_f.data(), v, l);
        largest = std::max(largest, std::fabs(exact));
        difference = std::max(difference, std::fabs(exact - single));
      }
    }
  }

  // An image of 0 and 1 against line l: at each step the pixel whose weight is rounded up is 1.
  [[nodiscard]] std::vector<double> against(std::size_t view, std::size_t l) const {
    const bool x = along_x[view] != 0;
    std::vector<double> image(n * n, 0.0);
    for (std::size_t k = 0; k < n; ++k) {
      const double exact = crossing(d, l, x, k);
      const double single = crossing(f, l, x, k);
      const auto lo = static_cast<long long>(std::floor(exact));
      if (lo < 0 || lo + 1 >= static_cast<long long>(n)) {
        continue;
      }
      const auto i = static_cast<std::size_t>(lo) + (single > exact ? 1U : 0U);
      image[x ? (i * n) + k : (k * n) + i] = 1.0;
    }
    return image;
  }
};

}  // namespace

int main(int argc, char** argv) {
  const std::size_t n = argc > 1 ? static_cast<std::size_t>(std::atoi(argv[1])) : 128;
  const double pixel_mm = argc > 2 ? std::atof(argv[2]) : 2.0;
  const Geometry g{n, pixel_mm};
  const double tolerance = 2.0 * static_cast<double>(n) * std::ldexp(1.0, -24);
  std::printf("n = %zu pixels of %.2f mm, %zu views of %zu lines; SRS-REC-011: %.3e\n", n, pixel_mm,
              g.views, g.bins, tolerance);

  std::mt19937_64 rng(7);
  std::uniform_real_distribution<double> uniform(0.0, 1.0);
  double worst = 0;
  for (int t = 0; t < 20; ++t) {
    std::vector<double> image(n * n);
    std::ranges::generate(image, [&] { return uniform(rng); });
    double largest = 0;
    double difference = 0;
    g.compare(image, largest, difference);
    worst = std::max(worst, difference / largest);
  }
  std::printf("20 random images: at most %.3e of the largest value, %.2f of the tolerance\n", worst,
              worst / tolerance);

  // The lines whose own image differs most on the line itself, then the whole projection of each.
  struct Candidate {
    double relative;
    std::size_t view, line;
  };
  std::vector<Candidate> candidates;
  for (std::size_t v = 0; v < g.views; ++v) {
    for (std::size_t b = 0; b < g.bins; ++b) {
      const std::size_t l = (v * g.bins) + b;
      const std::vector<double> image = g.against(v, l);
      const std::vector<float> image_f(image.begin(), image.end());
      const double exact = forward_line(g.d, image.data(), v, l);
      const double single = forward_line(g.f, image_f.data(), v, l);
      if (exact > 0) {
        candidates.push_back({std::fabs(exact - single) / exact, v, l});
      }
    }
  }
  std::ranges::sort(candidates,
                    [](const Candidate& a, const Candidate& b) { return a.relative > b.relative; });
  for (std::size_t i = 0; i < 3 && i < candidates.size(); ++i) {
    double largest = 0;
    double difference = 0;
    g.compare(g.against(candidates[i].view, candidates[i].line), largest, difference);
    std::printf(
        "image of 0 and 1 against line %zu of view %zu: %.3e of the largest value, %.2f of the "
        "tolerance\n",
        candidates[i].line % g.bins, candidates[i].view, difference / largest,
        (difference / largest) / tolerance);
  }
  return 0;
}
