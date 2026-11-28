// SPDX-License-Identifier: MIT
// Exercise 48.2, the starter: the classic pixel-driven backprojector. Each pixel's center is
// projected onto each view, and the two nearest bins are interpolated linearly. It is a gather,
// fast and smooth, and it is not the adjoint of Joseph's forward projection: OSEM with this pair
// converges to a different image.
// TODO: give each line exactly the weight its forward walk gives the pixel (ex::Geometry::
// crossing), for the few bins whose line crosses the pixel's step within one pixel.
#include "back.hpp"

#include <cmath>

namespace ex {

simt::Report back(const Geometry& g, simt::Global<const float> sino, simt::Global<float> image,
                  unsigned threads) {
  const std::size_t pixels = g.pixels();
  return simt::launch(simt::blocks_for(pixels, threads), threads, [=](simt::Thread& t) {
    const std::size_t p = t.global_idx();
    if (p >= pixels) {
      return;
    }
    const float x = (static_cast<float>(p % g.n) - g.half()) * g.pixel;
    const float y = (static_cast<float>(p / g.n) - g.half()) * g.pixel;
    const float hb = (static_cast<float>(g.bins) - 1.0F) / 2.0F;
    float sum = 0.0F;
    for (unsigned v = 0; v < g.views; ++v) {
      const float b = (((x * g.c(v)) + (y * g.s_of(v))) / g.ds) + hb;
      const float lo_f = std::floor(b);
      const auto lo = static_cast<long long>(lo_f);
      const float frac = b - lo_f;
      if (lo >= 0 && lo < g.bins) {
        sum += sino.load((v * g.bins) + static_cast<std::size_t>(lo)) * (1.0F - frac) * g.pixel;
      }
      if (lo + 1 >= 0 && lo + 1 < g.bins) {
        sum += sino.load((v * g.bins) + static_cast<std::size_t>(lo + 1)) * frac * g.pixel;
      }
    }
    image.store(p, sum);
  });
}

}  // namespace ex
