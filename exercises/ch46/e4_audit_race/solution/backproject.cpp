// SPDX-License-Identifier: MIT
// Exercise 46.4: the backprojection on threads, corrected. Each chunk of lines is backprojected
// into an image that only its thread writes; the images are added on the calling thread, in
// chunk order, so no pixel has two writers and the result's bits depend only on the thread count.
#include "backproject.hpp"

#include <algorithm>
#include <cstddef>
#include <span>
#include <stdexcept>
#include <vector>

namespace ex {

// [snippet:fix]
void backproject(const Geometry& g, std::span<const double> sino, AuditedImage& image,
                 unsigned threads) {
  if (sino.size() != g.lines() || image.size() != g.pixels()) {
    throw std::invalid_argument("backproject: sizes");
  }
  const unsigned chunks = std::max(1U, threads);
  std::vector<std::vector<double>> partial(chunks, std::vector<double>(g.pixels(), 0.0));
  parallel_chunks(g.lines(), chunks, [&](std::size_t first, std::size_t last, unsigned chunk) {
    std::vector<double>& mine = partial[chunk];  // only this thread writes it
    for (std::size_t l = first; l < last; ++l) {
      walk(g, l, [&](std::size_t p, double w) { mine[p] += w * sino[l]; });
    }
  });
  for (std::size_t p = 0; p < image.size(); ++p) {  // on this thread, after the join
    double sum = 0.0;
    for (const auto& part : partial) sum += part[p];
    image.set(p, sum);
  }
}
// [/snippet:fix]

}  // namespace ex
