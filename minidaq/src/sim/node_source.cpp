// SPDX-License-Identifier: MIT
#include "minidaq/sim/node_source.hpp"

#include <algorithm>

#include "minidaq/format/packed_single.hpp"

namespace minidaq::sim {

namespace {
NodeMergeOptions merge_options(const NodeLayout& layout, const MultiNodeFaults& faults) {
  NodeMergeOptions o;
  o.clock_offsets = layout.clock_offset;
  o.node_of_block.reserve(layout.node_of_block.size());
  for (const std::uint32_t n : layout.node_of_block) {
    o.node_of_block.push_back(static_cast<std::uint8_t>(n));
  }
  o.loss_timeout = faults.loss_timeout;
  return o;
}
}  // namespace

MultiNodeSource::MultiNodeSource(SyntheticConfig cfg, NodeLayout layout, MultiNodeFaults faults)
    : gen_{cfg},
      splitter_{std::move(layout)},
      faults_{faults},
      merge_{merge_options(splitter_.layout(), faults_)} {}

// [snippet:refill]
void MultiNodeSource::refill(std::size_t wanted) {
  if (next_ > 0) {
    merged_.erase(merged_.begin(), merged_.begin() + static_cast<std::ptrdiff_t>(next_));
    next_ = 0;
  }
  while (merged_.size() < wanted) {
    // One step of the scanner: new singles, divided among the nodes in their clocks.
    fresh_.resize(std::max<std::size_t>(wanted - merged_.size(), 256));
    gen_.generate(std::span<Single>{fresh_});
    for (auto& v : per_node_) {
      v.clear();
    }
    splitter_.split(fresh_, per_node_);
    // Each node sends its singles, then its time marker: the generator's time
    // only grows, so no node will send anything earlier than the last single.
    const Picoseconds now = fresh_.back().time;
    const auto arrived =
        std::chrono::nanoseconds{now.count() / 1'000};  // the loss clock: true time
    for (std::size_t n = 0; n < per_node_.size(); ++n) {
      if (faults_.stop && faults_.stop->node == n) {
        // An injected failure: nothing of this node after its stop time arrives.
        const Picoseconds stop_in_node_clock = splitter_.node_time(n, faults_.stop->at);
        std::erase_if(per_node_[n], [&](const Single& s) { return s.time > stop_in_node_clock; });
        if (now > faults_.stop->at) {
          merge_.push(n, per_node_[n], arrived);
          continue;
        }
      }
      merge_.push(n, per_node_[n], arrived);
      merge_.advance(n, splitter_.node_time(n, now), arrived);
    }
    (void)merge_.check(arrived);
    merge_.drain(merged_);
  }
}
// [/snippet:refill]

void MultiNodeSource::generate(std::span<Single> out) {
  refill(out.size());
  std::copy_n(merged_.begin() + static_cast<std::ptrdiff_t>(next_), out.size(), out.begin());
  next_ += out.size();
}

std::size_t MultiNodeSource::generate(std::span<std::uint64_t> out) {
  refill(out.size());
  for (auto& w : out) {
    w = packed::encode(merged_[next_++]);
  }
  return out.size();
}

}  // namespace minidaq::sim
