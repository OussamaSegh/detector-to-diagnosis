// Exercise F7.1, starter: the k-way merge of time-ordered streams.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace ex {

struct Single {
  std::int64_t t_ps = 0;
  std::uint16_t channel = 0;
};

// Merges k streams, each sorted by time, into one sorted stream. Equal times keep the order of
// the streams, then the order within a stream.
//
// TODO: this scans every stream's front for each single, O(n k), and it stops as soon as one
// stream runs out. Rewrite it with a heap that holds one entry per stream.
inline std::vector<Single> merge_streams(const std::vector<std::vector<Single>>& streams) {
  std::vector<std::size_t> pos(streams.size(), 0);
  std::vector<Single> out;
  for (;;) {
    std::size_t best = streams.size();
    for (std::size_t s = 0; s < streams.size(); ++s) {
      if (pos[s] == streams[s].size()) return out;  // one stream is done: so are we?
      if (best == streams.size() || streams[s][pos[s]].t_ps < streams[best][pos[best]].t_ps)
        best = s;
    }
    if (best == streams.size()) return out;
    out.push_back(streams[best][pos[best]++]);
  }
}

}  // namespace ex
