// SPDX-License-Identifier: MIT
// MiniDAQ - acquisition configuration: a versioned, validated JSON document
// (Chapter 6).
//
// A configuration file is an input from outside the program, so it is parsed
// strictly: every key is known, every value has the right type and range,
// and all problems are reported at once, each with the JSON Pointer of the
// value at fault ("/pipeline/batch_size: must be between 1 and 1048576").
// Unknown keys are errors, with a suggestion when one is close to a known
// key: a typo must never silently become a default.
//
// Versioning: "schema_version" is "MAJOR.MINOR". A different major version is
// rejected. A newer minor version is rejected too, because it may contain
// keys this program does not understand; an older minor version is accepted
// (new keys only ever get defaults). The JSON Schema for external tools is
// docs/architecture/acquisition-config.schema.json.
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json_fwd.hpp>

#include "minidaq/core/expected.hpp"
#include "minidaq/pipeline/acquisition_pipeline.hpp"

namespace minidaq::config {

inline constexpr int supported_major = 3;
// 1.1: source type "udp" (Chapter 9); 1.2: "sorter" (Chapter 10); 1.3: "output" (Chapter 12);
// 1.4: "calibration" (Chapter 26). 2.0 (CR-0030): /source/type required, /stop_after_s in
// /source, /pipeline/coincidence_window_ps is /sorter/window_ps, /output/max_file_mb is
// max_file_mib, /rt_profile is /rt_profile_file. 2.1 (CR-0031): "timing_monitor" (Chapter 38).
// 2.2 (CR-0037): /source/nodes. 3.0 (CR-X2, Chapter 41): "topology" required, the readout
// nodes with their blocks, clocks and UDP endpoints; /source/nodes and /source/udp/address and
// port moved into it. tools/migrate_config.py converts a 2.x file.
inline constexpr int supported_minor = 0;
// What a refused 2.x file is told.
inline constexpr const char* migration_hint =
    "convert it with tools/migrate_config.py (docs/migration-3.0.md)";
// What a refused 1.x file is told: the 3.0 tool converts only 2.x (its 1.x path was removed).
inline constexpr const char* migration_hint_1x =
    "convert it to 2.0 with tools/migrate_config.py of MiniDAQ 2.x, then to 3.0 with this "
    "release's (docs/migration-3.0.md)";

// The UDP readout link of one node (Chapter 9, minidaq/control/udp_detector.hpp): what the
// receiver needs. In a configuration, the address and port are each node's (schema 3.0) and the
// rest is shared; udp_settings() puts them together.
struct UdpSettings {
  std::string address = "127.0.0.1";  // IPv4 address to listen on
  std::uint16_t port = 7701;           // 0: any free port (tests)
  std::size_t receive_buffer_bytes = std::size_t{8} << 20;
  std::size_t reorder_window_packets = 64;  // a power of two
  std::int64_t max_hold_us = 1'000;         // a gap older than this is declared lost
  friend bool operator==(const UdpSettings&, const UdpSettings&) = default;
};

// The settings of the UDP link that every node shares (schema 3.0).
struct UdpLinkSettings {
  std::size_t receive_buffer_bytes = std::size_t{8} << 20;
  std::size_t reorder_window_packets = 64;  // a power of two
  std::int64_t max_hold_us = 1'000;         // a gap older than this is declared lost
  friend bool operator==(const UdpLinkSettings&, const UdpLinkSettings&) = default;
};

inline constexpr std::size_t max_readout_nodes = 8;
inline constexpr std::int64_t max_node_clock_offset_ps = 1'000'000;  // 1 us either way

// [snippet:topology]
// One readout node (schema 3.0, CR-X2, Chapter 41): an acquisition PC that reads some of the
// scanner's blocks and sends their singles as one time-ordered stream in its own clock.
struct ReadoutNode {
  std::string name = "node-0";        // [a-z0-9-]{1,32}, unique in the topology
  std::vector<std::uint32_t> blocks;  // the blocks it reads, ascending, no repeats
  std::int64_t clock_offset_ps = 0;   // its clock reads the true time plus this
  std::string address = "127.0.0.1";  // UDP source only: where its stream arrives
  std::uint16_t port = 7701;          // UDP source only; 0: any free port (tests)
  friend bool operator==(const ReadoutNode&, const ReadoutNode&) = default;
};

// The scanner as readout nodes. Together the nodes read every block exactly once.
struct TopologySettings {
  std::int64_t loss_timeout_ms = 200;  // a node silent this long while others deliver is lost
  std::vector<ReadoutNode> nodes = {one_node()};
  // One node that reads every block: what a 2.x configuration for one PC means.
  [[nodiscard]] static ReadoutNode one_node();
  friend bool operator==(const TopologySettings&, const TopologySettings&) = default;
};
// [/snippet:topology]

struct SourceSettings {
  std::string type = "synthetic";  // "synthetic" or "udp"; a file must name it (2.0)
  double rate_hz = 10e6;           // synthetic: singles per second
  double pair_fraction = 0.3;      // synthetic
  std::uint64_t seed = 1;          // synthetic
  double stop_after_s = 0.0;       // synthetic: end the run after this time; 0: run until stop
  UdpLinkSettings udp;             // udp: what every node's link shares
  friend bool operator==(const SourceSettings&, const SourceSettings&) = default;
};

struct PipelineSettings {
  std::size_t batch_size = 4096;
  std::size_t batches_per_channel = 64;
  OverflowPolicy overflow = OverflowPolicy::block;
  std::int64_t max_batch_delay_us = 500;
  friend bool operator==(const PipelineSettings&, const PipelineSettings&) = default;
};

// The coincidence sorter (Chapter 10, minidaq/processing/coincidence_sorter.hpp).
struct SorterSettings {
  std::int64_t window_ps =
      4'000;  // the coincidence window (in 1.x /pipeline/coincidence_window_ps)
  std::int64_t delay_ps = 100'000;  // 0: no delayed window
  std::string mode = "fixed";       // "fixed" or "per_single"
  std::string multiples = "kill_all";
  double energy_low_kev = 435.0;
  double energy_high_kev = 585.0;
  std::uint32_t min_sector_difference = 1;
  double fov_radius_mm = 0.0;  // 0: no cut
  friend bool operator==(const SorterSettings&, const SorterSettings&) = default;
};

// Where the coincidences go (Chapter 12, minidaq/control/listmode_sink.hpp).
struct OutputSettings {
  std::string type = "none";        // "none": count and discard; "listmode": MDQ-L1 files
  std::string directory = ".";
  std::string prefix = "minidaq";
  std::uint64_t max_file_mib = 1024;  // MiB per file before the next one starts
  std::string fsync = "close";      // "none", "close" or "interval"
  std::uint32_t fsync_every_blocks = 256;
  std::uint32_t records_per_block = 4096;
  std::uint32_t buffers = 64;
  std::int64_t max_block_delay_ms = 100;
  friend bool operator==(const OutputSettings&, const OutputSettings&) = default;
};

// The calibration table the run applies (Chapter 26, minidaq/processing/calibration.hpp).
struct CalibrationSettings {
  std::string file;            // a calibration table (docs/formats/calibration.md); empty: identity
  std::string scanner_serial;  // the table must have been made for this scanner; required with file
  double drift_tolerance_percent = 2.0;  // a block's photopeak further from 511 keV is named
  // Not part of the file: the table that configure() loaded from `file`, for the run record and
  // the list-mode metadata. Null until then, and for the identity table.
  std::shared_ptr<const CalibrationTable> loaded;
  friend bool operator==(const CalibrationSettings&, const CalibrationSettings&) = default;
};

// The monitor of the detector blocks' clocks (Chapter 38, minidaq/processing/timing_monitor.hpp).
struct TimingMonitorSettings {
  double interval_s = 1.0;
  std::uint32_t baseline_intervals = 2;
  double min_trues = 10.0;
  std::int64_t half_window_ps = 2'000;
  double warning_ps = 100.0;
  double alarm_ps = 250.0;
  double significance = 5.0;
  friend bool operator==(const TimingMonitorSettings&, const TimingMonitorSettings&) = default;
};

struct AcquisitionConfig {
  int schema_major = supported_major;
  int schema_minor = supported_minor;
  std::string description;
  SourceSettings source;
  TopologySettings topology;  // 3.0: required in a file
  PipelineSettings pipeline;
  SorterSettings sorter;
  OutputSettings output;
  CalibrationSettings calibration;
  TimingMonitorSettings timing_monitor;
  std::string rt_profile_file;  // path of a real-time profile file (Chapter 4); empty: none

