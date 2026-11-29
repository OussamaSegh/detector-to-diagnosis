// SPDX-License-Identifier: MIT
// MiniDAQ - the acquisition service: the application core (Chapter 6).
//
// Owns the state machine, the configuration, the ports and the pipeline of the
// current run. Every control client (the TCP API, a test, a future GUI) goes
// through these five commands and status(); none of them touches the pipeline
// directly. The acquisition belongs to the service, not to a client session:
// a client that disconnects does not stop a run (docs/adr/0003).
//
// A monitor thread, never the hot path, turns system events into state
// changes: a run that ended by itself or finished draining ("drained"), and a
// fault reported by a port or by the pipeline ("error"), and once per
// interval_period a snapshot of the latency histograms.
//
// Control API 4.0 (CR-0044, ADR 0047): a port that detects a fault on its own thread rings the
// service's bell, which only wakes the monitor, so the run stops within milliseconds instead of
// at the next poll; and every change of state, fault, integrity verdict and audit entry is
// published on the service's event bus, for the subscribers of the control API.
#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include <nlohmann/json_fwd.hpp>

#include "minidaq/config/acquisition_config.hpp"
#include "minidaq/control/acquisition_state.hpp"
#include "minidaq/control/audit.hpp"
#include "minidaq/control/data_root.hpp"
#include "minidaq/control/events.hpp"
#include "minidaq/control/ports.hpp"
#include "minidaq/metrics/histogram_interval.hpp"
#include "minidaq/pipeline/acquisition_pipeline.hpp"

