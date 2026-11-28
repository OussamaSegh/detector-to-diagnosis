// SPDX-License-Identifier: MIT
// Exercise 48.4, the corrected kernel: the row and the column are each checked, so that a step
// past the image's edge is dropped instead of landing in the next row; and the additions are made
// in 64-bit fixed point, whose integer atomics give the same sum in any order, so the image has
// the same bits in every run. A second kernel converts it to float.
#include "backproject.hpp"

#include <cmath>
#include <cstdint>
#include <vector>

namespace ex {

namespace {
constexpr double kScale = 4294967296.0;  // 2^32: a resolution of 2.3e-10 per addition

void merge(simt::Report& into, const simt::Report& from) {
  for (auto v : {&simt::Report::memory_errors, &simt::Report::races, &simt::Report::sync_errors,
                 &simt::Report::exceptions}) {
    (into.*v).insert((into.*v).end(), (from.*v).begin(), (from.*v).end());
  }
}
}  // namespace

// [snippet:fix]
simt::Report back_listmode(const Geometry& g, simt::Global<const Event> events,
                           simt::Global<float> image, unsigned threads) {
  std::vector<std::int64_t> fixed(image.size(), 0);  // on a GPU: a device buffer, zeroed
  simt::Global<std::int64_t> acc(fixed, "fixed-point image");
  const auto n = static_cast<long long>(g.n);
  const std::size_t count = events.size();
  auto report = simt::launch(
      count == 0 ? 1 : simt::blocks_for(count, threads), threads, [=](simt::Thread& t) {
        const std::size_t k = t.global_idx();
        if (k >= count) {
          return;
        }
        const Walk w = walk(g, events.load(k));
        for (unsigned i = 0; i < w.steps; ++i) {
          const long long col = nearest(g, w.x0 + ((static_cast<float>(i) + 0.5F) * w.dx));
          const long long row = nearest(g, w.y0 + ((static_cast<float>(i) + 0.5F) * w.dy));
          if (col >= 0 && col < n && row >= 0 && row < n) {  // each coordinate, not their sum
            acc.atomic_add(static_cast<std::size_t>((row * n) + col),
                           std::llround(static_cast<double>(weight(w, i)) * kScale));
          }
        }
      });
  const std::size_t pixels = image.size();
  merge(report, simt::launch(simt::blocks_for(pixels, threads), threads, [=](simt::Thread& t) {
          const std::size_t p = t.global_idx();
          if (p < pixels) {
            image.store(
                p, image.load(p) + static_cast<float>(static_cast<double>(acc.load(p)) / kScale));
          }
        }));
  return report;
}
// [/snippet:fix]

}  // namespace ex
