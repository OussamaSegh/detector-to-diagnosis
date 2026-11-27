// SPDX-License-Identifier: MIT
// Exercise 46.1: the projector on an OpenMP team, with the chunks of recon/src/joseph.cpp.
#include "projector.hpp"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <span>
#include <stdexcept>
#include <vector>

#if defined(_OPENMP)
#include <omp.h>
#endif

namespace ex {
namespace {

void require(bool ok, const char* what) {
  if (!ok) {
    throw std::invalid_argument(what);
  }
}

// Which thread of the team this is, and how many there are: 0 and 1 without OpenMP.
unsigned this_thread() {
#if defined(_OPENMP)
  return static_cast<unsigned>(omp_get_thread_num());
#else
  return 0;
#endif
}

unsigned team() {
#if defined(_OPENMP)
  return static_cast<unsigned>(omp_get_num_threads());
#else
  return 1;
#endif
}

// The number of threads to ask OpenMP for: `threads`, or OpenMP's own choice for 0.
int requested(unsigned threads) {
#if defined(_OPENMP)
  return threads == 0 ? omp_get_max_threads() : static_cast<int>(threads);
#else
  return threads == 0 ? 1 : static_cast<int>(threads);
#endif
}

}  // namespace

// [snippet:forward]
void forward(const Geometry& g, std::span<const double> image, std::span<double> out,
             unsigned threads) {
  require(image.size() == g.pixels() && out.size() == g.lines(), "forward: sizes");
  const auto lines = static_cast<std::ptrdiff_t>(g.lines());
  [[maybe_unused]] const int t = requested(threads);
  // Each line is written by one iteration, so any schedule gives the same bits; dynamic chunks
  // of 16 lines balance views of different cost.
#pragma omp parallel for schedule(dynamic, 16) num_threads(t) if (t != 1)
  for (std::ptrdiff_t l = 0; l < lines; ++l) {
    double sum = 0.0;
    walk(g, static_cast<std::size_t>(l), [&](std::size_t p, double w) { sum += image[p] * w; });
    out[static_cast<std::size_t>(l)] = sum;
  }
}
// [/snippet:forward]

// [snippet:back]
void back(const Geometry& g, std::span<const double> sino, std::span<double> image,
          unsigned threads) {
  require(sino.size() == g.lines() && image.size() == g.pixels(), "back: sizes");
  const unsigned chunks = std::max(1U, threads);
  const std::size_t lines = g.lines();
  std::vector<std::vector<double>> partial(chunks, std::vector<double>(g.pixels(), 0.0));
  // Not `parallel for`: schedule(static) splits the lines as the implementation chooses, so the
  // partial images, and the bits of their sum, would depend on OpenMP. The chunks are ours, and
  // a team smaller than asked for takes several of them per thread.
#pragma omp parallel num_threads(static_cast<int>(chunks)) if (chunks > 1)
  {
    for (unsigned c = this_thread(); c < chunks; c += team()) {
      std::vector<double>& mine = partial[c];
      for (std::size_t l = lines * c / chunks; l < lines * (c + 1) / chunks; ++l) {
        const double y = sino[l];
        walk(g, l, [&](std::size_t p, double w) { mine[p] += w * y; });
      }
    }
  }
  std::fill(image.begin(), image.end(), 0.0);
  for (const auto& p : partial) {  // in chunk order, on one thread
    std::transform(image.begin(), image.end(), p.begin(), image.begin(), std::plus<>());
  }
}
// [/snippet:back]

unsigned team_size([[maybe_unused]] unsigned threads) {
  unsigned size = 1;
#pragma omp parallel num_threads(static_cast<int>(std::max(1U, threads)))
  {
#pragma omp single
    size = team();
  }
  return size;
}

}  // namespace ex
