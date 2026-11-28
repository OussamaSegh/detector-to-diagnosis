// SPDX-License-Identifier: MIT
// Exercise 48.1, a solution: ray-driven, one thread per line. Each thread writes only its own
// line, so no atomics, and sums its steps in the oracle's order, so the same bits.
#include "forward.hpp"

#include <cmath>

namespace ex {

// [snippet:kernel]
simt::Report forward(const Geometry& g, simt::Global<const float> image, simt::Global<float> sino,
                     unsigned threads) {
  const std::size_t lines = g.lines();
  return simt::launch(simt::blocks_for(lines, threads), threads, [=](simt::Thread& t) {
    const std::size_t l = t.global_idx();
    if (l >= lines) {
      return;  // the grid is rounded up to whole blocks; this kernel has no barrier
    }
    const auto view = static_cast<unsigned>(l / g.bins);
    const auto bin = static_cast<unsigned>(l % g.bins);
    const auto n = static_cast<long long>(g.n);
    float sum = 0.0F;
    for (unsigned k = 0; k < g.n; ++k) {
      const float f = g.crossing(view, bin, k);
      const float lo_f = std::floor(f);
      const float frac = f - lo_f;
      const auto lo = static_cast<long long>(lo_f);
      if (lo >= 0 && lo < n) {
        sum += image.load(g.index(view, k, static_cast<unsigned>(lo))) * (1.0F - frac);
      }
      if (lo + 1 >= 0 && lo + 1 < n) {
        sum += image.load(g.index(view, k, static_cast<unsigned>(lo + 1))) * frac;
      }
    }
    sino.store(l, sum * g.step(view));
  });
}
// [/snippet:kernel]

}  // namespace ex
