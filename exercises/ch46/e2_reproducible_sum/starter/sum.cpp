// SPDX-License-Identifier: MIT
// Exercise 46.2, starter: each thread sums its share of the values, and the shares are added.
// Correct to rounding, and quick; but which values a thread adds, and so the rounding, changes
// with the number of threads.
#include "sum.hpp"

#include <algorithm>
#include <cstddef>
#include <span>
#include <thread>
#include <vector>

namespace ex {

double sum(std::span<const double> values, unsigned threads) {
  const unsigned t = std::max(1U, threads == 0 ? std::thread::hardware_concurrency() : threads);
  std::vector<double> partial(t, 0.0);
  {
    std::vector<std::jthread> pool;
    for (unsigned k = 0; k < t; ++k) {
      pool.emplace_back([&, k] {
        const std::size_t first = values.size() * k / t;
        const std::size_t last = values.size() * (k + 1) / t;
        for (std::size_t i = first; i < last; ++i) partial[k] += values[i];
      });
    }
  }
  double total = 0.0;
  for (const double p : partial) total += p;
  return total;  // TODO: the same bits for every number of threads, and accurate
}

}  // namespace ex
