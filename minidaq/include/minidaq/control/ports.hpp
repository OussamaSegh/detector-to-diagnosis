// SPDX-License-Identifier: MIT
// MiniDAQ - ports: the interfaces through which the acquisition core reaches
// the outside world (Chapter 6).
//
// The core (state machine, pipeline, service) depends on these interfaces,
// never on a concrete device, socket or file. Adapters implement them: a
// simulated detector today, the UDP receiver of Chapter 9 later, and test
// doubles that inject faults. This is dependency inversion: the policy (how
// an acquisition runs) does not depend on the details (where the words come
// from), so every hardware dependency can be simulated in a test.
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "minidaq/config/acquisition_config.hpp"
#include "minidaq/core/single.hpp"
#include "minidaq/rt/health.hpp"

namespace minidaq::control {

struct DetectorCounter {
  std::string name;
  std::uint64_t value = 0;
};

// [snippet:fault-bell]
// CR-0044 (ADR 0047): how a port tells the service, from its own thread, that it has just
// detected a fault, so that the service does not have to wait for its next poll. ring() only
// calls the listener the service gave, under the bell's own mutex, so that clearing it (set({}))
// waits for a ring in progress; the listener only wakes the service's monitor and calls nothing
// in the service. A port may ring while it holds its own lock.
class FaultBell {
 public:
  void set(std::function<void()> listener) {
    const std::lock_guard lock{mu_};
    listener_ = std::move(listener);
  }
  void ring() const {
    const std::lock_guard lock{mu_};
    if (listener_) {
      listener_();
    }
  }

