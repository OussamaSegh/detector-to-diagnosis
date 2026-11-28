// SPDX-License-Identifier: MIT
// Exercise 48.2: the backprojection as a kernel, one thread per pixel.
#pragma once

#include "joseph.hpp"
#include "simt.hpp"

namespace ex {

// image[row * n + col] = the sum over every line of sino[line] times the weight that line's
// forward walk gives the pixel: the adjoint of ex::forward_line. Blocks of `threads` threads.
simt::Report back(const Geometry& g, simt::Global<const float> sino, simt::Global<float> image,
                  unsigned threads);

}  // namespace ex
