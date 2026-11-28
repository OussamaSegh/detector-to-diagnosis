// SPDX-License-Identifier: MIT
// Exercise 48.2, a solution: voxel-driven, a gather. Each thread owns one pixel, so nothing is
// added with atomics and the sum has one order. For each view it finds the few bins whose line
// crosses the pixel's step within one pixel, by inverting the crossing (f is linear in s), and
// gives each the weight the forward walk gives: the same crossing(), the same floor.
#include "back.hpp"

#include <algorithm>
#include <cmath>

namespace ex {

// [snippet:kernel]
simt::Report back(const Geometry& g, simt::Global<const float> sino, simt::Global<float> image,
                  unsigned threads) {
  const std::size_t pixels = g.pixels();
  return simt::launch(simt::blocks_for(pixels, threads), threads, [=](simt::Thread& t) {
    const std::size_t p = t.global_idx();
    if (p >= pixels) {
      return;
    }
    const auto row = static_cast<unsigned>(p / g.n);
    const auto col = static_cast<unsigned>(p % g.n);
    const float hb = (static_cast<float>(g.bins) - 1.0F) / 2.0F;
    float sum = 0.0F;
    for (unsigned v = 0; v < g.views; ++v) {
      const bool along_x = g.along_x(v);
      const unsigned k = along_x ? col : row;  // the step of the walk through the pixel
      const auto across = static_cast<float>(along_x ? row : col);  // its index across the line
      const float d = along_x ? g.s_of(v) : g.c(v);
      const float other = along_x ? g.c(v) : g.s_of(v);
      const float u = (static_cast<float>(k) - g.half()) * g.pixel;
      // The s at which f = across - 1 and f = across + 1, as bins, widened by one each way:
      // crossing() decides below.
      const float b1 = ((((d * g.pixel * (across - 1.0F - g.half())) + (u * other)) / g.ds) + hb);
      const float b2 = ((((d * g.pixel * (across + 1.0F - g.half())) + (u * other)) / g.ds) + hb);
      const auto first = static_cast<long long>(std::floor(std::min(b1, b2))) - 1;
      const auto last = static_cast<long long>(std::ceil(std::max(b1, b2))) + 1;
      for (long long b = std::max(first, 0LL); b <= std::min(last, g.bins - 1LL); ++b) {
        const auto bin = static_cast<unsigned>(b);
        const float f = g.crossing(v, bin, k);
        const float lo_f = std::floor(f);
        float w = 0.0F;
        if (across == lo_f) {
          w = 1.0F - (f - lo_f);
        } else if (across == lo_f + 1.0F) {
          w = f - lo_f;
        } else {
          continue;
        }
        sum += sino.load((static_cast<std::size_t>(v) * g.bins) + bin) * w * g.step(v);
      }
    }
    image.store(p, sum);
  });
}
// [/snippet:kernel]

}  // namespace ex
