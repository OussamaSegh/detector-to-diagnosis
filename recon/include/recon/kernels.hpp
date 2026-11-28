// SPDX-License-Identifier: MIT
// The GPU projector's kernels (Chapter 48): one line of the forward projection, ray-driven, and
// one pixel of the backprojection, voxel-driven, written once for the CPU and the GPU. Under nvcc
// (__CUDACC__) they are __host__ __device__ functions that the CUDA kernels of
// recon/cuda/gpu_projector.cu call, one thread per line or per pixel; in a C++ build the same
// functions run in a loop on the CPU, which is how ctest checks them without a GPU.
//
// The geometry is JosephProjector's (recon/joseph.hpp): a line is p . (cos phi, sin phi) = s, the
// image n x n pixels of pixel_mm stored row by row ([row, column] = [y, x]), and a view is
// stepped one column at a time (along_x) or one row at a time. At step k the line crosses the
// stepping axis's pixel center u_k = (k - (n - 1) / 2) pixel_mm at the fractional pixel f across
// it, and the two pixels floor(f) and floor(f) + 1 share the step's length (1 - frac, frac).
//
// The backprojection is the adjoint of the forward projection because both compute f with the
// same function, crossing(), from the same inputs: a pixel finds the lines that cross it, and
// gives each the weight the line's walk gives the pixel. A pixel cannot loop over every line of a
// view (that would cost bins times more), so the lines of a view are grouped into families of one
// angle, sorted by s; along a family f is monotonic in s, and a binary search finds the few lines
// within one pixel. MiniDAQ's sinogram has two angles per view (the interleaved bins).
#pragma once

#include <cmath>
#include <cstddef>

#if defined(__CUDACC__)
#define RECON_HD __host__ __device__
#else
#define RECON_HD
#endif

