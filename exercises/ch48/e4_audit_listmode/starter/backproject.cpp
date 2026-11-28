// SPDX-License-Identifier: MIT
// The agent's change (AGENT_CHANGE.md): one thread per event, each step added to its pixel with an
// atomic, and the index checked against the image's size.
#include "backproject.hpp"

namespace ex {

simt::Report back_listmode(const Geometry& g, simt::Global<const Event> events,
                           simt::Global<float> image, unsigned threads) {
  return simt::launch(simt::blocks_for(events.size(), threads), threads, [=](simt::Thread& t) {
    const std::size_t k = t.global_idx();
    if (k >= events.size()) {
      return;
    }
    const Walk w = walk(g, events.load(k));
    for (unsigned i = 0; i < w.steps; ++i) {
      const float x = w.x0 + ((static_cast<float>(i) + 0.5F) * w.dx);
      const float y = w.y0 + ((static_cast<float>(i) + 0.5F) * w.dy);
      const long long index = (nearest(g, y) * g.n) + nearest(g, x);
      if (index >= 0 && index < static_cast<long long>(g.pixels())) {  // inside the image
        image.atomic_add(static_cast<std::size_t>(index), weight(w, i));
      }
    }
  });
}

}  // namespace ex
