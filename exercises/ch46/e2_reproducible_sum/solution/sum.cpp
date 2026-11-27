// SPDX-License-Identifier: MIT
// Exercise 46.2: a reproducible parallel sum. The order of the additions is fixed by the data
// (blocks of kBlock values, summed in block order), not by the threads; each block and the
// blocks' sums are added with Neumaier's compensated summation.
#include "sum.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <span>
#include <thread>
#include <vector>

namespace ex {
namespace {

// [snippet:neumaier]
// Neumaier's variant of Kahan summation: c collects the low-order bits each addition loses,
// whichever of the two terms is larger.
struct Compensated {
  double s = 0.0;
  double c = 0.0;
  void add(double x) {
    const double t = s + x;
    c += std::abs(s) >= std::abs(x) ? (s - t) + x : (x - t) + s;
    s = t;
  }
  double value() const { return s + c; }
};
// [/snippet:neumaier]

}  // namespace

// [snippet:sum]
double sum(std::span<const double> values, unsigned threads) {
  const std::size_t blocks = (values.size() + kBlock - 1) / kBlock;
  std::vector<Compensated> partial(blocks);  // one per block, not per thread
  const unsigned hw = std::max(1U, std::thread::hardware_concurrency());
  const auto t = static_cast<unsigned>(
      std::clamp<std::size_t>(threads == 0 ? hw : threads, 1, std::max<std::size_t>(blocks, 1)));
  {
    std::vector<std::jthread> pool;
    for (unsigned k = 0; k < t; ++k) {
      pool.emplace_back([&, k] {
        for (std::size_t b = k; b < blocks; b += t) {  // any assignment of blocks would do
          const auto block =
              values.subspan(b * kBlock, std::min(kBlock, values.size() - b * kBlock));
          for (const double x : block) partial[b].add(x);
        }
      });
    }
  }  // joined
  Compensated total;
  for (const Compensated& p : partial) {  // in block order
    total.add(p.s);
    total.add(p.c);
  }
  return total.value();
}
// [/snippet:sum]

}  // namespace ex
