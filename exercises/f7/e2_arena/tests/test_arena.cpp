#include <gtest/gtest.h>

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <new>
#include <vector>

#include "arena.hpp"

// Every call of the global operator new in this test program is counted, so a test can say
// that a stretch of code did not allocate. A sanitizer replaces operator new itself (ASan to
// match each delete with its new, TSan to see the memory), so under a sanitizer the test keeps
// the sanitizer's and does not count.
#if defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_THREAD__)
#define EX_COUNTS_NEW 0
#elif defined(__has_feature)
#if __has_feature(address_sanitizer) || __has_feature(thread_sanitizer)
#define EX_COUNTS_NEW 0
#endif
#endif
#ifndef EX_COUNTS_NEW
#define EX_COUNTS_NEW 1
#endif

namespace {
std::atomic<std::size_t> g_news{0};
}

#if EX_COUNTS_NEW
void* operator new(std::size_t n) {
  g_news.fetch_add(1, std::memory_order_relaxed);
  if (void* p = std::malloc(n == 0 ? 1 : n)) return p;
  throw std::bad_alloc{};
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
#endif

using ex::Arena;
using ex::ArenaResource;
using ex::PairFinder;
using ex::Single;

namespace {

bool aligned(const void* p, std::size_t a) { return reinterpret_cast<std::uintptr_t>(p) % a == 0; }

std::vector<Single> batch(std::size_t n) {
  std::vector<Single> b;
  std::int64_t t = 0;
  for (std::size_t i = 0; i < n; ++i) {
    t += static_cast<std::int64_t>((i * 7919) % 9'000);  // some neighbors within 4 ns, some not
    b.push_back({t, static_cast<std::uint16_t>(i % 512)});
  }
  return b;
}

}  // namespace

TEST(Arena, AlignsEveryAllocation) {
  alignas(64) std::array<std::byte, 256> buf{};
  Arena a{buf};
  EXPECT_NE(a.allocate(1, 1), nullptr);
  const void* p8 = a.allocate(8, 8);
  const void* p64 = a.allocate(3, 64);
  const void* p4 = a.allocate(4, 4);
  ASSERT_NE(p8, nullptr);
  ASSERT_NE(p64, nullptr);
  ASSERT_NE(p4, nullptr);
  EXPECT_TRUE(aligned(p8, 8));
  EXPECT_TRUE(aligned(p64, 64));
  EXPECT_TRUE(aligned(p4, 4));
}

TEST(Arena, ReturnsNullWhenFullAndNeverOverruns) {
  alignas(64) std::array<std::byte, 64> buf{};  // so that the next multiple of 64 is its end
  Arena a{buf};
  EXPECT_NE(a.allocate(40, 8), nullptr);
  EXPECT_EQ(a.allocate(40, 8), nullptr);  // does not fit
  EXPECT_NE(a.allocate(1, 1), nullptr);   // a small one still does
  EXPECT_EQ(a.allocate(1, 64), nullptr);  // the padding to 64 does not fit
  EXPECT_LE(a.used(), a.capacity());
}

TEST(Arena, ResetStartsAgainFromTheBeginning) {
  alignas(16) std::array<std::byte, 64> buf{};
  Arena a{buf};
  const void* first = a.allocate(48, 16);
  EXPECT_EQ(a.allocate(48, 16), nullptr);
  a.reset();
  EXPECT_EQ(a.allocate(48, 16), first);
}

TEST(Arena, AFullResourceThrowsBadAlloc) {
  alignas(16) std::array<std::byte, 64> buf{};
  Arena a{buf};
  ArenaResource mr{a};
  std::pmr::vector<std::int64_t> v{&mr};
  v.reserve(4);
  EXPECT_THROW(v.reserve(100), std::bad_alloc);
}

TEST(PairFinder, GivesTheSameAnswerForEveryBatch) {
  const auto b = batch(10'000);
  PairFinder f{1 << 20};
  const auto first = f.process(b, 4'000);
  EXPECT_NE(first, 0U);
  for (int i = 0; i < 10; ++i) EXPECT_EQ(f.process(b, 4'000), first);
}

TEST(PairFinder, TheBatchLoopDoesNotAllocate) {
  if (!EX_COUNTS_NEW) GTEST_SKIP() << "a sanitizer owns operator new; the count runs without one";
  const auto b = batch(10'000);
  PairFinder f{1 << 20};  // the arena's buffer is allocated here, once
  std::uint64_t sum = 0;
  const std::size_t before = g_news.load();
  for (int i = 0; i < 1'000; ++i) sum += f.process(b, 4'000);
  const std::size_t during = g_news.load() - before;
  EXPECT_EQ(during, 0U) << "operator new called " << during << " times in 1,000 batches";
  EXPECT_NE(sum, 0U);
}
