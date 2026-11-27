// SPDX-License-Identifier: MIT
// Exercises 46.1 and 46.4 (each has its copy): a small parallel-beam geometry and the walk of one
// line through the image, as Joseph's method steps it in recon/src/joseph.cpp (Chapter 29). Given,
// not to change.
#pragma once

#include <cmath>
#include <cstddef>
#include <numbers>

namespace ex {

struct Geometry {
  std::size_t views = 48;  // angles 0 to pi, one view every pi / views
  std::size_t bins = 65;   // lines per view, one every bin_mm, centered on the axis
  std::size_t n = 48;      // n x n pixels, row by row ([row, column] = [y, x])
  double bin_mm = 2.0;
  double pixel_mm = 2.0;

  std::size_t lines() const { return views * bins; }
  std::size_t pixels() const { return n * n; }
};

// Calls visit(pixel, weight) for the up to 2 n pixels of line `line` (view line / bins, bin
// line % bins): the line is stepped one column (or one row) at a time, and at each step the two
// nearest pixels across it share the step's length by linear interpolation.
template <typename Visit>
void walk(const Geometry& g, std::size_t line, const Visit& visit) {
  const std::size_t view = line / g.bins;
  const std::size_t bin = line % g.bins;
  const double phi = static_cast<double>(view) * std::numbers::pi / static_cast<double>(g.views);
  const double s =
      (static_cast<double>(bin) - ((static_cast<double>(g.bins) - 1.0) / 2.0)) * g.bin_mm;
  const double c = std::cos(phi);
  const double sn = std::sin(phi);
  const bool along_x = std::abs(sn) >= std::abs(c);  // step one column at a time
  const double half = (static_cast<double>(g.n) - 1.0) / 2.0;
  const double step = g.pixel_mm / (along_x ? std::abs(sn) : std::abs(c));
  const auto size = static_cast<std::ptrdiff_t>(g.n);
  for (std::ptrdiff_t k = 0; k < size; ++k) {
    const double u = (static_cast<double>(k) - half) * g.pixel_mm;  // along the stepping axis
    // The line x cos(phi) + y sin(phi) = s, solved for the other coordinate.
    const double v = along_x ? (s - (u * c)) / sn : (s - (u * sn)) / c;
    const double f = (v / g.pixel_mm) + half;  // fractional pixel across the line
    const double lo_f = std::floor(f);
    const auto lo = static_cast<std::ptrdiff_t>(lo_f);
    for (int j = 0; j < 2; ++j) {
      const std::ptrdiff_t o = lo + j;
      if (o < 0 || o >= size) {
        continue;
      }
      const double w = (j == 0 ? 1.0 - (f - lo_f) : f - lo_f) * step;
      const std::ptrdiff_t row = along_x ? o : k;
      const std::ptrdiff_t col = along_x ? k : o;
      visit(static_cast<std::size_t>((row * size) + col), w);
    }
  }
}

}  // namespace ex