namespace recon::kernels {

// [snippet:lines]
// The geometry as a kernel reads it: pointers, so that the same struct describes host arrays
// (the CPU path) and device arrays (the GPU path). Line l = view * bins + bin.
template <typename Real>
struct Lines {
  const Real* s;                 // views * bins: distance from the axis, mm
  const Real* cos_phi;           // views * bins
  const Real* sin_phi;           // views * bins
  const unsigned char* along_x;  // views: 1 if the view is stepped one column at a time
  // The families of a view v are view_family[v] .. view_family[v + 1] - 1; family f holds the
  // lines order[family_begin[f]] .. order[family_begin[f + 1] - 1], of one angle, s ascending.
  const unsigned* view_family;   // views + 1
  const unsigned* family_begin;  // families + 1
  const unsigned* order;         // views * bins: line indices
  std::size_t views;
  std::size_t bins;
  std::size_t n;
  Real pixel_mm;
};
// [/snippet:lines]

// [snippet:crossing]
// The fractional pixel across line l at step k of its walk.
template <typename Real>
RECON_HD inline Real crossing(const Lines<Real>& g, std::size_t l, bool along_x, std::size_t k) {
  const Real half = (static_cast<Real>(g.n) - Real(1)) / Real(2);
  const Real u = (static_cast<Real>(k) - half) * g.pixel_mm;  // the step's pixel center
  // x cos + y sin = s, solved for the coordinate across the stepping axis.
  const Real v = along_x ? (g.s[l] - (u * g.cos_phi[l])) / g.sin_phi[l]
                         : (g.s[l] - (u * g.sin_phi[l])) / g.cos_phi[l];
  return (v / g.pixel_mm) + half;
}

// The length of one step of line l.
template <typename Real>
RECON_HD inline Real step_mm(const Lines<Real>& g, std::size_t l, bool along_x) {
  const Real d = along_x ? g.sin_phi[l] : g.cos_phi[l];
  return g.pixel_mm / (d < Real(0) ? -d : d);
}
// [/snippet:crossing]

// [snippet:forward]
// The line integral of `image` along line l of view `view` (ray-driven: one thread per line).
template <typename Real>
RECON_HD inline Real forward_line(const Lines<Real>& g, const Real* image, std::size_t view,
                                  std::size_t l) {
  const bool along_x = g.along_x[view] != 0;
  const auto n = static_cast<long long>(g.n);
  Real sum = 0;
  for (long long k = 0; k < n; ++k) {
    const Real f = crossing(g, l, along_x, static_cast<std::size_t>(k));
    const Real lo_f = std::floor(f);
    const Real frac = f - lo_f;
    const auto lo = static_cast<long long>(lo_f);
    if (lo >= 0 && lo < n) {
      sum += image[along_x ? (lo * n) + k : (k * n) + lo] * (Real(1) - frac);
    }
    if (lo + 1 >= 0 && lo + 1 < n) {
      sum += image[along_x ? ((lo + 1) * n) + k : (k * n) + lo + 1] * frac;
    }
  }
  return sum * step_mm(g, l, along_x);
}
// [/snippet:forward]

// The first index i in [first, last) of order[] whose line has s > value (s ascending).
template <typename Real>
RECON_HD inline unsigned first_above(const Lines<Real>& g, unsigned first, unsigned last,
                                     Real value) {
  while (first < last) {
    const unsigned mid = first + ((last - first) / 2);
    if (g.s[g.order[mid]] > value) {
      last = mid;
    } else {
      first = mid + 1;
    }
  }
  return first;
}

// [snippet:back]
// The backprojection into one pixel of the sinogram rows of the views selected[0..count)
// (voxel-driven: one thread per pixel, a gather; sino row k belongs to view selected[k]).
template <typename Real, typename Index>
RECON_HD inline Real back_pixel(const Lines<Real>& g, const Real* sino, const Index* selected,
                                std::size_t count, std::size_t pixel) {
  const std::size_t row = pixel / g.n;
  const std::size_t col = pixel % g.n;
  const Real half = (static_cast<Real>(g.n) - Real(1)) / Real(2);
  const Real x = (static_cast<Real>(col) - half) * g.pixel_mm;
  const Real y = (static_cast<Real>(row) - half) * g.pixel_mm;
  Real sum = 0;
  for (std::size_t k = 0; k < count; ++k) {
    const auto view = static_cast<std::size_t>(selected[k]);
    const bool along_x = g.along_x[view] != 0;
    const std::size_t step = along_x ? col : row;  // the walk's step through this pixel
    const auto across = static_cast<long long>(along_x ? row : col);  // its index across the line
    for (unsigned f = g.view_family[view]; f < g.view_family[view + 1]; ++f) {
      const unsigned first = g.family_begin[f];
      const unsigned last = g.family_begin[f + 1];
      const std::size_t l0 = g.order[first];  // any line of the family: they share the angle
      // A line of this angle crosses the pixel's step within one pixel when its s is within
      // pixel_mm |sin| (along x) or |cos| of the s of the parallel line through the center. The
      // window is widened, and crossing() decides, as the forward walk does.
      const Real center = (x * g.cos_phi[l0]) + (y * g.sin_phi[l0]);
      const Real d = along_x ? g.sin_phi[l0] : g.cos_phi[l0];
      const Real reach =
          (g.pixel_mm * (d < Real(0) ? -d : d) * Real(1.01)) + (g.pixel_mm * Real(1e-3));
      for (unsigned i = first_above(g, first, last, center - reach);
           i < last && g.s[g.order[i]] < center + reach; ++i) {
        const std::size_t l = g.order[i];
        const Real fx = crossing(g, l, along_x, step);
        const Real lo_f = std::floor(fx);
        const auto lo = static_cast<long long>(lo_f);  // compared as integers, not floats
        Real w = 0;
        if (across == lo) {
          w = Real(1) - (fx - lo_f);
        } else if (across == lo + 1) {
          w = fx - lo_f;
        } else {
          continue;
        }
        sum += sino[(k * g.bins) + (l % g.bins)] * w * step_mm(g, l, along_x);
      }
    }
  }
  return sum;
}
// [/snippet:back]

}  // namespace recon::kernels
