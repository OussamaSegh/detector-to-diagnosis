#include <gtest/gtest.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <set>
#include <thread>
#include <vector>

#include "index_stack.hpp"

using ex::IndexStack;

namespace {

// Pops until the stack is empty, or until it has given more than `limit` nodes: a corrupted stack
// can hold a cycle, and the test must fail, not hang.
std::vector<std::uint32_t> drain(IndexStack& s, std::size_t limit = 1'000) {
  std::vector<std::uint32_t> out;
  while (out.size() <= limit) {
    const auto n = s.pop();
    if (!n) break;
    out.push_back(*n);
  }
  return out;
}

}  // namespace

TEST(IndexStack, PopsInReverseOrder) {
  IndexStack s{4};
  for (std::uint32_t i = 0; i < 4; ++i) s.push(i);
  EXPECT_EQ(drain(s), (std::vector<std::uint32_t>{3, 2, 1, 0}));
  EXPECT_FALSE(s.pop().has_value());
}

// The ABA schedule, played on one thread. The outer pop reads head 2 and its successor 1. Before
// its compare-and-swap, "another thread" pops 2, pops 1 and pushes 2 back: the head is 2 again,
// but 1 now belongs to someone else. The outer compare-and-swap must not install 1.
TEST(IndexStack, AnABAScheduleDoesNotCorruptTheStack) {
  IndexStack s{3};
  for (std::uint32_t i = 0; i < 3; ++i) s.push(i);  // top: 2, 1, 0
  std::optional<std::uint32_t> taken;
  s.before_cas = [&] {
    ASSERT_EQ(s.pop(), 2U);
    taken = s.pop();  // 1: now in use by "the other thread"
    s.push(2);
  };
  EXPECT_EQ(s.pop(), 2U);
  EXPECT_EQ(taken, 1U);
  EXPECT_EQ(drain(s), (std::vector<std::uint32_t>{0})) << "node 1 is in use and on the stack";
}

// Four threads take and give back 64 nodes 200,000 times each. Each thread checks that no node
// it holds is handed out twice; at the end every node is on the stack exactly once.
TEST(IndexStack, ManyThreadsNeverShareANode) {
  constexpr std::uint32_t kNodes = 64;
  IndexStack s{kNodes};
  for (std::uint32_t i = 0; i < kNodes; ++i) s.push(i);
  std::vector<std::atomic<int>> owners(kNodes);
  std::atomic<int> doubles{0};
  std::vector<std::thread> threads;
  for (int t = 0; t < 4; ++t) {
    threads.emplace_back([&] {  // threads: joined
      for (int i = 0; i < 200'000; ++i) {
        const auto n = s.pop();
        if (!n) continue;
        if (owners[*n].fetch_add(1) != 0) doubles.fetch_add(1);
        owners[*n].fetch_sub(1);
        s.push(*n);
      }
    });
  }
  for (auto& t : threads) t.join();
  EXPECT_EQ(doubles.load(), 0);
  const auto all = drain(s);
  EXPECT_EQ(all.size(), kNodes);
  EXPECT_EQ(std::set<std::uint32_t>(all.begin(), all.end()).size(), kNodes);
}
