// SPDX-License-Identifier: MIT
#include "link_monitor.hpp"

namespace ex92 {

// [snippet:monitor]
void LinkMonitor::on_packet(std::uint16_t seq) {
  ++counts_.received;
  if (!started_) {
    started_ = true;
    highest_ = seq;
    first_ = seq;
    seen_.set(seq % std::size_t{window});
    return;
  }
  // Signed distance modulo 2^16: correct across the wrap from 65535 to 0.
  const auto ahead = static_cast<std::int16_t>(static_cast<std::uint16_t>(seq - highest_));
  if (ahead > 0) {
    // New highest. Everything skipped is missing for now; forget the slots
    // that slide out of the window.
    if (ahead >= window) {
      seen_.reset();  // a huge gap: nothing in the window is known any more
    } else {
      for (std::uint16_t s = static_cast<std::uint16_t>(highest_ + 1); s != seq; ++s) {
        seen_.reset(s % std::size_t{window});
      }
    }
    counts_.lost += static_cast<std::uint64_t>(ahead - 1);
    highest_ = seq;
    seen_.set(seq % std::size_t{window});
    near_start_ = near_start_ && static_cast<std::uint16_t>(highest_ - first_) < window;
  } else if (ahead == 0 || -ahead >= window) {
    ++counts_.duplicates;  // the latest one again, or too old to tell
  } else if (seen_.test(seq % std::size_t{window})) {
    ++counts_.duplicates;
  } else {
    seen_.set(seq % std::size_t{window});
    ++counts_.reordered;
    const auto from_first = static_cast<std::int16_t>(static_cast<std::uint16_t>(seq - first_));
    if (near_start_ && from_first < 0) {
      // Older than the first packet seen: the stream started reordered. No loss was counted
      // for it; the numbers between it and the old start are missing for now.
      counts_.lost += static_cast<std::uint64_t>(-from_first - 1);
      first_ = seq;
    } else {
      --counts_.lost;  // a gap is filled: it was late, not lost
    }
  }
}
// [/snippet:monitor]

}  // namespace ex92
