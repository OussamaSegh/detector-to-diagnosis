// SPDX-License-Identifier: MIT
// Exercise 48.1, the starter: correct, with one thread per view that walks its 91 lines in turn.
// On a GPU, 60 threads leave the device nearly idle.
// TODO: one thread per line (view * bins + bin), and a grid that covers every line.
#include "forward.hpp"

namespace ex {

simt::Report forward(const Geometry& g, simt::Global<const float> image, simt::Global<float> sino,
                     unsigned threads) {
  return simt::launch(simt::blocks_for(g.views, threads), threads, [=](simt::Thread& t) {
    const std::size_t view = t.global_idx();
    if (view >= g.views) {
      return;
    }
    std::vector<float> local(g.pixels());
    for (std::size_t p = 0; p < local.size(); ++p) {
      local[p] = image.load(p);  // a copy of the whole image per thread
    }
    for (unsigned bin = 0; bin < g.bins; ++bin) {
      sino.store((view * g.bins) + bin,
                 forward_line(g, local.data(), static_cast<unsigned>(view), bin));
    }
  });
}

}  // namespace ex
