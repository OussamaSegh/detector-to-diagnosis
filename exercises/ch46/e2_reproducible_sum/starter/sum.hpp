// SPDX-License-Identifier: MIT
// Exercise 46.2: a parallel sum whose bits do not depend on the number of threads.
#pragma once

#include <cstddef>
#include <span>

namespace ex {

// The values are cut into blocks of kBlock, whatever the number of threads.
inline constexpr std::size_t kBlock = 4096;

// The sum of `values` on `threads` threads (0: the hardware's concurrency). The result is the
// same bit for bit for every number of threads, and within a few units in the last place of
// the exact sum, even when large values cancel.
double sum(std::span<const double> values, unsigned threads);

}  // namespace ex
