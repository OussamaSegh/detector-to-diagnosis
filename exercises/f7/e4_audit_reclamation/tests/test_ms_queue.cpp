#include <gtest/gtest.h>

#include <atomic>
#include <cstdint>
#include <optional>
#include <thread>
#include <vector>

#include "ms_queue.hpp"
#include "node_pool.hpp"

using ex::NodePool;
using ex::Queue;

TEST(Queue, FirstInFirstOut) {
  NodePool pool;
  Queue q{pool};
  EXPECT_FALSE(q.pop().has_value());
  for (std::int64_t i = 1; i <= 5; ++i) q.push(i);
  for (std::int64_t i = 1; i <= 5; ++i) EXPECT_EQ(q.pop(), i);
  EXPECT_FALSE(q.pop().has_value());
}

// The schedule of the review, played on one thread. The outer pop reads the head; before it
// reads the head's successor, "another thread" pops a value, which unlinks that head. The outer
// pop must not read a freed node.
TEST(Queue, APopThatIsOvertakenReadsNoFreedNode) {
  NodePool pool;
  Queue q{pool};
  q.push(1);
  q.push(2);
  std::optional<std::int64_t> inner;
  q.after_head_read = [&] { inner = q.pop(); };
  EXPECT_EQ(q.pop(), 2);
  EXPECT_EQ(inner, 1);
  EXPECT_EQ(pool.reads_after_free(), 0U) << "a pop read a node that another pop had freed";
}

TEST(Queue, RetiredNodesAreFreedInTheEnd) {
  NodePool pool;
  {
    Queue q{pool};
    for (std::int64_t i = 0; i < 1'000; ++i) {
      q.push(i);
      ASSERT_EQ(q.pop(), i);
    }
    EXPECT_LE(pool.live_count(), 64U) << "retired nodes pile up";
  }
  EXPECT_EQ(pool.live_count(), 0U);
  EXPECT_EQ(pool.double_frees(), 0U);
}

// Two producers and two consumers move 100,000 values; each arrives once. Run it under
// ThreadSanitizer too.
TEST(Queue, TwoProducersTwoConsumers) {
  constexpr std::int64_t kEach = 50'000;
  NodePool pool;
  {
    Queue q{pool};
    std::atomic<std::int64_t> received{0};
    std::atomic<std::int64_t> sum{0};
    std::vector<std::thread> threads;
    for (std::int64_t p = 0; p < 2; ++p) {
      threads.emplace_back([&q, p] {  // threads: joined
        for (std::int64_t i = 0; i < kEach; ++i) q.push(p * kEach + i);
      });
    }
    for (int c = 0; c < 2; ++c) {
      threads.emplace_back([&] {  // threads: joined
        while (received.load() < 2 * kEach) {
          if (const auto v = q.pop()) {
            sum.fetch_add(*v);
            received.fetch_add(1);
          }
        }
      });
    }
    for (auto& t : threads) t.join();
    EXPECT_EQ(received.load(), 2 * kEach);
    EXPECT_EQ(sum.load(), (2 * kEach) * (2 * kEach - 1) / 2);
    EXPECT_FALSE(q.pop().has_value());
  }
  EXPECT_EQ(pool.reads_after_free(), 0U);
  EXPECT_EQ(pool.double_frees(), 0U);
  EXPECT_EQ(pool.live_count(), 0U);
}