 private:
  mutable std::mutex mu_;
  std::function<void()> listener_;
};
// [/snippet:fault-bell]

// CR-0047: one readout node as a detector with several nodes sees it (ADR 0050).
struct NodeReport {
  std::string state;                    // "delivering", "silent", "lost" or "ended"
  std::uint64_t singles = 0;            // delivered and kept
  std::uint64_t foreign_singles = 0;    // of a crystal the node does not read: dropped
  std::uint64_t after_loss = 0;         // arrived after the node was declared lost: dropped
  std::optional<std::int64_t> last_ps;  // the latest time it delivered (true time)
};

// [snippet:ports]
// Where packed words come from. read() runs on the pipeline's source thread
// and must not block for long: return 0 when nothing is available.
class DetectorPort {
 public:
  virtual ~DetectorPort() = default;
  // Fills up to out.size() words; returns how many (0: nothing right now).
  virtual std::size_t read(std::span<std::uint64_t> out) = 0;
  // When word `index` was due, if the device knows (Chapter 4); else empty.
  [[nodiscard]] virtual std::function<std::int64_t(std::uint64_t)> due_times() { return {}; }
  // A fault the device has detected (link down, overflow, ...). Polled by the
  // service from its monitor thread, never from the hot path. Thread-safe.
  [[nodiscard]] virtual std::optional<std::string> fault() const { return std::nullopt; }
  // CR-0044: the service's listener, rung when the port detects a fault on its own thread.
  // Returns false for a port that cannot ring: the service then finds its fault at the next
  // poll. An empty listener stops the ringing; it returns once no ring is in progress.
  virtual bool set_fault_listener(std::function<void()> /*listener*/) { return false; }
  [[nodiscard]] virtual std::string describe() const = 0;
  // Device-specific counters for the status report (Chapter 9: packets lost,
  // reordered, ...). Thread-safe, like fault().
  [[nodiscard]] virtual std::vector<DetectorCounter> counters() const { return {}; }
  // CR-0047: each readout node, in the topology's order; empty for a detector of one node.
  // Thread-safe, like fault(). A port that declares a node lost rings its fault listener.
  [[nodiscard]] virtual std::vector<NodeReport> nodes() const { return {}; }
};

// Where coincidences go. write() runs on the pipeline's writer thread.
class CoincidenceSinkPort {
 public:
  virtual ~CoincidenceSinkPort() = default;
  virtual void write(std::span<const Coincidence> batch) = 0;
  // Ends the run (Chapter 12): called once by the service after the last
  // write(), when the pipeline has drained. run_record is the run's record as
  // JSON text: the service's final status, with the configuration and the
  // counters of the link and of every stage. A sink that stores data makes it
  // durable here, keeps the record next to it, and returns an error if it
  // could not do both.
  [[nodiscard]] virtual std::optional<std::string> close(std::string_view /*run_record*/) { return std::nullopt; }
  // CR-0047: readout node `node` was lost after delivering up to `t_last`; a sink that stores
  // data records it with the run's data (MDQ-L2's node_lost tag, whose value is `value`).
  // Called before close(), by the service.
  virtual void note_node_lost(std::uint8_t /*node*/, Picoseconds /*t_last*/,
                              std::int32_t /*value*/) {}
  [[nodiscard]] virtual std::optional<std::string> fault() const { return std::nullopt; }
  // CR-0044: the service's listener, rung when the port detects a fault on its own thread.
  // Returns false for a port that cannot ring: the service then finds its fault at the next
  // poll. An empty listener stops the ringing; it returns once no ring is in progress.
  virtual bool set_fault_listener(std::function<void()> /*listener*/) { return false; }
  [[nodiscard]] virtual std::string describe() const = 0;
  // Sink-specific counters for the status report, like DetectorPort's. Thread-safe.
  [[nodiscard]] virtual std::vector<DetectorCounter> counters() const { return {}; }
};

// The front-end boards' slow control (Chapter 22): unlike a detector and a sink it lives as
// long as the program, because the bias must be controlled whether or not a run is going on.
// Every member is thread-safe; the service polls it from its monitor thread.
struct HardwareBoard {
  std::uint32_t slot = 0;
  std::string state;       // "off", "ramping", "ready", "fault"
  std::string temp_level;  // "normal", "warning", "alarm"
  double temperature_c = 0;
  double target_v = 0;    // the bias the temperature asks for
  double setpoint_v = 0;  // the bias set, inside the limits
  double monitor_v = 0;   // the bias measured
  double current_ua = 0;
  bool at_limit = false;
  std::string fault;      // empty unless state is "fault"
  // Chapter 24: the firmware, the triggers and the output FIFO.
  std::string firmware;   // "1.2.0"
  bool triggers = false;
  bool fifo_empty = false;
  std::uint32_t fifo_words = 0;
  std::uint64_t fifo_overflows = 0;  // since the triggers were last switched on: lost data
  // Chapter 24, register map 1.2: time markers on, and datagrams sent since the triggers went on.
  bool markers = false;
  std::optional<std::uint32_t> datagrams_sent;
  // Chapter 38, register map 1.3: the sampling clock's lock, and its lock losses since the
  // triggers went on.
  std::optional<bool> clock_locked;
  std::optional<std::uint32_t> clock_lock_losses;
};

class HardwarePort {
 public:
  virtual ~HardwarePort() = default;
  // Why an acquisition may not start now, or empty when every board is ready.
  [[nodiscard]] virtual std::optional<std::string> not_ready() const = 0;
  // A latched fault, or empty.
  [[nodiscard]] virtual std::optional<std::string> fault() const = 0;
  // CR-0044: the service's listener, rung when the port detects a fault on its own thread.
  // Returns false for a port that cannot ring: the service then finds its fault at the next
  // poll. An empty listener stops the ringing; it returns once no ring is in progress.
  virtual bool set_fault_listener(std::function<void()> /*listener*/) { return false; }
  // An operator has seen the faults: clear them, and latch again those whose cause remains.
  virtual void acknowledge() = 0;
  [[nodiscard]] virtual std::vector<HardwareBoard> boards() const = 0;
  [[nodiscard]] virtual std::string describe() const = 0;
  // Chapter 24: switches every board's triggers on or off, at once rather than at the next
  // period; triggers_are() and drained() say when the boards have done it.
  virtual void set_triggers(bool on) = 0;
  [[nodiscard]] virtual bool triggers_are(bool on) const = 0;
  // Every board has its triggers off and nothing left in its output FIFO.
  [[nodiscard]] virtual bool drained() const = 0;
  // Chapter 25: the slow control's heartbeat, which the process's health watches; empty when
  // nothing in the port runs on its own.
  [[nodiscard]] virtual std::shared_ptr<const rt::Heartbeat> heartbeat() const { return nullptr; }
};

// The service creates a fresh detector and sink for every configuration.
using DetectorFactory =
    std::function<std::unique_ptr<DetectorPort>(const config::AcquisitionConfig&, std::string& error)>;
using SinkFactory =
    std::function<std::unique_ptr<CoincidenceSinkPort>(const config::AcquisitionConfig&, std::string& error)>;
// [/snippet:ports]

}  // namespace minidaq::control
