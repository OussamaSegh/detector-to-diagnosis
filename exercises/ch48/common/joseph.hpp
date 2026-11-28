// SPDX-License-Identifier: MIT
// Chapter 48's exercises: a parallel-beam sinogram and Joseph's projector in single precision,
// as recon/kernels.hpp computes it, with its CPU oracles. Given, not to change.
//
// A line is p . (cos phi, sin phi) = s, with phi = view pi / views and s = (bin - (bins - 1) / 2)
// ds. The image is n x n pixels of `pixel` mm, row by row ([row, column] = [y, x]). A view is
// stepped one column at a time when |sin phi| >= |cos phi| (along x), else one row at a time. At
// step k the line crosses the stepping axis's pixel center at the fractional pixel f across it,
// and the pixels floor(f) and floor(f) + 1 get (1 - frac, frac) of the step's length.
#pragma once

#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

namespace ex {

struct Geometry {
  unsigned views = 60;
  unsigned bins = 91;
  unsigned n = 64;
  float pixel = 2.0F;  // mm
  float ds = 2.0F;     // mm between bins

  std::size_t lines() const { return static_cast<std::size_t>(views) * bins; }
  std::size_t pixels() const { return static_cast<std::size_t>(n) * n; }
  float phi(unsigned view) const {
    return static_cast<float>(static_cast<double>(view) * std::numbers::pi / views);
  }
  float c(unsigned view) const { return std::cos(phi(view)); }
  float s_of(unsigned view) const { return std::sin(phi(view)); }
  bool along_x(unsigned view) const { return std::abs(s_of(view)) >= std::abs(c(view)); }
  float s(unsigned bin) const {
    return (static_cast<float>(bin) - ((static_cast<float>(bins) - 1.0F) / 2.0F)) * ds;
  }
  float half() const { return (static_cast<float>(n) - 1.0F) / 2.0F; }

  // [snippet:crossing]
  // The fractional pixel across line (view, bin) at step k: the one function that the forward
  // projection and the backprojection share, so that one is the other's adjoint.
  float crossing(unsigned view, unsigned bin, unsigned k) const {
    const float u = (static_cast<float>(k) - half()) * pixel;
    const float v = along_x(view) ? (s(bin) - (u * c(view))) / s_of(view)
                                  : (s(bin) - (u * s_of(view))) / c(view);
    return (v / pixel) + half();
  }
  float step(unsigned view) const { return pixel / std::abs(along_x(view) ? s_of(view) : c(view)); }
  // [/snippet:crossing]

  // The image index of step k at the pixel `across` it, for a view's stepping axis.
  std::size_t index(unsigned view, unsigned k, unsigned across) const {
    return along_x(view) ? (static_cast<std::size_t>(across) * n) + k
                         : (static_cast<std::size_t>(k) * n) + across;
  }
};

// The forward projection of one line, summed over k ascending: the oracle of Exercise 48.1, and
// the order a kernel must keep to give the same bits.
inline float forward_line(const Geometry& g, const float* image, unsigned view, unsigned bin) {
  float sum = 0.0F;
  const auto n = static_cast<long long>(g.n);
  for (unsigned k = 0; k < g.n; ++k) {
    const float f = g.crossing(view, bin, k);
    const float lo_f = std::floor(f);
    const float frac = f - lo_f;
    const auto lo = static_cast<long long>(lo_f);
    if (lo >= 0 && lo < n) {
      sum += image[g.index(view, k, static_cast<unsigned>(lo))] * (1.0F - frac);
    }
    if (lo + 1 >= 0 && lo + 1 < n) {
      sum += image[g.index(view, k, static_cast<unsigned>(lo + 1))] * frac;
    }
  }
  return sum * g.step(view);
}

inline std::vector<float> forward_cpu(const Geometry& g, const std::vector<float>& image) {
  std::vector<float> sino(g.lines());
  for (unsigned v = 0; v < g.views; ++v) {
    for (unsigned b = 0; b < g.bins; ++b) {
      sino[(static_cast<std::size_t>(v) * g.bins) + b] = forward_line(g, image.data(), v, b);
    }
  }
  return sino;
}

// The backprojection as the forward walk's scatter, on one thread, in double: the oracle of
// Exercise 48.2.
inline std::vector<double> back_cpu(const Geometry& g, const std::vector<float>& sino) {
  std::vector<double> image(g.pixels(), 0.0);
  const auto n = static_cast<long long>(g.n);
  for (unsigned v = 0; v < g.views; ++v) {
    for (unsigned b = 0; b < g.bins; ++b) {
      const double value =
          static_cast<double>(sino[(static_cast<std::size_t>(v) * g.bins) + b] * g.step(v));
      for (unsigned k = 0; k < g.n; ++k) {
        const float f = g.crossing(v, b, k);
        const float lo_f = std::floor(f);
        const auto frac = static_cast<double>(f - lo_f);
        const auto lo = static_cast<long long>(lo_f);
        if (lo >= 0 && lo < n) {
          image[g.index(v, k, static_cast<unsigned>(lo))] += value * (1.0 - frac);
        }
        if (lo + 1 >= 0 && lo + 1 < n) {
          image[g.index(v, k, static_cast<unsigned>(lo + 1))] += value * frac;
        }
      }
    }
  }
  return image;
}

}  // namespace ex
