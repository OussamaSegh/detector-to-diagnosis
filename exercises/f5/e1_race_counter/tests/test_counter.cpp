#include <gtest/gtest.h>

#include <cstdint>
#include <thread>
#include <vector>

#include "counter.hpp"

namespace {

// Four threads add `per_thread` hits each to one counter.
template <class Counter>
std::int64_t count_with_threads(int threads, int per_thread) {
  Counter c;
  std::vector<std::jthread> pool;
  for (int t = 0; t < threads; ++t) {
    pool.emplace_back([&c, per_thread] {  // threads: joined
      for (int i = 0; i < per_thread; ++i) c.add();
    });
  }
  pool.clear();  // joins every thread: the count is complete
  return c.value();
}

}  // namespace

TEST(Counter, OneThreadCountsEverything) {
  EXPECT_EQ(count_with_threads<ex::LockedCounter>(1, 1000), 1000);
  EXPECT_EQ(count_with_threads<ex::AtomicCounter>(1, 1000), 1000);
}

TEST(Counter, TheLockedCounterLosesNothing) {
  EXPECT_EQ(count_with_threads<ex::LockedCounter>(4, 20'000), 80'000);
}

TEST(Counter, TheAtomicCounterLosesNothing) {
  EXPECT_EQ(count_with_threads<ex::AtomicCounter>(4, 20'000), 80'000);
}
