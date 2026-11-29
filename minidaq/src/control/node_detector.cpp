// SPDX-License-Identifier: MIT
#include "minidaq/control/node_detector.hpp"

#include <algorithm>
#include <map>
#include <utility>

#include "minidaq/core/geometry.hpp"

namespace minidaq::control {

namespace {
std::chrono::nanoseconds steady_now() {
  return std::chrono::duration_cast<std::chrono::nanoseconds>(
      std::chrono::steady_clock::now().time_since_epoch());
}
constexpr std::size_t words_per_node_read = 4096;
}  // namespace

MergedNodesDetector::MergedNodesDetector(std::vector<std::unique_ptr<DetectorPort>> nodes,
                                         std::vector<std::string> names, NodeMergeOptions options,
                                         Clock clock)
    : nodes_{std::move(nodes)},
      names_{std::move(names)},
      merge_{std::move(options)},
      clock_{clock ? std::move(clock) : Clock{steady_now}},
      unwrap_(nodes_.size()),
      words_(words_per_node_read),
      reports_(nodes_.size()) {
  description_ = std::to_string(nodes_.size()) + " readout nodes merged:";
  for (std::size_t n = 0; n < nodes_.size(); ++n) {
    description_ += (n == 0 ? " " : "; ") + names_.at(n) + ", " + nodes_[n]->describe();
  }
  publish_reports();
}

MergedNodesDetector::~MergedNodesDetector() {
  for (auto& n : nodes_) {
    n->set_fault_listener({});
  }
}

// [snippet:read]
std::size_t MergedNodesDetector::read(std::span<std::uint64_t> out) {
  const std::chrono::nanoseconds now = clock_();
  if (next_ == merged_.size()) {
    merged_.clear();
    next_ = 0;
    for (std::size_t n = 0; n < nodes_.size(); ++n) {
      const std::size_t k = nodes_[n]->read(words_);
      singles_.clear();
      Picoseconds marker{};
      bool has_marker = false;
      for (std::size_t i = 0; i < k; ++i) {
        const packed::Fields f = packed::unpack(words_[i]);
        const Picoseconds t =
            unwrap_[n].unwrap(f.time_code);  // each node's counter wraps on its own
        if (packed::is_marker(words_[i])) {
          marker = t;  // a promise: nothing earlier follows from this node
          has_marker = true;
          continue;
        }
        singles_.push_back(Single{t, CrystalId{f.crystal}, packed::energy_of(f.energy_code)});
      }
      merge_.push(n, singles_, now);
      if (has_marker) {
        merge_.advance(n, marker, now);
      }
    }
    if (!merge_.check(now).empty()) {
      publish_reports();
      bell_.ring();  // the service ends the run (ADR 0050)
    }
    merge_.drain(merged_);
    publish_reports();
  }
  const std::size_t n = std::min(out.size(), merged_.size() - next_);
  for (std::size_t i = 0; i < n; ++i) {
    out[i] = packed::encode(merged_[next_++]);
  }
  return n;
}
// [/snippet:read]

void MergedNodesDetector::publish_reports() {
  std::vector<NodeReport> r(nodes_.size());
  for (std::size_t n = 0; n < nodes_.size(); ++n) {
    const NodeStatus& s = merge_.node(n);
    r[n].state = std::string{to_string(s.state)};
    r[n].singles = s.singles;
    r[n].foreign_singles = s.foreign_singles;
    r[n].after_loss = s.after_loss;
    if (s.delivered) {
      r[n].last_ps = s.last.count();
    }
  }
  const std::lock_guard lock{mu_};
  reports_ = std::move(r);
}

std::vector<NodeReport> MergedNodesDetector::nodes() const {
  const std::lock_guard lock{mu_};
  return reports_;
}

std::optional<std::string> MergedNodesDetector::fault() const {
  for (std::size_t n = 0; n < nodes_.size(); ++n) {
    if (auto f = nodes_[n]->fault()) {
      return "node " + names_[n] + ": " + *f;
    }
  }
  return std::nullopt;
}

bool MergedNodesDetector::set_fault_listener(std::function<void()> listener) {
  for (auto& n : nodes_) {
    (void)n->set_fault_listener(listener);  // a node that cannot ring is polled through fault()
  }
  bell_.set(std::move(listener));
  return true;
}

std::vector<DetectorCounter> MergedNodesDetector::counters() const {
  std::map<std::string, std::uint64_t> sum;
  std::vector<std::string> order;
  for (const auto& n : nodes_) {
    for (const DetectorCounter& c : n->counters()) {
      if (!sum.contains(c.name)) {
        order.push_back(c.name);
        sum[c.name] = c.value;
      } else if (!c.name.starts_with("host_") && !c.name.starts_with("nic_")) {
        sum[c.name] += c.value;  // the host's and the card's counters are host-wide: once
      }
    }
  }
  std::vector<DetectorCounter> out;
  out.reserve(order.size());
  for (const std::string& name : order) {
    out.push_back({name, sum[name]});
  }
  return out;
}

}  // namespace minidaq::control
