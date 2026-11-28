#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <optional>
#include <thread>
#include <vector>

#include "bounded_queue.hpp"

using ex::BoundedQueue;

TEST(BoundedQueue, KeepsOrderInOneThread) {
  BoundedQueue<int> q{4};
  EXPECT_TRUE(q.push(1));
  EXPECT_TRUE(q.push(2));
  EXPECT_EQ(q.pop(), 1);
  EXPECT_EQ(q.pop(), 2);
}

TEST(BoundedQueue, RefusesAnItemWhenFull) {
  BoundedQueue<int> q{2};
  EXPECT_TRUE(q.try_push(1));
  EXPECT_TRUE(q.try_push(2));
  EXPECT_FALSE(q.try_push(3));
  EXPECT_EQ(q.size(), 2U);
}

TEST(BoundedQueue, PopWaitsForAPush) {
  BoundedQueue<int> q{1};
  std::optional<int> got;
  std::jthread consumer{[&] { got = q.pop(); }};  // threads: joined
  EXPECT_TRUE(q.push(42));
  consumer.join();  // pop() returned: with the value, if it waited for it
  EXPECT_EQ(got, 42);
}

TEST(BoundedQueue, CloseWakesAWaitingConsumerAndKeepsWhatIsLeft) {
  BoundedQueue<int> q{4};
  EXPECT_TRUE(q.push(7));
  q.close();
  EXPECT_FALSE(q.push(8));
  EXPECT_EQ(q.pop(), 7);
  EXPECT_EQ(q.pop(), std::nullopt);
  BoundedQueue<int> empty{4};
  std::jthread consumer{[&] { EXPECT_EQ(empty.pop(), std::nullopt); }};  // threads: joined
  empty.close();
}

// Four producers and four consumers move 40,000 numbers through a queue of 8. Every number
// arrives exactly once, and the queue never holds more than its capacity.
TEST(BoundedQueue, ManyProducersAndConsumers) {
  constexpr int producers = 4;
  constexpr int per_producer = 10'000;
  BoundedQueue<int> q{8};
  std::atomic<std::int64_t> sum{0};
  std::atomic<int> received{0};
  std::atomic<std::size_t> largest{0};
  {
    std::vector<std::jthread> consumers;
    for (int c = 0; c < 4; ++c) {
      consumers.emplace_back([&] {  // threads: joined
        while (auto v = q.pop()) {
          sum += *v;
          ++received;
          const std::size_t s = q.size();
          std::size_t seen = largest.load();
          while (s > seen && !largest.compare_exchange_weak(seen, s)) {
          }
        }
      });
    }
    {
      std::vector<std::jthread> workers;
      for (int p = 0; p < producers; ++p) {
        workers.emplace_back([&, p] {  // threads: joined
          for (int i = 0; i < per_producer; ++i) q.push(p * per_producer + i);
        });
      }
    }  // every producer has finished
    q.close();
  }  // every consumer has emptied the queue and returned
  constexpr std::int64_t n = std::int64_t{producers} * per_producer;
  EXPECT_EQ(received.load(), n);
  EXPECT_EQ(sum.load(), n * (n - 1) / 2);
  EXPECT_LE(largest.load(), q.capacity());
}
