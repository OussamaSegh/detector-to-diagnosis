// SPDX-License-Identifier: MIT
// MiniDAQ - merging the streams of several readout nodes (CR-0037, roadmap 2.2.0).
//
// Each node sends a time-ordered stream in its own clock, which reads the true
// time plus the node's configured offset. The merge subtracts each node's
// offset and merges the streams with the StreamMerger of Chapter 10, waiting
// for every node: a single is released only when every node has delivered a
// later time (a single or a time marker) or has ended. That hold is the overlap
// at the nodes' boundaries, stated in time: a coincidence whose two singles
// come from two nodes is formed as it would be from one stream.
//
// A single that arrives after its time was released is late: it is counted,
// never dropped silently (SRS-MRG-003). Unlike the boards of Chapter 10 the
// merge has no max_skew: releasing past a slow node could lose its
// coincidences.
//
// The loss of a node (CR-0047, ADR 0050, Chapter 42). A node that stops
// sending would hold the run back forever, so the merge also knows when each
// node last delivered something, in the caller's monotonic clock. check()
// declares a node lost when nothing has arrived from it for the loss timeout
// while another node has delivered within that time; a node that is silent
// while every node is silent is not lost (the run is idle), and its silence
// is counted again from the time another node resumes. A lost node holds
// nothing back any more, its last delivered time is kept, and what it sends
// afterwards is dropped and counted: it stays lost until the next run.
//
// A single whose crystal its node does not read (by the topology's blocks) is
// counted per node as foreign and dropped (CR-0047), so that every single the
// merge releases came from the node the topology names for it (ADR 0049).
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

#include "minidaq/core/single.hpp"
#include "minidaq/processing/stream_merger.hpp"

namespace minidaq {

enum class NodeState : std::uint8_t { delivering, silent, lost, ended };
[[nodiscard]] std::string_view to_string(NodeState s) noexcept;

// [snippet:node-status]
struct NodeStatus {
  NodeState state = NodeState::delivering;
  std::uint64_t singles = 0;          // delivered and kept
  std::uint64_t foreign_singles = 0;  // of a crystal the node does not read: counted, dropped
  std::uint64_t after_loss = 0;       // arrived after the node was declared lost: dropped
  bool delivered = false;             // has delivered a single or a time marker
  Picoseconds last{};                 // the latest time it delivered, in true time
};

struct NodeMergeOptions {
  std::vector<Picoseconds> clock_offsets;    // one per node
  std::vector<std::uint8_t> node_of_block;   // the node of each block; empty: no check
  std::chrono::nanoseconds loss_timeout{0};  // 0: no node is ever declared lost
};
// [/snippet:node-status]

class NodeMerge {
 public:
  // One clock offset per node. Throws std::invalid_argument for no nodes.
  explicit NodeMerge(std::vector<Picoseconds> clock_offsets);
  // The same, with the topology's blocks and the loss timeout (CR-0047).
  explicit NodeMerge(NodeMergeOptions options);

  // A node's singles in its own clock, in time order. With `arrived`, the
  // caller's monotonic time of the delivery, which check() compares.
  void push(std::size_t node, std::span<const Single> in);
  void push(std::size_t node, std::span<const Single> in, std::chrono::nanoseconds arrived);
  // A node's time marker in its own clock: nothing earlier follows from it.
  void advance(std::size_t node, Picoseconds node_time);
  void advance(std::size_t node, Picoseconds node_time, std::chrono::nanoseconds arrived);
  // The node has ended: it holds nothing back any more.
  void end(std::size_t node);
  // Declares lost every node from which nothing has arrived for the loss
  // timeout while another node has delivered within it; returns the nodes this
  // call declared lost. The first call, push or advance with a time starts the
  // clock for every node.
  std::vector<std::size_t> check(std::chrono::nanoseconds now);
  // Appends, in time order and in true time, every single that every node is past.
  void drain(std::vector<Single>& out);
  // End of run: appends everything held.
  void flush(std::vector<Single>& out);

  [[nodiscard]] std::size_t nodes() const noexcept { return offsets_.size(); }
  [[nodiscard]] std::size_t held() const noexcept { return merger_.held(); }
  [[nodiscard]] const MergerStats& stats() const noexcept { return merger_.stats(); }
  [[nodiscard]] const NodeStatus& node(std::size_t n) const { return status_.at(n); }

 private:
  void arrived(std::size_t node, std::chrono::nanoseconds t);

  std::vector<Picoseconds> offsets_;
  std::vector<std::uint8_t> node_of_block_;
  std::chrono::nanoseconds loss_timeout_;
  StreamMerger merger_;
  std::vector<NodeStatus> status_;
  std::vector<std::chrono::nanoseconds> last_arrival_;
  bool clock_started_ = false;
  std::vector<Single> corrected_;  // scratch: one push's singles in true time
};

}  // namespace minidaq
