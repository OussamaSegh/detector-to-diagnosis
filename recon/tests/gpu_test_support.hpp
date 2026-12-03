// SPDX-License-Identifier: MIT
// Shared by the GPU projector's tests on the CPU path (test_gpu_projector.cpp, label unit) and on
// the device (test_gpu_device.cpp, label gpu): three geometries, the oracle JosephProjector, and
// the checks, each for one device and one precision.
#pragma once

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <numeric>
#include <random>
#include <string>
#include <vector>

#include "recon/gpu_projector.hpp"
#include "recon/joseph.hpp"

namespace gpu_test {

struct Geometry {
  std::string name;
  std::size_t views = 0, bins = 0, n = 0;
  double pixel_mm = 2.0;
  std::vector<double> s, phi;
  recon::JosephProjector oracle() const { return {s, phi, views, bins, n, pixel_mm}; }
  recon::GpuProjector gpu(recon::Device d, recon::Precision p) const {
    return {s, phi, views, bins, n, pixel_mm, d, p};
  }
  std::vector<std::size_t> all() const {
    std::vector<std::size_t> v(views);
    std::iota(v.begin(), v.end(), 0U);
    return v;
  }
};

// Parallel beam: one angle per view, s uniform and ascending (Chapter 29's test geometry).
inline Geometry parallel_beam() {
  Geometry g{"parallel beam", 60, 81, 64, 2.0, {}, {}};
  for (std::size_t v = 0; v < g.views; ++v) {
    for (std::size_t b = 0; b < g.bins; ++b) {
      g.s.push_back((static_cast<double>(b) - 40.0) * 1.6);
      g.phi.push_back(static_cast<double>(v) * std::numbers::pi / 60.0);
    }
  }
  return g;
}

// As MiniDAQ's sinogram: two angles per view (odd bins half a view further), s descending and
// not uniform (lines between crystals on a ring of 156 mm).
inline Geometry interleaved() {
  Geometry g{"interleaved", 48, 75, 64, 2.0, {}, {}};
  for (std::size_t v = 0; v < g.views; ++v) {
    for (std::size_t b = 0; b < g.bins; ++b) {
      const double half_step = (b % 2 == 1 ? 0.5 : 0.0) * std::numbers::pi / 96.0;
      g.s.push_back(-156.0 * std::sin((static_cast<double>(b) - 37.0) * std::numbers::pi / 192.0));
      g.phi.push_back((static_cast<double>(v) * std::numbers::pi / 48.0) + half_step);
    }
  }
  return g;
}

// Every line at an angle of its own: families of one line each.
inline Geometry scattered() {
  Geometry g{"scattered", 24, 41, 32, 2.0, {}, {}};
  std::mt19937_64 rng(48);
  std::uniform_real_distribution<double> jitter(-0.02, 0.02);
  std::uniform_real_distribution<double> s(-40.0, 40.0);
  for (std::size_t v = 0; v < g.views; ++v) {
    for (std::size_t b = 0; b < g.bins; ++b) {
      g.s.push_back(s(rng));
      g.phi.push_back((static_cast<double>(v) * std::numbers::pi / 24.0) + jitter(rng));
    }
  }
  return g;
}

inline std::vector<Geometry> geometries() { return {parallel_beam(), interleaved(), scattered()}; }

inline std::vector<double> random_vector(std::size_t size, unsigned seed) {
  std::mt19937_64 rng(seed);
  std::uniform_real_distribution<double> u(0.0, 1.0);
  std::vector<double> v(size);
  for (auto& e : v) e = u(rng);
  return v;
}

inline double largest_difference(const std::vector<double>& a, const std::vector<double>& b) {
  double d = 0.0;
  for (std::size_t i = 0; i < a.size(); ++i) d = std::max(d, std::abs(a[i] - b[i]));
  return d;
}

inline double largest(const std::vector<double>& a) {
  double m = 0.0;
  for (const double v : a) m = std::max(m, std::abs(v));
  return m;
}

// The tolerances of SRS-REC-011 and SRS-REC-012 (CR-0053), relative to the largest value, for an
// image n pixels wide: in single precision the worst case of a line's 2 n roundings, each at most
// 2^-24 relative, so 2 n 2^-24 (7.6e-6 at 64 pixels, 1.5e-5 at 128); in double 1e-12.
inline double tolerance(recon::Precision p, std::size_t n) {
  return p == recon::Precision::single ? 2.0 * static_cast<double>(n) * std::ldexp(1.0, -24)
                                       : 1e-12;
}

inline const char* name(recon::Precision p) {
  return p == recon::Precision::single ? "single" : "double";
}

// SRS-REC-011: the forward projection is recon_cpp's.
inline void forward_is_josephs(recon::Device d, recon::Precision p) {
  for (const auto& g : geometries()) {
    const auto oracle = g.oracle();
    const auto gpu = g.gpu(d, p);
    const auto x = random_vector(g.n * g.n, 1);
    std::vector<double> want(g.views * g.bins);
    std::vector<double> got(g.views * g.bins);
    oracle.forward(x, g.all(), want);
    gpu.forward(x, g.all(), got);
    EXPECT_LE(largest_difference(got, want), tolerance(p, g.n) * largest(want))
        << g.name << ", " << name(p);
    // A subset of views is the rows of its views.
    const std::vector<std::size_t> subset{3, 7, 11, 19};
    std::vector<double> part(subset.size() * g.bins);
    gpu.forward(x, subset, part);
    for (std::size_t k = 0; k < subset.size(); ++k) {
      for (std::size_t b = 0; b < g.bins; ++b) {
        ASSERT_EQ(part[(k * g.bins) + b], got[(subset[k] * g.bins) + b]) << g.name;
      }
    }
  }
}

// SRS-REC-012: the backprojection is recon_cpp's, and the adjoint of the forward projection.
inline void back_is_josephs_and_the_adjoint(recon::Device d, recon::Precision p) {
  for (const auto& g : geometries()) {
    const auto oracle = g.oracle();
    const auto gpu = g.gpu(d, p);
    const auto y = random_vector(g.views * g.bins, 2);
    std::vector<double> want(g.n * g.n);
    std::vector<double> got(g.n * g.n);
    oracle.back(y, g.all(), want);
    gpu.back(y, g.all(), got);
    EXPECT_LE(largest_difference(got, want), tolerance(p, g.n) * largest(want))
        << g.name << ", " << name(p);
    for (unsigned seed = 3; seed < 6; ++seed) {
      const auto x = random_vector(g.n * g.n, seed);
      const auto yy = random_vector(g.views * g.bins, seed + 10);
      std::vector<double> ax(g.views * g.bins);
      std::vector<double> aty(g.n * g.n);
      gpu.forward(x, g.all(), ax);
      gpu.back(yy, g.all(), aty);
      const double lhs = std::inner_product(ax.begin(), ax.end(), yy.begin(), 0.0);
      const double rhs = std::inner_product(x.begin(), x.end(), aty.begin(), 0.0);
      EXPECT_NEAR(lhs / rhs, 1.0, tolerance(p, g.n)) << g.name << ", " << name(p);
    }
  }
}

// MLEM with OSEM subsets (every k-th view), as tools/recon/mlem.py does it, on any projector.
template <typename Projector>
std::vector<double> osem(const Projector& a, const Geometry& g, const std::vector<double>& counts,
                         int iterations, std::size_t subsets) {
  std::vector<double> x(g.n * g.n, 1.0);
  for (int it = 0; it < iterations; ++it) {
    for (std::size_t s = 0; s < subsets; ++s) {
      std::vector<std::size_t> views;
      for (std::size_t v = s; v < g.views; v += subsets) views.push_back(v);
      std::vector<double> rows(views.size() * g.bins);
      for (std::size_t k = 0; k < views.size(); ++k) {
        std::copy_n(counts.begin() + static_cast<std::ptrdiff_t>(views[k] * g.bins), g.bins,
                    rows.begin() + static_cast<std::ptrdiff_t>(k * g.bins));
      }
      std::vector<double> ybar(rows.size());
      a.forward(x, views, ybar);
      std::vector<double> ratio(rows.size());
      for (std::size_t i = 0; i < rows.size(); ++i)
        ratio[i] = ybar[i] > 0.0 ? rows[i] / ybar[i] : 0.0;
      std::vector<double> ones(rows.size(), 1.0);
      std::vector<double> sens(x.size());
      std::vector<double> update(x.size());
      a.back(ones, views, sens);
      a.back(ratio, views, update);
      for (std::size_t p = 0; p < x.size(); ++p)
        x[p] = sens[p] > 0.0 ? x[p] * update[p] / sens[p] : 0.0;
    }
  }
  return x;
}

// SRS-REC-014: OSEM on the GPU projector gives recon_cpp's image within 1e-3 of its largest
// value after 10 iterations of 4 subsets.
inline void osem_is_josephs(recon::Device d, recon::Precision p) {
  const Geometry g = interleaved();
  // A disc with a hot spot, projected by the oracle, with Poisson noise.
  std::vector<double> truth(g.n * g.n, 0.0);
  for (std::size_t r = 0; r < g.n; ++r) {
    for (std::size_t c = 0; c < g.n; ++c) {
      const double x = (static_cast<double>(c) - 31.5) * g.pixel_mm;
      const double y = (static_cast<double>(r) - 31.5) * g.pixel_mm;
      const double r2 = (x * x) + (y * y);
      truth[(r * g.n) + c] =
          (r2 < 50.0 * 50.0 ? 1.0 : 0.0) + (std::hypot(x - 15.0, y) < 8.0 ? 3.0 : 0.0);
    }
  }
  const auto oracle = g.oracle();
  std::vector<double> ybar(g.views * g.bins);
  oracle.forward(truth, g.all(), ybar);
  std::mt19937_64 rng(24);
  std::vector<double> counts(ybar.size());
  for (std::size_t i = 0; i < ybar.size(); ++i) {
    // A line that misses the disc has mean 0, which poisson_distribution does not accept.
    if (ybar[i] > 0.0) {
      counts[i] = static_cast<double>(std::poisson_distribution<int>(ybar[i] * 0.5)(rng));
    }
  }
  const auto want = osem(oracle, g, counts, 10, 4);
  const auto got = osem(g.gpu(d, p), g, counts, 10, 4);
  EXPECT_LE(largest_difference(got, want), 1e-3 * largest(want)) << name(p);
}

}  // namespace gpu_test
