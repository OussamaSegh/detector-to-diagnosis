// SPDX-License-Identifier: MIT
// Exercise 47.1, the starter: correct, and every energy is one atomic addition in global memory.
// TODO: count into a histogram in the block's shared memory first (t.shared<std::uint32_t>), and
// add it to `bins` once per block. Mind the barriers.
#include "histogram.hpp"

namespace ex {

simt::Report histogram(simt::Global<const std::uint16_t> energies, simt::Global<std::uint32_t> bins,
                       unsigned blocks, unsigned threads) {
  return simt::launch(blocks, threads, [=](simt::Thread& t) {
    for (std::size_t i = t.global_idx(); i < energies.size(); i += t.grid_size()) {
      bins.atomic_add(energies.load(i) >> kShift, 1);
    }
  });
}

}  // namespace ex
