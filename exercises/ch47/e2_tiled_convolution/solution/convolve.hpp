// SPDX-License-Identifier: MIT
// Exercise 47.2: a convolution with a tile in shared memory.
#pragma once

#include "simt.hpp"

namespace ex {

inline constexpr unsigned kRadius = 4;  // the kernel has 2 kRadius + 1 weights

// y[i] = sum over j = -kRadius .. kRadius, in that order, of w[j + kRadius] x[i + j], with x = 0
// outside [0, n). One thread per output, blocks of `threads`; y has the size of x.
simt::Report convolve(simt::Global<const float> x, simt::Global<const float> w,
                      simt::Global<float> y, unsigned threads);

}  // namespace ex
