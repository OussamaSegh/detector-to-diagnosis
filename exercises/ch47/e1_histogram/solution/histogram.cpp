// SPDX-License-Identifier: MIT
// Exercise 47.1, a solution: each block counts into a histogram in its shared memory, then adds
// it to the global one once, so global memory sees kBins atomics per block instead of one per
// energy.
#include "histogram.hpp"

namespace ex {

// [snippet:kernel]
simt::Report histogram(simt::Global<const std::uint16_t> energies, simt::Global<std::uint32_t> bins,
                       unsigned blocks, unsigned threads) {
  return simt::launch(blocks, threads, [=](simt::Thread& t) {
    auto local = t.shared<std::uint32_t>(kBins);
    // Shared memory is garbage on a GPU: the block zeroes its own, then waits for every thread.
    for (std::size_t b = t.thread_idx(); b < kBins; b += t.block_dim()) {
      local.store(b, 0);
    }
    t.sync();
    // A grid-stride loop: any grid covers any number of energies.
    for (std::size_t i = t.global_idx(); i < energies.size(); i += t.grid_size()) {
      // An energy above 12 bits would index past the shared histogram: the last bin counts it.
      const std::size_t b = energies.load(i) >> kShift;
      local.atomic_add(b < kBins ? b : kBins - 1, 1);
    }
    t.sync();
    // One global atomic per bin per block, and none for an empty bin.
    for (std::size_t b = t.thread_idx(); b < kBins; b += t.block_dim()) {
      if (const auto c = local.load(b); c != 0) {
        bins.atomic_add(b, c);
      }
    }
  });
}
// [/snippet:kernel]

}  // namespace ex
