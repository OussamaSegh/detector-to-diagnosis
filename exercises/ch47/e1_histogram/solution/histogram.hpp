// SPDX-License-Identifier: MIT
// Exercise 47.1: an energy histogram on the GPU's model.
#pragma once

#include <cstdint>

#include "simt.hpp"

namespace ex {

inline constexpr unsigned kBins = 64;  // 12-bit energies, 64 channels each
inline constexpr unsigned kShift = 6;  // bin = energy >> kShift

// Adds the histogram of `energies` into `bins` (kBins counts, zeroed by the caller), with `blocks`
// blocks of `threads` threads, each thread taking every grid_size()-th energy. An energy above
// 12 bits (4095) is counted in the last bin.
simt::Report histogram(simt::Global<const std::uint16_t> energies, simt::Global<std::uint32_t> bins,
                       unsigned blocks, unsigned threads);

}  // namespace ex
