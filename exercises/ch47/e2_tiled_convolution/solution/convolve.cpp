// SPDX-License-Identifier: MIT
// Exercise 47.2, a solution: a block loads its tile of x and the halo of kRadius values on each
// side into shared memory once, waits, and every thread reads its 2 kRadius + 1 values from there.
#include "convolve.hpp"

namespace ex {

// [snippet:kernel]
simt::Report convolve(simt::Global<const float> x, simt::Global<const float> w,
                      simt::Global<float> y, unsigned threads) {
  const std::size_t n = x.size();
  const unsigned blocks = n == 0 ? 1 : simt::blocks_for(n, threads);
  return simt::launch(blocks, threads, [=](simt::Thread& t) {
    const std::size_t tile = t.block_dim() + (2 * kRadius);
    auto s = t.shared<float>(tile);
    auto weights = t.shared<float>((2 * kRadius) + 1);
    // The tile starts kRadius before the block's first output; zero outside x.
    const auto first = static_cast<long long>(t.block_idx()) * t.block_dim() - kRadius;
    for (std::size_t k = t.thread_idx(); k < tile; k += t.block_dim()) {
      const long long i = first + static_cast<long long>(k);
      s.store(k,
              i >= 0 && i < static_cast<long long>(n) ? x.load(static_cast<std::size_t>(i)) : 0.0F);
    }
    for (std::size_t k = t.thread_idx(); k < weights.size(); k += t.block_dim()) {
      weights.store(k, w.load(k));
    }
    t.sync();  // every value of the tile is written before any thread reads its neighbors'
    const std::size_t i = t.global_idx();
    if (i < n) {
      float sum = 0.0F;
      for (std::size_t j = 0; j <= 2 * kRadius; ++j) {
        sum += weights.load(j) * s.load(t.thread_idx() + j);
      }
      y.store(i, sum);
    }
  });
}
// [/snippet:kernel]

}  // namespace ex