  friend bool operator==(const AcquisitionConfig&, const AcquisitionConfig&) = default;
};

struct ConfigError {
  std::string path;  // JSON Pointer of the offending value ("" for the document)
  std::string message;
  friend bool operator==(const ConfigError&, const ConfigError&) = default;
};
using ConfigErrors = std::vector<ConfigError>;

[[nodiscard]] Expected<AcquisitionConfig, ConfigErrors> parse_config(std::string_view json_text);
[[nodiscard]] Expected<AcquisitionConfig, ConfigErrors> config_from_json(const nlohmann::json& doc);
// The effective configuration, defaults included: what an acquisition records
// next to its data so that the run can be reproduced.
[[nodiscard]] nlohmann::json to_json(const AcquisitionConfig& c);
[[nodiscard]] std::string format_errors(const ConfigErrors& errors);

// The UDP receiver's settings for node `node` of the topology: its address and port, and the
// link settings every node shares. Throws std::out_of_range for no such node.
[[nodiscard]] UdpSettings udp_settings(const AcquisitionConfig& c, std::size_t node = 0);

// The pipeline part of the configuration (the real-time profile is applied by
// the caller, which reads the profile file).
[[nodiscard]] PipelineConfig to_pipeline_config(const AcquisitionConfig& c);

}  // namespace minidaq::config
