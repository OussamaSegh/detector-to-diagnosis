// SPDX-License-Identifier: MIT
#include <gtest/gtest.h>

#include <atomic>
#include <cstdint>
#include <memory>
#include <thread>
#include <type_traits>
#include <vector>

#include "minidaq/pipeline/mpmc_queue.hpp"

using minidaq::MpmcQueue;

TEST(MpmcQueue, SingleThreadFifo) {
  MpmcQueue<int> q{4};
  EXPECT_EQ(q.capacity(), 4U);
  for (int i = 0; i < 4; ++i) {
    EXPECT_TRUE(q.try_push(i));
  }
  EXPECT_FALSE(q.try_push(4));
  for (int i = 0; i < 4; ++i) {
    EXPECT_EQ(q.try_pop(), i);
  }
  EXPECT_FALSE(q.try_pop().has_value());
}

TEST(MpmcQueue, MoveOnlyItemsAreMovedInAndOutOnce) {
  // REQ: SRS-PIPE-003
  // A push move-assigns into its cell and a pop move-constructs out of it; the queue requires
  // both to be noexcept (static_assert in mpmc_queue.hpp), as a unique_ptr's are.
  static_assert(std::is_nothrow_move_assignable_v<std::unique_ptr<int>>);
  MpmcQueue<std::unique_ptr<int>> q{2};
  for (int round = 0; round < 3; ++round) {  // each cell is assigned again after a pop
    ASSERT_TRUE(q.try_push(std::make_unique<int>(2 * round)));
    ASSERT_TRUE(q.try_push(std::make_unique<int>(2 * round + 1)));
    EXPECT_FALSE(q.try_push(std::make_unique<int>(-1)));
    for (int i = 0; i < 2; ++i) {
      auto p = q.try_pop();
      ASSERT_TRUE(p.has_value() && *p != nullptr);
      EXPECT_EQ(**p, 2 * round + i);
    }
  }
  EXPECT_FALSE(q.try_pop().has_value());
}

TEST(MpmcQueueStress, FourProducersTwoConsumersExactlyOnce) {
  // REQ: SRS-PIPE-003
  constexpr int producers = 4;
  constexpr int consumers = 2;
  constexpr std::uint32_t per_producer = 200'000;
  MpmcQueue<std::uint64_t> q{1024};
  std::vector<std::atomic<std::uint8_t>> seen(producers * std::size_t{per_producer});
  std::atomic<std::uint64_t> consumed{0};
  {
    std::vector<std::jthread> threads;
    for (int p = 0; p < producers; ++p) {
      // threads: joined
      threads.emplace_back([&, p] {
        for (std::uint32_t i = 0; i < per_producer;) {
          // Value encodes producer and index, so every item is unique.
          if (q.try_push(static_cast<std::uint64_t>(p) * per_producer + i)) {
            ++i;
          }
        }
      });
    }
    for (int c = 0; c < consumers; ++c) {
      // threads: joined
      threads.emplace_back([&] {
        while (consumed.load(std::memory_order_relaxed) < producers * std::uint64_t{per_producer}) {
          if (auto v = q.try_pop()) {
            seen[*v].fetch_add(1, std::memory_order_relaxed);
            consumed.fetch_add(1, std::memory_order_relaxed);
          }
        }
      });
    }
  }
  for (std::size_t i = 0; i < seen.size(); ++i) {
    ASSERT_EQ(seen[i].load(), 1U) << "item " << i << " not delivered exactly once";
  }
}

TEST(MpmcQueueStress, PerProducerOrderIsPreserved) {
  // With one consumer, items from any single producer arrive in order.
  constexpr int producers = 3;
  constexpr std::uint32_t per_producer = 100'000;
  MpmcQueue<std::uint64_t> q{256};
  std::vector<std::jthread> threads;
  for (int p = 0; p < producers; ++p) {
    // threads: joined
    threads.emplace_back([&, p] {
      for (std::uint32_t i = 0; i < per_producer;) {
        if (q.try_push((static_cast<std::uint64_t>(p) << 32) | i)) {
          ++i;
        }
      }
    });
  }
  std::vector<std::int64_t> last(producers, -1);
  for (std::uint64_t got = 0; got < producers * std::uint64_t{per_producer};) {
    if (auto v = q.try_pop()) {
      const auto p = static_cast<std::size_t>(*v >> 32);
      const auto i = static_cast<std::int64_t>(*v & 0xFFFF'FFFFU);
      ASSERT_GT(i, last[p]);
      last[p] = i;
      ++got;
    }
  }
}
