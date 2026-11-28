// SPDX-License-Identifier: MIT
// Exercise 48.1: the forward projection as a kernel, one thread per line.
#pragma once

#include "joseph.hpp"
#include "simt.hpp"

namespace ex {

// sino[view * bins + bin] = the line integral of image along (view, bin), with the bits of
// ex::forward_line. Blocks of `threads` threads.
simt::Report forward(const Geometry& g, simt::Global<const float> image, simt::Global<float> sino,
                     unsigned threads);

}  // namespace ex