namespace minidaq::control {

struct ServiceOptions {
  // The service knows only the ports. Which adapters fill them is decided by
  // whoever builds the service: the application (with_default_adapters()),
  // or a test with its own doubles. Without a detector or a sink, start()
  // fails with device_error.
  DetectorFactory detector;
  SinkFactory sink;
  AuditSink audit;  // empty: no audit trail
  // The front-end boards (Chapter 22). Empty: no hardware to watch. Otherwise start() refuses
  // while a board is not ready, a hardware fault stops the run (fault source "hw"), and reset()
  // after a fault acknowledges it.
  std::shared_ptr<HardwarePort> hardware;
  // Chapter 24: a run switches the boards' triggers on after its pipeline has started; a run
  // whose boards have not done so within trigger_timeout ends in a hardware fault. A stop
  // switches them off and stops the pipeline once the boards have sent everything they hold,
  // or after drain_timeout, which leaves the run incomplete.
  std::chrono::milliseconds trigger_timeout{2'000};
  std::chrono::milliseconds drain_timeout{2'000};
  // Release 1.3.0 (threat T-54, ADR 0034): when set, configure() reads the calibration table's
  // signature from <table>.sig and refuses the table unless this returns no error. The server
  // sets it from --calibration-keys; empty: tables are checked as before, without a signature.
  // Arguments: the table's exact bytes and the signature's; the result: why it is refused.
  std::function<std::optional<std::string>(std::string_view table, std::string_view signature)>
      calibration_verifier;
  // CR-0048 (SRS-SEC-010): when set, configure() refuses an output directory, calibration table or
  // real-time profile that is not below this root, and the run uses their canonical paths. The
  // server always sets it (--data-root, or its working directory); empty: paths are used as given,
  // which only tests and tools that build their own service do.
  std::optional<DataRoot> data_root;
  std::chrono::milliseconds monitor_period{20};
  // status() reports latency percentiles over the last completed interval of
  // this length, as well as since the start of the run.
  std::chrono::milliseconds interval_period{1000};
};

struct CommandResult {
  bool ok = false;
  AcqState state = AcqState::idle;  // the state after the command
  std::string code;                 // "" on success; "illegal_transition", "config_error", "device_error"
  std::string message;
};

class AcquisitionService {
 public:
  explicit AcquisitionService(ServiceOptions options = {});
  ~AcquisitionService();  // stops a running acquisition and drains it
  AcquisitionService(const AcquisitionService&) = delete;
  AcquisitionService& operator=(const AcquisitionService&) = delete;
  AcquisitionService(AcquisitionService&&) = delete;
  AcquisitionService& operator=(AcquisitionService&&) = delete;

  // [snippet:commands]
  CommandResult configure(const config::AcquisitionConfig& requested, std::string_view who);
  CommandResult start(std::string_view who);
  CommandResult stop(std::string_view who);
  CommandResult reset(std::string_view who);
  // [/snippet:commands]

  [[nodiscard]] AcqState state() const { return machine_.state(); }
  // A snapshot for the control API: state, run, configuration, per-stage
  // counters and latency percentiles. Safe to call at any time.
  [[nodiscard]] nlohmann::json status() const;
  // Blocks until the state is `s` or the timeout expires; returns whether it got there.
  bool wait_for(AcqState s, std::chrono::milliseconds timeout) const;
  // [snippet:subscribe]
  // CR-0044: a subscription to the event bus and, taken with it under the service's lock, the
  // snapshot it starts from: state, run_id, run, fault and integrity, and the sequence number of
  // the last event the snapshot already contains. Every later change arrives as an event.
  struct Subscribed {
    std::shared_ptr<Subscription> subscription;
    std::uint64_t seq = 0;
    nlohmann::json snapshot;
  };
  [[nodiscard]] Subscribed subscribe(const std::vector<EventKind>& kinds,
                                     std::function<void()> wake);
  // [/snippet:subscribe]
  [[nodiscard]] const EventBus& events() const noexcept { return *events_; }
  // Records an event in the audit trail without changing anything.
  void note(std::string_view who, std::string_view action, std::string_view detail, bool ok = true) const;
  // Beats once per pass of the monitor thread (Chapter 25).
  [[nodiscard]] std::shared_ptr<const rt::Heartbeat> heartbeat() const noexcept { return heartbeat_; }

 private:
  void monitor(const std::stop_token& st);
  void check_run_locked();
  [[nodiscard]] nlohmann::json status_locked() const;
  [[nodiscard]] nlohmann::json calibration_json_locked() const;
  [[nodiscard]] nlohmann::json timing_json_locked() const;
  void enter_fault_locked(std::string reason, std::string_view who);
  void begin_node_loss_locked(std::size_t node, const NodeReport& report);
  [[nodiscard]] nlohmann::json nodes_json_locked() const;
  void take_latency_snapshot_locked();
  void triggers_off_locked();
  void ring_monitor() const;  // the ports' fault listener: wakes the monitor, nothing else
  void publish_integrity_locked(const nlohmann::json& integrity) const;
  CommandResult result(bool ok, std::string code = {}, std::string message = {}) const;
  CommandResult illegal(AcqEvent e) const;

  ServiceOptions opt_;
  // The event bus (CR-0044): a leaf, taken after mu_ and the state machine's lock.
  std::shared_ptr<EventBus> events_ = std::make_shared<EventBus>();
  StateMachine machine_;
  mutable std::mutex mu_;  // everything below; taken before the state machine's own lock
  std::optional<config::AcquisitionConfig> config_;
  std::optional<rt::RtProfile> profile_;
  std::unique_ptr<DetectorPort> detector_;
  std::unique_ptr<CoincidenceSinkPort> sink_;
  std::unique_ptr<AcquisitionPipeline> pipeline_;
  std::uint64_t run_id_ = 0;
  std::string run_started_utc_;
  std::chrono::steady_clock::time_point run_started_{};
  std::chrono::steady_clock::time_point run_ended_{};
  bool run_ended_set_ = false;
  std::string fault_;
  // The boards' side of a run (Chapter 24): when their triggers must be on by, when the drain
  // after a stop must be over by, and whether this run's drain ran out of time.
  std::optional<std::chrono::steady_clock::time_point> triggers_on_by_;
  std::optional<std::chrono::steady_clock::time_point> drain_by_;
  std::uint64_t drain_timeouts_ = 0;
  // Each board's clock lock losses this run already noted in the audit trail (Chapter 38).
  std::vector<std::uint32_t> clock_losses_noted_;
  // CR-0047 (ADR 0050): the readout node this run lost, once the service has begun to end the
  // run for it; the run then ends in the fault state after the sink has closed.
  struct NodeLoss {
    std::size_t node = 0;
    std::string name;
    std::optional<std::int64_t> t_last_ps;          // its last delivered time
    std::optional<std::int64_t> complete_until_ps;  // t_last - (window + delay)
  };
  std::optional<NodeLoss> node_loss_;
  // Latency histogram counts (one per stage, then end to end) at the start of
  // the last two intervals, for "recent" percentiles. Monitor thread writes.
  struct LatencySnapshot {
    std::chrono::steady_clock::time_point taken{};
    std::array<HistogramCounts, num_stages + 1> histograms;
  };
  std::optional<LatencySnapshot> snapshot_previous_;
  std::optional<LatencySnapshot> snapshot_latest_;
  // Waiting for a state: the transition listener publishes each new state
  // here, so waiters never take the state machine's lock.
  std::atomic<AcqState> observed_{AcqState::idle};
  mutable std::mutex wait_mu_;
  mutable std::condition_variable_any wait_cv_;
  mutable bool monitor_rung_ = false;  // under wait_mu_: a port rang (CR-0044)
  std::shared_ptr<rt::Heartbeat> heartbeat_ = std::make_shared<rt::Heartbeat>();
  std::jthread monitor_;  // last: started after everything else exists
};

}  // namespace minidaq::control
