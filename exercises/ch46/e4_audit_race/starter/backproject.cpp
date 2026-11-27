// SPDX-License-Identifier: MIT
// Exercise 46.4, starter: the change an agent proposed (see AGENT_CHANGE.md). Review it.
#include "backproject.hpp"

#include <cstddef>
#include <span>
#include <stdexcept>

namespace ex {

void backproject(const Geometry& g, std::span<const double> sino, AuditedImage& image,
                 unsigned threads) {
  if (sino.size() != g.lines() || image.size() != g.pixels()) {
    throw std::invalid_argument("backproject: sizes");
  }
  for (std::size_t p = 0; p < image.size(); ++p) image.set(p, 0.0);
  // Each thread takes a contiguous range of lines; the walk gives each line's pixels and weights.
  parallel_chunks(g.lines(), threads, [&](std::size_t first, std::size_t last, unsigned) {
    for (std::size_t l = first; l < last; ++l) {
      walk(g, l, [&](std::size_t p, double w) { image.add(p, w * sino[l]); });
    }
  });
}

}  // namespace ex
