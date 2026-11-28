// SPDX-License-Identifier: MIT
// Exercise 47.4: the counts of each block of a sinogram row, summed on the GPU's model.
#pragma once

#include <cstdint>

#include "simt.hpp"

namespace ex {

// sums[b] = the sum of counts[b * threads .. (b + 1) * threads), the last block shorter; sums has
// simt::blocks_for(counts.size(), threads) entries. One block of `threads` threads per entry.
simt::Report block_sums(simt::Global<const std::uint32_t> counts, simt::Global<std::uint64_t> sums,
                        unsigned threads);

}  // namespace ex
