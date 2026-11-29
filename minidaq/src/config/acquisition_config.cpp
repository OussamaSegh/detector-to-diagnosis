// SPDX-License-Identifier: MIT
#include "minidaq/config/acquisition_config.hpp"

#include <algorithm>
#include <bit>
#include <charconv>
#include <cmath>
#include <initializer_list>
#include <limits>
#include <optional>
#include <regex>
#include <set>

#include <nlohmann/json.hpp>

#include "minidaq/core/geometry.hpp"
#include "object_reader.hpp"

namespace minidaq::config {
namespace {

using nlohmann::json;

using detail::ObjectReader;
using detail::parse_version;

constexpr double max_rate_hz = 1e9;
constexpr std::uint32_t num_blocks = ScannerGeometry::num_blocks;

// A node's name, matched whole (coding standard 3.6): it appears in file names, the audit trail
// and the run record, so it is kept to characters that need no quoting anywhere.
bool valid_node_name(const std::string& name) {
  static const std::regex pattern{"[a-z0-9-]{1,32}"};
  return std::regex_match(name, pattern);
}

// [snippet:read_blocks]
// /topology/nodes/N/blocks: block numbers, or [first, last] ranges with both ends included,
// in any order; returned ascending. A block that is out of range or listed twice in the node
// is reported here; one listed by two nodes, or by none, by read_topology.
std::vector<std::uint32_t> read_blocks(const json& v, const std::string& at, ConfigErrors& errors) {
  std::vector<std::uint32_t> out;
  if (!v.is_array() || v.empty()) {
    errors.push_back({at, "must be a non-empty array of block numbers or [first, last] ranges"});
    return out;
  }
  auto block = [&](const json& b, const std::string& bat) -> std::optional<std::uint32_t> {
    if (!b.is_number_integer() || b.get<std::int64_t>() < 0 ||
        b.get<std::int64_t>() >= std::int64_t{num_blocks}) {
      errors.push_back({bat, "must be a block number from 0 to " + std::to_string(num_blocks - 1)});
      return std::nullopt;
    }
    return static_cast<std::uint32_t>(b.get<std::int64_t>());
  };
  for (std::size_t i = 0; i < v.size(); ++i) {
    const std::string iat = at + "/" + std::to_string(i);
    const json& item = v[i];
    if (item.is_array()) {
      if (item.size() != 2) {
        errors.push_back({iat, "a range is [first, last]"});
        continue;
      }
      const auto first = block(item[0], iat + "/0");
      const auto last = block(item[1], iat + "/1");
      if (first && last && *first > *last) {
        errors.push_back({iat, "a range's first block must not be after its last"});
      } else if (first && last) {
        for (std::uint32_t b = *first; b <= *last; ++b) {
          out.push_back(b);
        }
      }
    } else if (const auto b = block(item, iat)) {
      out.push_back(*b);
    }
  }
  std::ranges::sort(out);
  if (const auto dup = std::ranges::adjacent_find(out); dup != out.end()) {
    errors.push_back({at, "lists block " + std::to_string(*dup) + " twice"});
  }
  const auto [first, last] = std::ranges::unique(out);
  out.erase(first, last);
  return out;
}
// [/snippet:read_blocks]

// [snippet:read_topology]
// /topology (schema 3.0, CR-0045): the readout nodes, each with its blocks, its clock offset and,
// for the UDP source, its endpoint; together they read every block exactly once.
void read_topology(const json& t, const std::string& at, AcquisitionConfig& c,
                   ConfigErrors& errors) {
  ObjectReader r{t, at, errors};
  r.get("loss_timeout_ms", c.topology.loss_timeout_ms, std::int64_t{20}, std::int64_t{10'000});
  c.topology.nodes.clear();
  const json* nodes = r.object("nodes");
  const std::string nat = r.child("nodes");
  if (nodes == nullptr) {
    errors.push_back({nat, "is required: the readout nodes and the blocks each one reads"});
  } else if (!nodes->is_array() || nodes->empty() || nodes->size() > max_readout_nodes) {
    errors.push_back(
        {nat, "must be an array of 1 to " + std::to_string(max_readout_nodes) + " nodes"});
  } else {
    const bool udp_source = c.source.type == "udp";
    for (std::size_t i = 0; i < nodes->size(); ++i) {
      const std::string iat = nat + "/" + std::to_string(i);
      ObjectReader nr{(*nodes)[i], iat, errors};
      ReadoutNode n;
      n.name.clear();
      nr.get("name", n.name);
      if (!valid_node_name(n.name)) {
        errors.push_back({iat + "/name", "is required: 1 to 32 characters of a-z, 0-9 and '-'"});
      }
      if (const json* b = nr.object("blocks")) {
        n.blocks = read_blocks(*b, nr.child("blocks"), errors);
      } else if ((*nodes)[i].is_object()) {
        errors.push_back({iat + "/blocks", "is required"});
      }
      nr.get("clock_offset_ps", n.clock_offset_ps, -max_node_clock_offset_ps,
             max_node_clock_offset_ps);
      if (const json* u = nr.object("udp")) {
        if (!udp_source) {
          errors.push_back({nr.child("udp"), "is supported only for source type \"udp\""});
        }
        ObjectReader ur{*u, nr.child("udp"), errors};
        ur.get("address", n.address);
        // Read as 64 bits and narrow after the range check, as before.
        std::uint64_t port = n.port;
        ur.get("port", port, std::uint64_t{0}, std::uint64_t{65535});
        n.port = static_cast<std::uint16_t>(port);
        ur.finish();
      }
      nr.finish();
      c.topology.nodes.push_back(std::move(n));
    }
    // Rules across nodes, each reported at the value a user would change.
    std::vector<int> reader(num_blocks, -1);
    for (std::size_t i = 0; i < c.topology.nodes.size(); ++i) {
      const ReadoutNode& n = c.topology.nodes[i];
      for (std::size_t j = 0; j < i; ++j) {
        const ReadoutNode& m = c.topology.nodes[j];
        if (!n.name.empty() && n.name == m.name) {
          errors.push_back({nat + "/" + std::to_string(i) + "/name",
                            "\"" + n.name + "\" names node " + std::to_string(j) + " too"});
        }
        if (udp_source && n.port != 0 && n.address == m.address && n.port == m.port) {
          errors.push_back(
              {nat + "/" + std::to_string(i) + "/udp",
               "node " + std::to_string(j) + " receives on the same address and port"});
        }
      }
      for (const std::uint32_t b : n.blocks) {
        if (reader[b] >= 0) {
          errors.push_back({nat + "/" + std::to_string(i) + "/blocks",
                            "block " + std::to_string(b) + " is read by node " +
                                std::to_string(reader[b]) + " too"});
        } else {
          reader[b] = static_cast<int>(i);
        }
      }
    }
    // Only when every node's blocks were readable, so that one error is not reported twice.
    const bool blocks_read = std::ranges::all_of(
        c.topology.nodes, [](const ReadoutNode& n) { return !n.blocks.empty(); });
    if (blocks_read) {
      for (std::uint32_t b = 0; b < num_blocks; ++b) {
        if (reader[b] < 0) {
          errors.push_back({nat, "block " + std::to_string(b) + " is read by no node"});
        }
      }
    }
  }
  r.finish();
}
// [/snippet:read_topology]

// The blocks as the shortest list of numbers and [first, last] ranges.
json blocks_json(const std::vector<std::uint32_t>& blocks) {
  json out = json::array();
  for (std::size_t i = 0; i < blocks.size();) {
    std::size_t j = i;
    while (j + 1 < blocks.size() && blocks[j + 1] == blocks[j] + 1) {
      ++j;
    }
    if (j == i) {
      out.push_back(blocks[i]);
    } else {
      out.push_back(json::array({blocks[i], blocks[j]}));
    }
    i = j + 1;
  }
  return out;
}

}  // namespace

Expected<AcquisitionConfig, ConfigErrors> config_from_json(const json& doc) {
  ConfigErrors errors;
  AcquisitionConfig c;
  ObjectReader top{doc, "", errors};

  // [snippet:version]
  std::string version;
  top.get("schema_version", version);
  if (doc.is_object() && !doc.contains("schema_version")) {
    errors.push_back({"/schema_version", "is required"});
  } else if (doc.is_object() && doc["schema_version"].is_string()) {  // "" too (MDQ-PR-042)
    if (!parse_version(version, c.schema_major, c.schema_minor)) {
      errors.push_back({"/schema_version", "must look like \"3.0\""});
    } else if (c.schema_major != supported_major) {
      errors.push_back({"/schema_version",
                        "major version " + std::to_string(c.schema_major) +
                            " is not supported (this program reads " +
                            std::to_string(supported_major) +
                            ".x): " + (c.schema_major == 1 ? migration_hint_1x : migration_hint)});
    } else if (c.schema_minor > supported_minor) {
      errors.push_back({"/schema_version", "written for a newer MiniDAQ (" + version + " > " +
                                                std::to_string(supported_major) + "." +
                                                std::to_string(supported_minor) + ")"});
    }
  }
  // [/snippet:version]
  top.get("description", c.description);
  top.get("rt_profile_file", c.rt_profile_file);

  if (doc.is_object() && !doc.contains("source")) {
    errors.push_back({"/source", "is required: a configuration says where its data comes from"});
  }
  if (const json* src = top.object("source")) {
    ObjectReader r{*src, top.child("source"), errors};
    if (!src->contains("type")) {
      errors.push_back({"/source/type", R"(is required ("synthetic" or "udp"))"});
    }
    r.get("type", c.source.type, {"synthetic", "udp"});
    r.get("stop_after_s", c.source.stop_after_s, 0.0, 7.0 * 24 * 3600);
    r.get("rate_hz", c.source.rate_hz, 1.0, max_rate_hz);
    r.get("pair_fraction", c.source.pair_fraction, 0.0, 1.0);
    r.get("seed", c.source.seed, std::uint64_t{0}, std::numeric_limits<std::uint64_t>::max());
    if (const json* u = r.object("udp")) {
      ObjectReader ur{*u, r.child("udp"), errors};
      auto& udp = c.source.udp;
      ur.get("receive_buffer_bytes", udp.receive_buffer_bytes, std::size_t{1} << 16, std::size_t{1} << 30);
      ur.get("reorder_window_packets", udp.reorder_window_packets, std::size_t{1}, std::size_t{4096});
      if (!std::has_single_bit(udp.reorder_window_packets)) {
        errors.push_back({"/source/udp/reorder_window_packets", "must be a power of two"});
      }
      ur.get("max_hold_us", udp.max_hold_us, std::int64_t{1}, std::int64_t{1'000'000});
      for (const char* moved : {"address", "port"}) {  // 3.0: each node's own
        if (ur.object(moved) != nullptr) {
          errors.push_back(
              {ur.child(moved),
               std::string{"moved to /topology/nodes/N/udp in schema 3.0: "} + migration_hint});
        }
      }
      ur.finish();
    }
    if (r.object("nodes") != nullptr) {  // 2.2's, replaced by /topology in 3.0
      errors.push_back({r.child("nodes"),
                        std::string{"replaced by /topology in schema 3.0: "} + migration_hint});
    }
    r.finish();
  }
  // After the source, whose type decides whether a node may have a UDP endpoint.
  if (const json* t = top.object("topology")) {
    read_topology(*t, top.child("topology"), c, errors);
  } else if (doc.is_object() && c.schema_major == supported_major) {
    errors.push_back({"/topology", "is required: the readout nodes and the blocks each one reads"});
  }
  if (const json* p = top.object("pipeline")) {
    ObjectReader r{*p, top.child("pipeline"), errors};
    r.get("batch_size", c.pipeline.batch_size, std::size_t{1}, std::size_t{1} << 20);
    r.get("batches_per_channel", c.pipeline.batches_per_channel, std::size_t{2}, std::size_t{4096});
    std::string overflow = c.pipeline.overflow == OverflowPolicy::block ? "block" : "drop";
    r.get("overflow", overflow, {"block", "drop"});
    c.pipeline.overflow = overflow == "drop" ? OverflowPolicy::drop : OverflowPolicy::block;
    r.get("max_batch_delay_us", c.pipeline.max_batch_delay_us, std::int64_t{1}, std::int64_t{1'000'000});
    r.finish();
  }
  if (const json* so = top.object("sorter")) {
    ObjectReader r{*so, top.child("sorter"), errors};
    auto& st = c.sorter;
    r.get("window_ps", st.window_ps, std::int64_t{1}, std::int64_t{1'000'000});
    r.get("delay_ps", st.delay_ps, std::int64_t{0}, std::int64_t{1'000'000'000});
    r.get("mode", st.mode, {"fixed", "per_single"});
    r.get("multiples", st.multiples, {"kill_all", "take_all_goods", "take_winner_of_goods", "keep_if_only_one_good"});
    r.get("energy_low_kev", st.energy_low_kev, 0.0, 10'000.0);
    r.get("energy_high_kev", st.energy_high_kev, 0.0, 10'000.0);
    std::uint64_t sectors = st.min_sector_difference;  // 64 bits first, as for the UDP port
    r.get("min_sector_difference", sectors, std::uint64_t{0}, std::uint64_t{12});
    st.min_sector_difference = static_cast<std::uint32_t>(sectors);
    r.get("fov_radius_mm", st.fov_radius_mm, 0.0, 149.0);
    r.finish();
  }
  if (const json* o = top.object("output")) {
    ObjectReader r{*o, top.child("output"), errors};
    auto& out = c.output;
    r.get("type", out.type, {"none", "listmode"});
    r.get("directory", out.directory);
    r.get("prefix", out.prefix);
    r.get("max_file_mib", out.max_file_mib, std::uint64_t{1}, std::uint64_t{1} << 20);
    r.get("fsync", out.fsync, {"none", "close", "interval"});
    std::uint64_t every = out.fsync_every_blocks;
    r.get("fsync_every_blocks", every, std::uint64_t{1}, std::uint64_t{1} << 20);
    out.fsync_every_blocks = static_cast<std::uint32_t>(every);
    std::uint64_t records = out.records_per_block;
    r.get("records_per_block", records, std::uint64_t{1}, std::uint64_t{65536});
    out.records_per_block = static_cast<std::uint32_t>(records);
    std::uint64_t buffers = out.buffers;
    r.get("buffers", buffers, std::uint64_t{2}, std::uint64_t{65536});
    out.buffers = static_cast<std::uint32_t>(buffers);
    r.get("max_block_delay_ms", out.max_block_delay_ms, std::int64_t{1}, std::int64_t{60'000});
    r.finish();
    if (out.directory.empty()) {
      errors.push_back({"/output/directory", "must not be empty"});
    }
    if (out.prefix.empty() || out.prefix.find('/') != std::string::npos) {
      errors.push_back({"/output/prefix", "must be non-empty and contain no '/'"});
    }
  }
  if (const json* cal = top.object("calibration")) {
    ObjectReader r{*cal, top.child("calibration"), errors};
    r.get("file", c.calibration.file);
    r.get("scanner_serial", c.calibration.scanner_serial);
    r.get("drift_tolerance_percent", c.calibration.drift_tolerance_percent, 0.1, 50.0);
    r.finish();
    if (!c.calibration.file.empty() && c.calibration.scanner_serial.empty()) {
      errors.push_back({"/calibration/scanner_serial", "is required with /calibration/file"});
    }
  }
  if (const json* tm = top.object("timing_monitor")) {
    ObjectReader r{*tm, top.child("timing_monitor"), errors};
    auto& m = c.timing_monitor;
    r.get("interval_s", m.interval_s, 0.1, 3600.0);
    r.get("baseline_intervals", m.baseline_intervals, std::uint32_t{1}, std::uint32_t{1000});
    r.get("min_trues", m.min_trues, 1.0, 1e9);
    r.get("half_window_ps", m.half_window_ps, std::int64_t{100}, std::int64_t{1'000'000});
    r.get("warning_ps", m.warning_ps, 1.0, 1e6);
    r.get("alarm_ps", m.alarm_ps, 1.0, 1e6);
    r.get("significance", m.significance, 0.0, 100.0);
    r.finish();
  }
  top.finish();
  // Rules that involve two values, reported at the value a user would change.
  if (c.timing_monitor.alarm_ps < c.timing_monitor.warning_ps) {
    errors.push_back({"/timing_monitor/alarm_ps", "must not be below /timing_monitor/warning_ps"});
  }
  if (c.sorter.delay_ps != 0 && c.sorter.delay_ps <= c.sorter.window_ps) {
    errors.push_back({"/sorter/delay_ps", "must be 0 (off) or more than /sorter/window_ps"});
  }
  if (c.sorter.energy_low_kev > c.sorter.energy_high_kev) {
    errors.push_back({"/sorter/energy_low_kev", "must not exceed /sorter/energy_high_kev"});
  }
  if (c.source.type == "udp" && c.source.stop_after_s > 0) {
    // stop_after_s is turned into a word count from rate_hz, which a network
    // source does not have: stop a UDP run with the stop command.
    errors.push_back({"/source/stop_after_s", "is supported only for source type \"synthetic\""});
  }
  if (!errors.empty()) {
    return Unexpected{std::move(errors)};
  }
  return c;
}

Expected<AcquisitionConfig, ConfigErrors> parse_config(std::string_view json_text) {
  // The control plane may use exceptions; the parser's message has the position.
  json doc;
  try {
    doc = json::parse(json_text, nullptr, /*allow_exceptions=*/true, /*ignore_comments=*/true);
  } catch (const json::exception& e) {
    // Not only parse_error: a number too large for a double ("1e999") is an
    // out_of_range exception. Found by fuzz/fuzz_config (Chapter 7).
    return Unexpected{ConfigErrors{{"", std::string{"not valid JSON: "} + e.what()}}};
  }
  return config_from_json(doc);
}

json to_json(const AcquisitionConfig& c) {
  json j{
      {"schema_version", std::to_string(c.schema_major) + "." + std::to_string(c.schema_minor)},
      {"description", c.description},
      {"source",
       {{"type", c.source.type},
        {"rate_hz", c.source.rate_hz},
        {"pair_fraction", c.source.pair_fraction},
        {"seed", c.source.seed},
        {"stop_after_s", c.source.stop_after_s},
        {"udp",
         {{"receive_buffer_bytes", c.source.udp.receive_buffer_bytes},
          {"reorder_window_packets", c.source.udp.reorder_window_packets},
          {"max_hold_us", c.source.udp.max_hold_us}}}}},
      {"pipeline",
       {{"batch_size", c.pipeline.batch_size},
        {"batches_per_channel", c.pipeline.batches_per_channel},
        {"overflow", c.pipeline.overflow == OverflowPolicy::drop ? "drop" : "block"},
        {"max_batch_delay_us", c.pipeline.max_batch_delay_us}}},
      {"sorter",
       {{"window_ps", c.sorter.window_ps},
        {"delay_ps", c.sorter.delay_ps},
        {"mode", c.sorter.mode},
        {"multiples", c.sorter.multiples},
        {"energy_low_kev", c.sorter.energy_low_kev},
        {"energy_high_kev", c.sorter.energy_high_kev},
        {"min_sector_difference", c.sorter.min_sector_difference},
        {"fov_radius_mm", c.sorter.fov_radius_mm}}},
      {"output",
       {{"type", c.output.type},
        {"directory", c.output.directory},
        {"prefix", c.output.prefix},
        {"max_file_mib", c.output.max_file_mib},
        {"fsync", c.output.fsync},
        {"fsync_every_blocks", c.output.fsync_every_blocks},
        {"records_per_block", c.output.records_per_block},
        {"buffers", c.output.buffers},
        {"max_block_delay_ms", c.output.max_block_delay_ms}}},
      {"calibration",
       {{"file", c.calibration.file},
        {"scanner_serial", c.calibration.scanner_serial},
        {"drift_tolerance_percent", c.calibration.drift_tolerance_percent}}},
      {"timing_monitor",
       {{"interval_s", c.timing_monitor.interval_s},
        {"baseline_intervals", c.timing_monitor.baseline_intervals},
        {"min_trues", c.timing_monitor.min_trues},
        {"half_window_ps", c.timing_monitor.half_window_ps},
        {"warning_ps", c.timing_monitor.warning_ps},
        {"alarm_ps", c.timing_monitor.alarm_ps},
        {"significance", c.timing_monitor.significance}}},
      {"rt_profile_file", c.rt_profile_file},
  };
  json nodes = json::array();
  for (const ReadoutNode& n : c.topology.nodes) {
    json node{{"name", n.name},
              {"blocks", blocks_json(n.blocks)},
              {"clock_offset_ps", n.clock_offset_ps}};
    if (c.source.type == "udp") {  // a node of another source has no endpoint
      node["udp"] = {{"address", n.address}, {"port", n.port}};
    }
    nodes.push_back(std::move(node));
  }
  j["topology"] = {{"loss_timeout_ms", c.topology.loss_timeout_ms}, {"nodes", std::move(nodes)}};
  return j;
}

ReadoutNode TopologySettings::one_node() {
  ReadoutNode n;
  n.blocks.resize(ScannerGeometry::num_blocks);
  for (std::uint32_t b = 0; b < ScannerGeometry::num_blocks; ++b) {
    n.blocks[b] = b;
  }
  return n;
}

UdpSettings udp_settings(const AcquisitionConfig& c, std::size_t node) {
  const ReadoutNode& n = c.topology.nodes.at(node);
  return {.address = n.address,
          .port = n.port,
          .receive_buffer_bytes = c.source.udp.receive_buffer_bytes,
          .reorder_window_packets = c.source.udp.reorder_window_packets,
          .max_hold_us = c.source.udp.max_hold_us};
}

std::string format_errors(const ConfigErrors& errors) {
  std::string out;
  for (const auto& e : errors) {
    out += (e.path.empty() ? std::string{"(document)"} : e.path) + ": " + e.message + "\n";
  }
  return out;
}

PipelineConfig to_pipeline_config(const AcquisitionConfig& c) {
  PipelineConfig p;
  p.batch_size = c.pipeline.batch_size;
  p.batches_per_channel = c.pipeline.batches_per_channel;
  p.sorter.window = Picoseconds{c.sorter.window_ps};
  p.sorter.delay = Picoseconds{c.sorter.delay_ps};
  // The parser accepted only known names, so these cannot fail.
  p.sorter.mode = parse_window_mode(c.sorter.mode).value();
  p.sorter.multiples = parse_multiples_policy(c.sorter.multiples).value();
  p.sorter.energy_low_kev = c.sorter.energy_low_kev;
  p.sorter.energy_high_kev = c.sorter.energy_high_kev;
  p.sorter.min_sector_difference = c.sorter.min_sector_difference;
  p.sorter.fov_radius_mm = c.sorter.fov_radius_mm;
  p.source_overflow = c.pipeline.overflow;
  p.max_batch_delay = std::chrono::microseconds{c.pipeline.max_batch_delay_us};
  p.calibration = c.calibration.loaded;
  p.timing.interval = Picoseconds{std::llround(c.timing_monitor.interval_s * 1e12)};
  p.timing.baseline_intervals = c.timing_monitor.baseline_intervals;
  p.timing.min_trues = c.timing_monitor.min_trues;
  p.timing.half_window = Picoseconds{c.timing_monitor.half_window_ps};
  p.timing.warning_ps = c.timing_monitor.warning_ps;
  p.timing.alarm_ps = c.timing_monitor.alarm_ps;
  p.timing.significance = c.timing_monitor.significance;
  if (c.source.stop_after_s > 0) {
    p.total_words =
        static_cast<std::uint64_t>(std::llround(c.source.stop_after_s * c.source.rate_hz));
  }
  return p;
}

}  // namespace minidaq::config
