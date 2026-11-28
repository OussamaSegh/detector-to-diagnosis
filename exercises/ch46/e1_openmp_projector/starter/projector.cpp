// SPDX-License-Identifier: MIT
// Exercise 46.1, starter: the projector on an OpenMP team. forward() is right; back() puts the
// loop under `parallel for` and gives each thread an image of its own, which is not enough.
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

unsigned this_thread() {
#if defined(_OPENMP)
  return static_cast<unsigned>(omp_get_thread_num());
#else
  return 0;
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

void forward(const Geometry& g, std::span<const double> image, std::span<double> out,
             unsigned threads) {
  require(image.size() == g.pixels() && out.size() == g.lines(), "forward: sizes");
  const auto lines = static_cast<std::ptrdiff_t>(g.lines());
  [[maybe_unused]] const int t = requested(threads);
#pragma omp parallel for schedule(dynamic, 16) num_threads(t) if (t != 1)
  for (std::ptrdiff_t l = 0; l < lines; ++l) {
    double sum = 0.0;
    walk(g, static_cast<std::size_t>(l), [&](std::size_t p, double w) { sum += image[p] * w; });
    out[static_cast<std::size_t>(l)] = sum;
  }
}

void back(const Geometry& g, std::span<const double> sino, std::span<double> image,
          unsigned threads) {
  require(sino.size() == g.lines() && image.size() == g.pixels(), "back: sizes");
  const unsigned chunks = std::max(1U, threads);
  const auto lines = static_cast<std::ptrdiff_t>(g.lines());
  std::vector<std::vector<double>> partial(chunks, std::vector<double>(g.pixels(), 0.0));
  // TODO: schedule(static) chooses the chunks, and the team may be smaller than `chunks`.
#pragma omp parallel for schedule(static) num_threads(static_cast<int>(chunks))
  for (std::ptrdiff_t l = 0; l < lines; ++l) {
    std::vector<double>& mine = partial[this_thread()];
    const double y = sino[static_cast<std::size_t>(l)];
    walk(g, static_cast<std::size_t>(l), [&](std::size_t p, double w) { mine[p] += w * y; });
  }
  std::fill(image.begin(), image.end(), 0.0);
  for (const auto& p : partial) {
    std::transform(image.begin(), image.end(), p.begin(), image.begin(), std::plus<>());
  }
}

unsigned team_size(unsigned threads) {
  (void)threads;
  return 1;  // TODO
}

}  // namespace ex
