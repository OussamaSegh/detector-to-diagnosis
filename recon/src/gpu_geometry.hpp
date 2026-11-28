// SPDX-License-Identifier: MIT
// The GPU projector's geometry on the host (Chapter 48): the arrays that kernels::Lines points
// into, built once from s and phi, in the kernels' precision. Shared by recon/src/gpu_projector.cpp
// and recon/cuda/gpu_projector.cu, which copies the same arrays to the device.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numeric>
#include <span>
#include <vector>

#include "recon/kernels.hpp"

namespace recon::detail {

template <typename Real>
struct HostGeometry {
  std::vector<Real> s, cos_phi, sin_phi;
  std::vector<unsigned char> along_x;
  std::vector<unsigned> view_family, family_begin, order;
  std::size_t views = 0, bins = 0, n = 0;
  Real pixel_mm = 0;

  HostGeometry(std::span<const double> s_mm, std::span<const double> phi, std::size_t v,
               std::size_t b, std::size_t size, double pixel)
      : views(v), bins(b), n(size), pixel_mm(static_cast<Real>(pixel)) {
    const std::size_t line_count = views * bins;
    s.resize(line_count);
    cos_phi.resize(line_count);
    sin_phi.resize(line_count);
    for (std::size_t l = 0; l < line_count; ++l) {
      s[l] = static_cast<Real>(s_mm[l]);
      cos_phi[l] = static_cast<Real>(std::cos(phi[l]));
      sin_phi[l] = static_cast<Real>(std::sin(phi[l]));
    }
    // The stepping axis per view, decided as JosephProjector decides it, in double.
    along_x.resize(views);
    for (std::size_t view = 0; view < views; ++view) {
      double ax = 0.0;
      double ay = 0.0;
      for (std::size_t bin = 0; bin < bins; ++bin) {
        ax += std::abs(std::sin(phi[(view * bins) + bin]));
        ay += std::abs(std::cos(phi[(view * bins) + bin]));
      }
      along_x[view] = ax >= ay ? 1 : 0;
    }
    // [snippet:families]
    // The families: the lines of a view sorted by angle, then by s; a family is a run of one
    // angle (the same phi, bit for bit, so the same cos and sin in the kernel).
    order.resize(line_count);
    view_family.push_back(0);
    for (std::size_t view = 0; view < views; ++view) {
      const auto first = order.begin() + static_cast<std::ptrdiff_t>(view * bins);
      std::iota(first, first + static_cast<std::ptrdiff_t>(bins),
                static_cast<unsigned>(view * bins));
      std::sort(first, first + static_cast<std::ptrdiff_t>(bins), [&](unsigned a, unsigned c) {
        return phi[a] != phi[c] ? phi[a] < phi[c] : s[a] < s[c];
      });
      for (std::size_t i = view * bins; i < (view + 1) * bins; ++i) {
        if (i == view * bins || phi[order[i]] != phi[order[i - 1]]) {
          family_begin.push_back(static_cast<unsigned>(i));
        }
      }
      view_family.push_back(static_cast<unsigned>(family_begin.size()));
    }
    family_begin.push_back(static_cast<unsigned>(line_count));
    // [/snippet:families]
  }

  // The kernels' view of arrays laid out as these (the host's own, or their device copies).
  kernels::Lines<Real> lines(const Real* s_p, const Real* c_p, const Real* sn_p,
                             const unsigned char* ax_p, const unsigned* vf_p, const unsigned* fb_p,
                             const unsigned* o_p) const {
    return {s_p, c_p, sn_p, ax_p, vf_p, fb_p, o_p, views, bins, n, pixel_mm};
  }
  kernels::Lines<Real> host() const {
    return lines(s.data(), cos_phi.data(), sin_phi.data(), along_x.data(), view_family.data(),
                 family_begin.data(), order.data());
  }
};

}  // namespace recon::detail
