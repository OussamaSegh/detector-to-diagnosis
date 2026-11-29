// SPDX-License-Identifier: MIT
#include "minidaq/control/adapters.hpp"

#include <cstdio>
#include <mutex>
#include <string>
#include <vector>

#include "minidaq/control/listmode_sink.hpp"
#include "minidaq/control/node_detector.hpp"
#include "minidaq/control/udp_detector.hpp"
#include "minidaq/core/geometry.hpp"
#if MINIDAQ_WITH_SIMULATOR
#include "minidaq/sim/paced_source.hpp"
#endif

namespace minidaq::control {

NodeMergeOptions merge_options(const config::TopologySettings& t) {
  NodeMergeOptions o;
  o.node_of_block.assign(ScannerGeometry::num_blocks, 0xFF);
  for (std::size_t n = 0; n < t.nodes.size(); ++n) {
    o.clock_offsets.emplace_back(t.nodes[n].clock_offset_ps);
    for (const std::uint32_t b : t.nodes[n].blocks) {
      o.node_of_block.at(b) = static_cast<std::uint8_t>(n);
    }
  }
  o.loss_timeout = std::chrono::milliseconds{t.loss_timeout_ms};
  return o;
}

#if MINIDAQ_WITH_SIMULATOR
namespace {
// Synthetic singles delivered at the configured rate, with due times.
class SimulatedDetector final : public DetectorPort {
 public:
  explicit SimulatedDetector(const config::AcquisitionConfig& c);
  std::size_t read(std::span<std::uint64_t> out) override {
    const std::size_t n = source_(out);
    if (const sim::MultiNodeSource* m = source_.nodes(); m != nullptr && n > 0) {
      std::vector<NodeReport> r(m->merge().nodes());
      for (std::size_t k = 0; k < r.size(); ++k) {
        const NodeStatus& s = m->merge().node(k);
        r[k] =
            NodeReport{std::string{to_string(s.state)}, s.singles, s.foreign_singles, s.after_loss,
                       s.delivered ? std::optional<std::int64_t>{s.last.count()} : std::nullopt};
      }
      const std::lock_guard lock{mu_};
      reports_ = std::move(r);
    }
    return n;
  }
  // CR-0047: the nodes of a multi-node synthetic source, as of the last read.
  [[nodiscard]] std::vector<NodeReport> nodes() const override {
    const std::lock_guard lock{mu_};
    return reports_;
  }
  [[nodiscard]] std::function<std::int64_t(std::uint64_t)> due_times() override {
    return [this](std::uint64_t i) { return source_.due_ns(i); };
  }
  [[nodiscard]] std::string describe() const override { return description_; }

 private:
  sim::PacedSource source_;
  std::string description_;
  mutable std::mutex mu_;
  std::vector<NodeReport> reports_;
};

sim::SyntheticConfig synthetic(const config::SourceSettings& s) {
  sim::SyntheticConfig c;
  c.rate_hz = s.rate_hz;
  c.pair_fraction = s.pair_fraction;
  c.seed = s.seed;
  return c;
}

// The readout nodes of the topology (schema 3.0, CR-0045); one node bypasses the merge.
sim::NodeLayout layout(const config::TopologySettings& t) {
  std::vector<std::uint32_t> node_of_block(ScannerGeometry::num_blocks, 0);
  std::vector<Picoseconds> offsets;
  offsets.reserve(t.nodes.size());
  for (std::size_t n = 0; n < t.nodes.size(); ++n) {
    for (const std::uint32_t b : t.nodes[n].blocks) {
      node_of_block.at(b) = static_cast<std::uint32_t>(n);
    }
    offsets.emplace_back(t.nodes[n].clock_offset_ps);
  }
  return sim::NodeLayout::of_blocks(std::move(node_of_block), std::move(offsets));
}

SimulatedDetector::SimulatedDetector(const config::AcquisitionConfig& c)
    : source_{synthetic(c.source), c.source.rate_hz, layout(c.topology)} {
  const config::SourceSettings& s = c.source;
  char buf[96];
  // snprintf truncates rather than overflows; a negative result is an encoding error.
  const int n = std::snprintf(buf, sizeof buf, "simulated detector, %.3g singles/s, seed %llu", s.rate_hz,
                              static_cast<unsigned long long>(s.seed));
  description_ = n >= 0 ? buf : "simulated detector";
  if (c.topology.nodes.size() > 1) {
    description_ += ", " + std::to_string(c.topology.nodes.size()) + " readout nodes merged";
  }
}
}  // namespace
#endif

std::unique_ptr<DetectorPort> make_default_detector(const config::AcquisitionConfig& c, std::string& error) {
  if (c.source.type == "synthetic") {
#if MINIDAQ_WITH_SIMULATOR
    return std::make_unique<SimulatedDetector>(c);
#else
    error = std::string{"source type \"synthetic\": "} + no_simulator_in_product;
    return nullptr;
#endif
  }
  if (c.source.type == "udp") {
    if (c.topology.nodes.size() > 1) {
      // CR-0047: one receiver per node, merged, with the loss of a node detected.
      std::vector<std::unique_ptr<DetectorPort>> nodes;
      std::vector<std::string> names;
      for (std::size_t n = 0; n < c.topology.nodes.size(); ++n) {
        auto d = UdpDetector::open(config::udp_settings(c, n));
        if (!d) {
          error = "node " + c.topology.nodes[n].name + ": " + d.error();
          return nullptr;
        }
        nodes.push_back(std::move(*d));
        names.push_back(c.topology.nodes[n].name);
      }
      return std::make_unique<MergedNodesDetector>(std::move(nodes), std::move(names),
                                                   merge_options(c.topology));
    }
    auto d = UdpDetector::open(config::udp_settings(c));
    if (!d) {
      error = d.error();
      return nullptr;
    }
    return std::move(*d);
  }
  error = "no adapter for source type \"" + c.source.type + "\"";
  return nullptr;
}

std::unique_ptr<CoincidenceSinkPort> make_default_sink(const config::AcquisitionConfig& c, std::string& error) {
  if (c.output.type == "listmode") {
    return make_listmode_sink(c, error);
  }
  return std::make_unique<CountingSink>();
}

ServiceOptions with_default_adapters(ServiceOptions o,
                                     std::shared_ptr<const signing::SigningKey> run_key) {
  if (!o.detector) {
    o.detector = make_default_detector;
  }
  if (!o.sink && run_key) {
    o.sink = [run_key](const config::AcquisitionConfig& c,
                       std::string& error) -> std::unique_ptr<CoincidenceSinkPort> {
      if (c.output.type == "listmode") {
        return make_listmode_sink(c, error, run_key);
      }
      return make_default_sink(c, error);
    };
  }
  if (!o.sink) {
    o.sink = make_default_sink;
  }
  return o;
}

}  // namespace minidaq::control
