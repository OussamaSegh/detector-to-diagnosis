// SPDX-License-Identifier: MIT
#include "minidaq/processing/node_merge.hpp"

#include <algorithm>
#include <array>
#include <limits>
#include <stdexcept>
#include <utility>

#include "minidaq/core/geometry.hpp"

namespace minidaq {

std::string_view to_string(NodeState s) noexcept {
  constexpr std::array<std::string_view, 4> names{"delivering", "silent", "lost", "ended"};
  return names.at(static_cast<std::size_t>(s));
}

NodeMerge::NodeMerge(std::vector<Picoseconds> clock_offsets)
    : NodeMerge{NodeMergeOptions{
          .clock_offsets = std::move(clock_offsets), .node_of_block = {}, .loss_timeout = {}}} {}

NodeMerge::NodeMerge(NodeMergeOptions options)
    // The StreamMerger refuses zero boards with std::invalid_argument, so no nodes is refused too.
    : offsets_{std::move(options.clock_offsets)},
      node_of_block_{std::move(options.node_of_block)},
      loss_timeout_{options.loss_timeout},
      merger_{{.boards = offsets_.size(), .max_skew = Picoseconds{0}}},
      status_(offsets_.size()),
      last_arrival_(offsets_.size()) {}

void NodeMerge::arrived(std::size_t node, std::chrono::nanoseconds t) {
  if (!clock_started_) {
    clock_started_ = true;
    std::fill(last_arrival_.begin(), last_arrival_.end(), t);
  }
  last_arrival_.at(node) = t;
}

// [snippet:push]
void NodeMerge::push(std::size_t node, std::span<const Single> in) {
  const Picoseconds offset = offsets_.at(node);
  NodeStatus& st = status_[node];
  if (st.state == NodeState::lost) {
    st.after_loss += in.size();  // it stays lost until the next run
    return;
  }
  corrected_.clear();
  for (const Single& s : in) {
    const std::size_t block = ScannerGeometry::block_of(s.crystal);
    if (!node_of_block_.empty() &&
        (block >= node_of_block_.size() || node_of_block_[block] != node)) {
      ++st.foreign_singles;  // not this node's crystal: counted and dropped (CR-0047)
      continue;
    }
    Single c = s;
    c.time -= offset;  // the node's clock to true time; a constant keeps the order
    corrected_.push_back(c);
  }
  if (!corrected_.empty()) {
    st.singles += corrected_.size();
    st.delivered = true;
    st.last = std::max(st.last, corrected_.back().time);
  }
  merger_.push(node, corrected_);
}
// [/snippet:push]

void NodeMerge::push(std::size_t node, std::span<const Single> in,
                     std::chrono::nanoseconds arrived_at) {
  if (!in.empty()) {
    arrived(node, arrived_at);
  }
  push(node, in);
}

void NodeMerge::advance(std::size_t node, Picoseconds node_time) {
  NodeStatus& st = status_.at(node);
  if (st.state == NodeState::lost) {
    return;
  }
  const Picoseconds t = node_time - offsets_[node];
  st.last = st.delivered ? std::max(st.last, t) : t;
  st.delivered = true;
  merger_.advance(node, t);
}

void NodeMerge::advance(std::size_t node, Picoseconds node_time,
                        std::chrono::nanoseconds arrived_at) {
  arrived(node, arrived_at);
  advance(node, node_time);
}

void NodeMerge::end(std::size_t node) {
  if (node >= offsets_.size()) {
    throw std::out_of_range("NodeMerge::end: no such node");
  }
  if (status_[node].state != NodeState::lost) {
    status_[node].state = NodeState::ended;
  }
  merger_.advance(node, Picoseconds{std::numeric_limits<std::int64_t>::max()});
}

// [snippet:check]
std::vector<std::size_t> NodeMerge::check(std::chrono::nanoseconds now) {
  std::vector<std::size_t> lost;
  if (loss_timeout_.count() <= 0) {
    return lost;
  }
  if (!clock_started_) {
    arrived(0, now);  // starts every node's clock now
  }
  auto open = [&](std::size_t n) {
    return status_[n].state != NodeState::lost && status_[n].state != NodeState::ended;
  };
  auto quiet = [&](std::size_t n) { return now - last_arrival_[n] >= loss_timeout_; };
  bool another_delivers = false;
  for (std::size_t n = 0; n < status_.size(); ++n) {
    another_delivers = another_delivers || (open(n) && !quiet(n));
  }
  for (std::size_t n = 0; n < status_.size(); ++n) {
    if (!open(n)) {
      continue;
    }
    if (!quiet(n)) {
      status_[n].state = NodeState::delivering;
    } else if (!another_delivers) {
      // Every node is silent: the run is idle. Silence is counted only while another node
      // delivers, so the first node to resume does not make the others lost at once.
      status_[n].state = NodeState::silent;
      last_arrival_[n] = now;
    } else {
      // Silent while another node delivers: lost. It holds nothing back any more.
      status_[n].state = NodeState::lost;
      merger_.advance(n, Picoseconds{std::numeric_limits<std::int64_t>::max()});
      lost.push_back(n);
    }
  }
  return lost;
}
// [/snippet:check]

void NodeMerge::drain(std::vector<Single>& out) { merger_.drain(out); }

void NodeMerge::flush(std::vector<Single>& out) { merger_.flush(out); }

}  // namespace minidaq
