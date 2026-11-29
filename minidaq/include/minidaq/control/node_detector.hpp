// SPDX-License-Identifier: MIT
// MiniDAQ - several readout nodes as one detector (CR-0047, ADR 0050, Chapter 42).
//
// With the UDP source and several nodes in the topology, each node's stream
// arrives on its own address and port and is read by its own UDP receiver
// (Chapter 9's, unchanged). This port reads every node's words, decodes each
// node's times (each stream wraps its 38-bit counter on its own), merges the
// nodes with the node merge, and delivers the merged stream as MDQ-P1 words,
// as the multi-node synthetic source does (ADR 0041): the pipeline does not
// know how many nodes there are.
//
// The merge's loss clock is the steady clock of the reading thread. A node
// declared lost rings the service's fault listener; nodes() reports it, with
// its last delivered time, and the service ends the run (ADR 0050).
#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "minidaq/control/ports.hpp"
#include "minidaq/format/packed_single.hpp"
#include "minidaq/processing/node_merge.hpp"

namespace minidaq::control {

class MergedNodesDetector final : public DetectorPort {
 public:
  using Clock = std::function<std::chrono::nanoseconds()>;
  // One port per node, in the topology's order, each delivering MDQ-P1 words
  // in its node's clock. `clock` is the loss clock; by default the steady clock.
  MergedNodesDetector(std::vector<std::unique_ptr<DetectorPort>> nodes,
                      std::vector<std::string> names, NodeMergeOptions options, Clock clock = {});
  ~MergedNodesDetector() override;
  MergedNodesDetector(const MergedNodesDetector&) = delete;
  MergedNodesDetector& operator=(const MergedNodesDetector&) = delete;
  MergedNodesDetector(MergedNodesDetector&&) = delete;
  MergedNodesDetector& operator=(MergedNodesDetector&&) = delete;

  std::size_t read(std::span<std::uint64_t> out) override;
  // The first fault of a node, named with the node.
  [[nodiscard]] std::optional<std::string> fault() const override;
  bool set_fault_listener(std::function<void()> listener) override;
  [[nodiscard]] std::string describe() const override { return description_; }
  // The nodes' counters, summed by name, so that the integrity verdict sees every node's loss.
  [[nodiscard]] std::vector<DetectorCounter> counters() const override;
  [[nodiscard]] std::vector<NodeReport> nodes() const override;

  [[nodiscard]] DetectorPort& node(std::size_t n) { return *nodes_.at(n); }

 private:
  void publish_reports();

  std::vector<std::unique_ptr<DetectorPort>> nodes_;
  std::vector<std::string> names_;
  NodeMerge merge_;
  Clock clock_;
  FaultBell bell_;
  std::string description_;
  // Reading thread only.
  std::vector<packed::TimeUnwrapper> unwrap_;
  std::vector<std::uint64_t> words_;
  std::vector<Single> singles_;
  std::vector<Single> merged_;  // released by the merge, not yet delivered
  std::size_t next_ = 0;
  // What nodes() reports, copied after each read.
  mutable std::mutex mu_;
  std::vector<NodeReport> reports_;
};

}  // namespace minidaq::control
