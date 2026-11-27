// SPDX-License-Identifier: MIT
// Exercise 46.4: the backprojection on threads (the change under review).
#pragma once

#include <cstddef>
#include <span>

#include "geometry.hpp"
#include "harness.hpp"

namespace ex {

// image = the backprojection of `sino` (one value per line of g), on `threads` threads of
// ex::parallel_chunks. The result is the backprojection of tests/geometry.hpp's walk to rounding,
// the same bits in every run with the same number of threads.
void backproject(const Geometry& g, std::span<const double> sino, AuditedImage& image,
                 unsigned threads);

}  // namespace ex
