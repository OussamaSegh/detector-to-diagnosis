#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <random>
#include <vector>

#include "kway_merge.hpp"

using ex::merge_streams;
using ex::Single;

namespace {

bool same(const std::vector<Single>& a, const std::vector<Single>& b) {
  return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](const Single& x, const Single& y) {
    return x.t_ps == y.t_ps && x.channel == y.channel;
  });
}

// The model: concatenate in stream order and sort stably by time. Stable sorting keeps equal
// times in stream order, then in order within each stream, which is what the merge promises.
std::vector<Single> model(const std::vector<std::vector<Single>>& streams) {
  std::vector<Single> all;
  for (const auto& s : streams) all.insert(all.end(), s.begin(), s.end());
  std::ranges::stable_sort(all, {}, &Single::t_ps);
  return all;
}

}  // namespace

TEST(KWayMerge, MergesThreeStreams) {
  const std::vector<std::vector<Single>> in{
      {{100, 1}, {400, 1}, {700, 1}}, {{200, 2}, {500, 2}}, {{300, 3}, {600, 3}, {800, 3}}};
  const auto out = merge_streams(in);
  ASSERT_EQ(out.size(), 8U);
  for (std::size_t i = 0; i < out.size(); ++i)
    EXPECT_EQ(out[i].t_ps, static_cast<std::int64_t>(100 * (i + 1)));
}

TEST(KWayMerge, KeepsGoingAfterAStreamEnds) {
  const std::vector<std::vector<Single>> in{{{10, 1}}, {}, {{5, 3}, {20, 3}, {30, 3}}};
  EXPECT_TRUE(same(merge_streams(in), {{5, 3}, {10, 1}, {20, 3}, {30, 3}}));
}

TEST(KWayMerge, EqualTimesKeepTheStreamOrder) {
  const std::vector<std::vector<Single>> in{{{50, 1}, {50, 11}}, {{50, 2}}, {{40, 3}, {50, 3}}};
  EXPECT_TRUE(same(merge_streams(in), {{40, 3}, {50, 1}, {50, 11}, {50, 2}, {50, 3}}));
}

TEST(KWayMerge, NoStreamsAndEmptyStreams) {
  EXPECT_TRUE(merge_streams({}).empty());
  EXPECT_TRUE(merge_streams({{}, {}, {}}).empty());
}

// A property test: for 300 random inputs, with seeds that are printed when one fails, the merge
// agrees with the model, including many equal times and streams of very different lengths.
TEST(KWayMerge, AgreesWithTheModelOnRandomStreams) {
  for (std::uint32_t seed = 1; seed <= 300; ++seed) {
    std::mt19937 rng{seed};
    const auto k = std::uniform_int_distribution<std::size_t>{1, 40}(rng);
    std::vector<std::vector<Single>> in(k);
    for (std::size_t s = 0; s < k; ++s) {
      const auto n = std::uniform_int_distribution<std::size_t>{0, 60}(rng);
      std::int64_t t = 0;
      for (std::size_t i = 0; i < n; ++i) {
        t += std::uniform_int_distribution<std::int64_t>{0, 3}(rng);  // 0: an equal time
        in[s].push_back({t, static_cast<std::uint16_t>(s * 100 + i)});
      }
    }
    ASSERT_TRUE(same(merge_streams(in), model(in))) << "seed " << seed;
  }
}
