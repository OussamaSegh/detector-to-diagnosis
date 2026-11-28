// SPDX-License-Identifier: MIT
// Exercise 46.4: the project's threads, and an image that records who writes into it. Given,
// not to change.
//
// AuditedImage does in a few lines what ThreadSanitizer does for a whole program, for one array:
// it remembers which thread wrote each pixel, and counts the pixels that two threads wrote. Two
// threads that add into one pixel without an order between them are a data race in C++, and can
// lose one of the two additions. Here the values are atomics, read and written separately, as
// `image[p] += v` reads and writes a double: the lost addition can happen, the undefined
// behavior cannot.
#pragma once

#include <atomic>
#include <cstddef>
#include <limits>
#include <thread>
#include <vector>

namespace ex {

// 0 on the thread that calls parallel_chunks; 1 to T on its T workers.
inline thread_local unsigned tl_thread_id = 0;
inline unsigned thread_id() { return tl_thread_id; }

// Runs body(first, last, chunk) on `threads` std::jthreads (at least one), chunk t on worker t + 1
// over [count t / threads, count (t + 1) / threads), and returns when all have finished.
template <typename Body>
void parallel_chunks(std::size_t count, unsigned threads, const Body& body) {
  const unsigned t_count = threads == 0 ? 1 : threads;
  std::vector<std::jthread> pool;
  pool.reserve(t_count);
  for (unsigned t = 0; t < t_count; ++t) {
    // threads: joined (the jthreads, when pool goes out of scope)
    pool.emplace_back([&body, count, t, t_count] {
      tl_thread_id = t + 1;
      body(count * t / t_count, count * (t + 1) / t_count, t);
    });
  }
}

class AuditedImage {
 public:
  explicit AuditedImage(std::size_t pixels) : value_(pixels), writer_(pixels) {
    for (auto& w : writer_) w.store(kNone, std::memory_order_relaxed);
  }
  std::size_t size() const { return value_.size(); }
  double operator[](std::size_t p) const { return value_.at(p).load(std::memory_order_relaxed); }
  std::vector<double> values() const {
    std::vector<double> out(size());
    for (std::size_t p = 0; p < size(); ++p) out[p] = (*this)[p];
    return out;
  }

  // value[p] += v, as `image[p] += v` does it: a load, then a store.
  void add(std::size_t p, double v) {
    note(p);
    auto& x = value_.at(p);
    x.store(x.load(std::memory_order_relaxed) + v, std::memory_order_relaxed);
  }
  void set(std::size_t p, double v) {
    note(p);
    value_.at(p).store(v, std::memory_order_relaxed);
  }

  // The pixels written by more than one thread since the image was made.
  std::size_t shared_writes() const {
    std::size_t count = 0;
    for (const auto& w : writer_) {
      if (w.load(std::memory_order_relaxed) == kMany) ++count;
    }
    return count;
  }

 private:
  static constexpr unsigned kNone = std::numeric_limits<unsigned>::max();
  static constexpr unsigned kMany = kNone - 1;
  void note(std::size_t p) {
    const unsigned me = thread_id();
    auto& w = writer_.at(p);
    unsigned seen = kNone;
    if (w.compare_exchange_strong(seen, me, std::memory_order_relaxed) || seen == me ||
        seen == kMany) {
      return;
    }
    w.store(kMany, std::memory_order_relaxed);
  }
  std::vector<std::atomic<double>> value_;
  std::vector<std::atomic<unsigned>> writer_;
};

}  // namespace ex
