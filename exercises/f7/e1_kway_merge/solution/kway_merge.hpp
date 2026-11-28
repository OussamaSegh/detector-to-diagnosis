// Exercise F7.1, solution: the k-way merge of time-ordered streams, with a binary heap.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <queue>
#include <tuple>
#include <vector>

namespace ex {

struct Single {
  std::int64_t t_ps = 0;
  std::uint16_t channel = 0;
};

// [snippet:merge]
// Merges k streams, each sorted by time, into one sorted stream. Equal times keep the order of
// the streams, then the order within a stream, so the result does not depend on the schedule
// that delivered them. O(n log k) comparisons for n singles: the heap holds one entry per stream.
inline std::vector<Single> merge_streams(const std::vector<std::vector<Single>>& streams) {
  using Head = std::tuple<std::int64_t, std::size_t, std::size_t>;    // time, stream, position
  std::priority_queue<Head, std::vector<Head>, std::greater<>> heap;  // smallest on top
  std::size_t total = 0;
  for (std::size_t s = 0; s < streams.size(); ++s) {
    total += streams[s].size();
    if (!streams[s].empty()) heap.emplace(streams[s].front().t_ps, s, 0);
  }
  std::vector<Single> out;
  out.reserve(total);
  while (!heap.empty()) {
    const auto [t, s, i] = heap.top();
    heap.pop();
    out.push_back(streams[s][i]);
    if (i + 1 < streams[s].size()) heap.emplace(streams[s][i + 1].t_ps, s, i + 1);
  }
  return out;
}
// [/snippet:merge]

}  // namespace ex
