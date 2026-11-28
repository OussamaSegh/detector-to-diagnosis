// SPDX-License-Identifier: MIT
// Exercise 47.2, the starter: correct, and every output reads its 2 kRadius + 1 inputs from
// global memory, so each input is read 9 times.
// TODO: load the block's tile and its halo into shared memory once (t.shared<float>), wait for
// the whole block (t.sync()), and read the neighbors from there.
#include "convolve.hpp"

namespace ex {

simt::Report convolve(simt::Global<const float> x, simt::Global<const float> w,
                      simt::Global<float> y, unsigned threads) {
  const std::size_t n = x.size();
  const unsigned blocks = n == 0 ? 1 : simt::blocks_for(n, threads);
  return simt::launch(blocks, threads, [=](simt::Thread& t) {
    const std::size_t i = t.global_idx();
    if (i >= n) {
      return;
    }
    float sum = 0.0F;
    for (std::size_t j = 0; j <= 2 * kRadius; ++j) {
      const long long k = static_cast<long long>(i + j) - kRadius;
      sum += w.load(j) *
             (k >= 0 && k < static_cast<long long>(n) ? x.load(static_cast<std::size_t>(k)) : 0.0F);
    }
    y.store(i, sum);
  });
}

}  // namespace ex
