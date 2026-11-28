// SPDX-License-Identifier: MIT
// Exercise 47.4, the corrected kernel: a barrier after every step, down to the last; the tail of
// the last block reads zeros instead of counts past the end; any block size, not only powers of
// two.
#include "reduce.hpp"

#include <bit>

namespace ex {

// [snippet:fix]
simt::Report block_sums(simt::Global<const std::uint32_t> counts, simt::Global<std::uint64_t> sums,
                        unsigned threads) {
  const std::size_t n = counts.size();
  const unsigned blocks = n == 0 ? 1 : simt::blocks_for(n, threads);
  return simt::launch(blocks, threads, [=](simt::Thread& t) {
    const unsigned tid = t.thread_idx();
    const unsigned dim = t.block_dim();
    auto s = t.shared<std::uint64_t>(dim);
    const std::size_t i = t.global_idx();
    s.store(tid, i < n ? counts.load(i) : 0);  // the last block's tail adds zeros
    t.sync();
    // Each step folds the upper half onto the lower; std::bit_ceil makes any size a power of two,
    // whose missing upper elements count as zero.
    for (unsigned k = std::bit_ceil(dim) / 2; k > 0; k >>= 1) {
      if (tid < k && tid + k < dim) {
        s.store(tid, s.load(tid) + s.load(tid + k));
      }
      t.sync();  // every step, the last ones too: a warp is not a promise of lockstep
    }
    if (tid == 0 && t.block_idx() < sums.size()) {
      sums.store(t.block_idx(), s.load(0));
    }
  });
}
// [/snippet:fix]

}  // namespace ex
