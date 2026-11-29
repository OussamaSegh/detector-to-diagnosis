#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

#include "pairing.hpp"

namespace {

// Times in ps: neighbors 3 ns, 5 ns, 4 ns, 20 ns and 1 ns apart.
const std::vector<std::int64_t> times{0, 3'000, 8'000, 12'000, 32'000, 33'000};

}  // namespace

TEST(Pairing, TheVirtualForm) {
  EXPECT_EQ(ex::count_pairs(times, ex::FixedWindow{4'000}), 3U);
  EXPECT_EQ(ex::count_pairs(times, ex::FixedWindow{5'000}), 4U);
}

TEST(Pairing, TheTemplateForm) {
  EXPECT_EQ(ex::count_pairs_with(times, ex::FixedWindowFn{4'000}), 3U);
  // Any callable type will do, also a lambda: here a window that refuses zero differences.
  EXPECT_EQ(ex::count_pairs_with(times, [](std::int64_t dt) { return dt > 0 && dt <= 1'000; }), 1U);
}

TEST(Pairing, TheFunctionForm) {
  // constexpr: a lambda uses it without a capture (Clang's -Wunused-lambda-capture).
  constexpr std::int64_t kWidth = 4'000;
  EXPECT_EQ(ex::count_pairs_fn(times, [](std::int64_t dt) { return dt <= kWidth; }), 3U);
}

TEST(Pairing, TheThreeFormsAgreeOnALongRun) {
  std::vector<std::int64_t> t;
  std::int64_t now = 0;
  for (std::int64_t i = 0; i < 10'000; ++i) t.push_back(now += (i * 7919) % 9'000);
  const std::size_t a = ex::count_pairs(t, ex::FixedWindow{4'500});
  EXPECT_GT(a, 0U);
  EXPECT_EQ(ex::count_pairs_with(t, ex::FixedWindowFn{4'500}), a);
  EXPECT_EQ(ex::count_pairs_fn(t, ex::FixedWindowFn{4'500}), a);
}
