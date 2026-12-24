// SPDX-License-Identifier: MIT
#include "minidaq/control/acquisition_service.hpp"

#include "minidaq/config/calibration_file.hpp"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cmath>
#include <utility>

#include <nlohmann/json.hpp>

#include "minidaq/config/calibration_file.hpp"
#include "minidaq/control/build.hpp"
#include "minidaq/control/corrections_record.hpp"
#include "minidaq/control/run_integrity.hpp"
#include "minidaq/core/flight_recorder.hpp"

namespace minidaq::control {

namespace {

using nlohmann::json;

json latency_json(const LatencyHistogram& h) {
  const LatencySummary s = h.summary();
  return json{{"count", s.count}, {"p50", s.p50}, {"p99", s.p99}, {"p999", s.p999}, {"max", s.max}};
}

json interval_json(const LatencyHistogram& h, const HistogramCounts& before, const HistogramCounts& after) {
  const LatencySummary s = interval_summary(h, before, after);
  return json{{"count", s.count}, {"p50", s.p50}, {"p99", s.p99}, {"p999", s.p999}, {"max", s.max}};
}

json hardware_json(const HardwarePort& hw) {
  json boards = json::array();
  for (const HardwareBoard& b : hw.boards()) {
    boards.push_back(
        {{"slot", b.slot},
         {"state", b.state},
         {"temperature_c", b.temperature_c},
         {"temperature_level", b.temp_level},
         {"target_v", b.target_v},
         {"setpoint_v", b.setpoint_v},
         {"monitor_v", b.monitor_v},
         {"current_ua", b.current_ua},
         {"at_limit", b.at_limit},
         {"fault", b.fault.empty() ? json(nullptr) : json(b.fault)},
         {"firmware", b.firmware},  // 2.3: Chapter 24
         {"triggers", b.triggers},
         {"fifo_empty", b.fifo_empty},
         {"fifo_words", b.fifo_words},
         {"fifo_overflows", b.fifo_overflows},
         {"markers", b.markers},  // 2.5: Chapter 24
         {"datagrams_sent", b.datagrams_sent ? json(*b.datagrams_sent) : json(nullptr)},
         {"clock_locked",
          b.clock_locked ? json(*b.clock_locked) : json(nullptr)},  // 3.1: Chapter 38
         {"clock_lock_losses", b.clock_lock_losses ? json(*b.clock_lock_losses) : json(nullptr)}});
  }
  const auto not_ready = hw.not_ready();
  return json{{"description", hw.describe()},
              {"ready", !not_ready.has_value()},
              {"not_ready", not_ready ? json(*not_ready) : json(nullptr)},
              {"boards", std::move(boards)}};
}

// [snippet:read_small_file]
// The path comes from a control client, so it is untrusted input (Chapter 7):
// only regular files, and only small ones. Without these checks "/dev/zero"
// would make the control thread read forever, and a FIFO would block it.
// Open first, then check the open descriptor: checking the path and opening
// it afterwards would leave a window in which the file can be swapped.
constexpr std::size_t max_profile_bytes = std::size_t{64} * 1024;

std::string read_small_file(const std::string& path, std::string& out,
                            std::size_t max_bytes = max_profile_bytes) {
  const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NONBLOCK);  // a FIFO must not block
  if (fd < 0) {
    return "cannot read \"" + path + "\"";
  }
  struct stat st {};
  std::string problem;
  if (::fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) {
    problem = "\"" + path + "\" is not a regular file";
  } else if (static_cast<std::size_t>(st.st_size) > max_bytes) {
    problem = "\"" + path + "\" is larger than " + std::to_string(max_bytes >> 10U) + " KiB";
  } else {
    std::string buf(max_bytes + 1, '\0');  // +1: notice a file that grew
    std::size_t n = 0;
    for (;;) {
      const ssize_t r = ::read(fd, buf.data() + n, buf.size() - n);
      if (r > 0) {
        n += static_cast<std::size_t>(r);
        if (n == buf.size()) {
          break;
        }
      } else if (r == 0 || errno != EINTR) {
        break;
      }
    }
    if (n > max_bytes) {
      problem = "\"" + path + "\" is larger than " + std::to_string(max_bytes >> 10U) + " KiB";
    } else {
      out.assign(buf.data(), n);
    }
  }
  ::close(fd);
  return problem;
}
// [/snippet:read_small_file]

}  // namespace

AcquisitionService::AcquisitionService(ServiceOptions options)
    : opt_{std::move(options)}, machine_{[this](const Transition& t) {
        trace(TraceCode::state, std::to_underlying(t.from), std::to_underlying(t.to));
        note("service", "transition",
             std::string{to_string(t.from)} + " -> " + std::string{to_string(t.to)} + " (" +
                 std::string{to_string(t.event)} + ")");
        {
          const std::lock_guard lock{wait_mu_};  // pairs with wait_for()
          observed_.store(t.to);
        }
        wait_cv_.notify_all();
        // Every transition happens under mu_, so run_id_ is this run's.
        events_->publish(EventKind::state, json{{"state", to_string(t.to)},
                                                {"from", to_string(t.from)},
                                                {"cause", to_string(t.event)},
                                                {"run_id", run_id_}});
      }} {
  if (opt_.hardware) {
    opt_.hardware->set_fault_listener([this] { ring_monitor(); });
  }
  monitor_ = std::jthread{[this](const std::stop_token& st) { monitor(st); }};
}

AcquisitionService::~AcquisitionService() {
  if (opt_.hardware) {
    opt_.hardware->set_fault_listener({});  // the hardware outlives the service
  }
  monitor_.request_stop();
  if (monitor_.joinable()) {
    monitor_.join();
  }
  const std::lock_guard lock{mu_};
  triggers_off_locked();
  if (pipeline_) {
    pipeline_->request_stop();
    pipeline_->wait();
  }
  // Before wait_mu_ and wait_cv_ go: a port's thread may still ring until its listener is gone.
  pipeline_.reset();
  if (detector_) {
    detector_->set_fault_listener({});
  }
  if (sink_) {
    sink_->set_fault_listener({});
  }
}

void AcquisitionService::ring_monitor() const {
  {
    const std::lock_guard lock{wait_mu_};
    monitor_rung_ = true;
  }
  wait_cv_.notify_all();
}

void AcquisitionService::note(std::string_view who, std::string_view action, std::string_view detail,
                              bool ok) const {
  if (opt_.audit) {
    opt_.audit(AuditRecord{utc_now_iso8601(), std::string{who}, std::string{action}, std::string{detail}, ok});
  }
  events_->publish(EventKind::audit,
                   json{{"who", who}, {"action", action}, {"detail", detail}, {"ok", ok}});
}

void AcquisitionService::publish_integrity_locked(const json& integrity) const {
  events_->publish(EventKind::integrity, json{{"run_id", run_id_}, {"integrity", integrity}});
}

AcquisitionService::Subscribed AcquisitionService::subscribe(const std::vector<EventKind>& kinds,
                                                             std::function<void()> wake) {
  const std::lock_guard lock{mu_};  // no state, fault or verdict is published meanwhile
  auto [subscription, seq] = events_->subscribe(kinds, std::move(wake));
  json st = status_locked();
  json snapshot{{"state", st["state"]},
                {"run_id", st["run_id"]},
                {"run", st.contains("run") ? st["run"] : json(nullptr)},
                {"fault", st["fault"]},
                {"integrity", st["integrity"]}};
  return Subscribed{std::move(subscription), seq, std::move(snapshot)};
}

CommandResult AcquisitionService::result(bool ok, std::string code, std::string message) const {
  return CommandResult{ok, machine_.state(), std::move(code), std::move(message)};
}

CommandResult AcquisitionService::illegal(AcqEvent e) const {
  return result(false, "illegal_transition", IllegalTransition{machine_.state(), e}.message());
}

// [snippet:configure]
CommandResult AcquisitionService::configure(const config::AcquisitionConfig& requested,
                                            std::string_view who) {
  const std::lock_guard lock{mu_};
  // CR-0048 (SRS-SEC-010): the paths a client gives stay below the data root. From here on the
  // configuration holds their canonical form, which is what the run reads and writes.
  config::AcquisitionConfig confined = requested;
  if (opt_.data_root) {
    const std::array<std::pair<std::string_view, std::string*>, confined_members.size()> paths{
        {{confined_members[0], &confined.output.directory},
         {confined_members[1], &confined.calibration.file},
         {confined_members[2], &confined.rt_profile_file}}};
    for (const auto& [member, value] : paths) {
      if (value->empty()) {
        continue;
      }
      auto resolved = opt_.data_root->resolve(*value);
      if (!resolved) {
        const std::string why = std::string{member} + ": " + resolved.error();
        note(who, "configure", "rejected: " + why, false);
        return result(false, "config_error", why);
      }
      *value = resolved->string();
    }
  }
  const config::AcquisitionConfig& cfg = confined;
  if (!next_state(machine_.state(), AcqEvent::configure)) {
    note(who, "configure", "rejected: " + IllegalTransition{machine_.state(), AcqEvent::configure}.message(), false);
    return illegal(AcqEvent::configure);
  }
  // A product build has no simulator (CR-0029): a synthetic source is refused here, before the
  // run is configured, not when it would start.
  if (!with_simulator && cfg.source.type == "synthetic") {
    note(who, "configure", std::string{"rejected: "} + no_simulator_in_product, false);
    return result(false, "config_error",
                  std::string{"/source/type: \"synthetic\": "} + no_simulator_in_product);
  }
  // Nor does it write files that a power loss can leave short under their final name (CR-0058).
  if (!accepts_fsync_policy(cfg.output.fsync)) {
    note(who, "configure", std::string{"rejected: "} + no_fsync_in_product, false);
    return result(false, "config_error",
                  std::string{"/output/fsync: \"none\": "} + no_fsync_in_product);
  }
  std::optional<rt::RtProfile> profile;
  if (!cfg.rt_profile_file.empty()) {
    std::string text;
    if (const std::string problem = read_small_file(cfg.rt_profile_file, text); !problem.empty()) {
      note(who, "configure", "rejected: " + problem, false);
      return result(false, "config_error", "/rt_profile: " + problem);
    }
    auto parsed = rt::parse_profile(text);
    if (!parsed) {
      note(who, "configure", "rejected: bad profile " + cfg.rt_profile_file, false);
      return result(false, "config_error", "/rt_profile: " + parsed.error().message);
    }
    profile = *parsed;
  }
  // [snippet:configure-calibration]
  // Chapter 26: the calibration table, read and checked now, so that a run never starts with a
  // table that is damaged, made for another scanner or out of date (SRS-CAL-001, SRS-CAL-004).
  std::shared_ptr<const CalibrationTable> table;
  if (!cfg.calibration.file.empty()) {
    std::string text;
    if (const std::string problem =
            read_small_file(cfg.calibration.file, text, config::max_calibration_file_bytes);
        !problem.empty()) {
      note(who, "configure", "rejected: " + problem, false);
      return result(false, "config_error", "/calibration/file: " + problem);
    }
    if (opt_.calibration_verifier) {
      // Release 1.3.0 (SRS-CAL-008): the signature first, so that an unsigned table is never
      // parsed.
      std::string sig;
      std::string sig_path = cfg.calibration.file + ".sig";
      std::string why;
      if (opt_.data_root) {  // CR-0048: the signature beside the table is confined too
        if (auto resolved = opt_.data_root->resolve(sig_path); resolved) {
          sig_path = resolved->string();
        } else {
          why = resolved.error();
        }
      }
      if (why.empty()) {
        why = read_small_file(sig_path, sig, 4096);
      }
      if (why.empty()) {
        why = opt_.calibration_verifier(text, sig).value_or("");
      }
      if (!why.empty()) {
        why = "signature: " + why;
        note(who, "configure", "rejected: calibration table " + cfg.calibration.file + ": " + why,
             false);
        return result(false, "config_error", "/calibration/file: " + why);
      }
    }
    auto parsed = config::parse_calibration(text);
    if (!parsed) {
      const std::string why = config::format_errors(parsed.error());
      note(who, "configure", "rejected: calibration table " + cfg.calibration.file + ": " + why, false);
      return result(false, "config_error", "/calibration/file: " + why);
    }
    if (parsed->info().scanner_serial != cfg.calibration.scanner_serial) {
      const std::string why = "the table was made for scanner \"" + parsed->info().scanner_serial +
                              "\", not \"" + cfg.calibration.scanner_serial + "\"";
      note(who, "configure", "rejected: " + why, false);
      return result(false, "config_error", "/calibration/scanner_serial: " + why);
    }
    // Both in YYYY-MM-DDTHH:MM:SS form: the first 19 characters compare as times.
    const std::string now = utc_now_iso8601().substr(0, 19) + "Z";
    if (parsed->info().valid_until_utc <= now) {
      const std::string why = "the table " + parsed->info().id + " version " +
                              std::to_string(parsed->info().version) + " was valid until " +
                              parsed->info().valid_until_utc + "; calibrate again";
      note(who, "configure", "rejected: " + why, false);
      return result(false, "config_error", "/calibration/file: " + why);
    }
    table = std::make_shared<const CalibrationTable>(std::move(*parsed));
  }
  // [/snippet:configure-calibration]
  config_ = cfg;
  config_->calibration.loaded = table;
  profile_ = profile;
  note(who, "configure",
       config::to_json(cfg).dump() + (table ? ", calibration " + config::to_json(*table).dump() : ""));
  (void)machine_.apply(AcqEvent::configure);
  return result(true);
}
// [/snippet:configure]

CommandResult AcquisitionService::start(std::string_view who) {
  const std::lock_guard lock{mu_};
  // configured implies a configuration; test both rather than rely on the invariant.
  if (machine_.state() != AcqState::configured || !config_) {
    note(who, "start", "rejected: " + IllegalTransition{machine_.state(), AcqEvent::start}.message(), false);
    return illegal(AcqEvent::start);
  }
  if (auto why = opt_.hardware ? opt_.hardware->not_ready() : std::nullopt) {
    note(who, "start", "hardware not ready: " + *why, false);
    return result(false, "device_error", "hardware not ready: " + *why);
  }
  const config::AcquisitionConfig& cfg = *config_;
  // CR-0048: the output directory again, because it may have been made, or replaced by a link,
  // since configure; the path is canonical already, so any change shows as a different result.
  if (opt_.data_root && !cfg.output.directory.empty()) {
    if (auto resolved = opt_.data_root->resolve(cfg.output.directory);
        !resolved || resolved->string() != cfg.output.directory) {
      const std::string why =
          std::string{confined_members[0]} + ": " +
          (resolved ? "\"" + cfg.output.directory + "\" is no longer the directory configured"
                    : resolved.error());
      note(who, "start", "rejected: " + why, false);
      return result(false, "config_error", why);
    }
  }
  // Fresh ports for every run: a detector's clock and counters start at zero.
  // The previous run's adapters are released first, because a device that
  // owns an exclusive resource cannot be opened twice: the UDP detector of
  // Chapter 9 holds its port. The previous run's counters go with them, also
  // when this start then fails.
  pipeline_.reset();  // first: it calls into the detector and the sink
  detector_.reset();
  sink_.reset();
  std::string error;
  if (!opt_.detector || !opt_.sink) {
    note(who, "start", "no detector or sink adapter", false);
    return result(false, "device_error", "no detector or sink adapter configured");
  }
  auto detector = opt_.detector(cfg, error);
  if (!detector) {
    note(who, "start", "device error: " + error, false);
    return result(false, "device_error", error);
  }
  auto sink = opt_.sink(cfg, error);
  if (!sink) {
    note(who, "start", "sink error: " + error, false);
    return result(false, "device_error", error);
  }
  detector_ = std::move(detector);
  sink_ = std::move(sink);
  // CR-0044: a port that detects a fault rings; one that cannot is polled, as before.
  (void)detector_->set_fault_listener([this] { ring_monitor(); });
  (void)sink_->set_fault_listener([this] { ring_monitor(); });
  PipelineConfig pc = config::to_pipeline_config(cfg);
  if (profile_) {
    pc.rt = *profile_;
  }
  pc.due_time_ns = detector_->due_times();
  DetectorPort* d = detector_.get();
  CoincidenceSinkPort* s = sink_.get();
  pipeline_ = std::make_unique<AcquisitionPipeline>(
      pc, [d](std::span<std::uint64_t> out) { return d->read(out); },
      [s](std::span<const Coincidence> c) { s->write(c); });
  ++run_id_;
  fault_.clear();
  run_started_utc_ = utc_now_iso8601();
  run_started_ = std::chrono::steady_clock::now();
  run_ended_set_ = false;
  snapshot_previous_.reset();
  snapshot_latest_.reset();
  // [snippet:start-sequence]
  // The pipeline first, the boards' triggers after it: data that arrives before anything reads
  // it is lost in a socket buffer. The monitor checks that the boards did it.
  pipeline_->start();
  drain_timeouts_ = 0;
  drain_by_.reset();
  clock_losses_noted_.clear();
  node_loss_.reset();
  if (opt_.hardware) {
    opt_.hardware->set_triggers(true);
    triggers_on_by_ = std::chrono::steady_clock::now() + opt_.trigger_timeout;
  }
  // [/snippet:start-sequence]
  take_latency_snapshot_locked();
  trace(TraceCode::run_begin, run_id_);
  note(who, "start", "run " + std::to_string(run_id_) + ", " + detector_->describe());
  (void)machine_.apply(AcqEvent::start);
  return result(true);
}

CommandResult AcquisitionService::stop(std::string_view who) {
  const std::lock_guard lock{mu_};
  if (machine_.state() != AcqState::running) {
    note(who, "stop", "rejected: " + IllegalTransition{machine_.state(), AcqEvent::stop}.message(), false);
    return illegal(AcqEvent::stop);
  }
  // [snippet:stop-sequence]
  // With boards: triggers off now, the pipeline later, once the boards have sent what their
  // FIFOs hold (the monitor watches for it). Stopping the pipeline first would drop the run's
  // last events in the socket and call the run complete.
  if (opt_.hardware) {
    triggers_off_locked();
    drain_by_ = std::chrono::steady_clock::now() + opt_.drain_timeout;
  } else {
    pipeline_->request_stop();  // the stages drain; the monitor sees them finish
  }
  // [/snippet:stop-sequence]
  note(who, "stop", "run " + std::to_string(run_id_));
  (void)machine_.apply(AcqEvent::stop);
  return result(true);
}

CommandResult AcquisitionService::reset(std::string_view who) {
  const std::lock_guard lock{mu_};
  if (!next_state(machine_.state(), AcqEvent::reset)) {
    note(who, "reset", "rejected: " + IllegalTransition{machine_.state(), AcqEvent::reset}.message(), false);
    return illegal(AcqEvent::reset);
  }
  if (pipeline_) {
    // After a fault the stages may still be draining; wait for them here,
    // so that idle really means "nothing is running".
    pipeline_->request_stop();
    pipeline_->wait();
  }
  triggers_off_locked();
  if (opt_.hardware && machine_.state() == AcqState::fault) {
    opt_.hardware->acknowledge();  // the operator has seen the fault (SRS-HW-005)
  }
  pipeline_.reset();
  detector_.reset();
  sink_.reset();
  config_.reset();
  profile_.reset();
  snapshot_previous_.reset();
  snapshot_latest_.reset();
  fault_.clear();
  note(who, "reset", "");
  (void)machine_.apply(AcqEvent::reset);
  return result(true);
}

void AcquisitionService::triggers_off_locked() {
  triggers_on_by_.reset();
  drain_by_.reset();
  if (opt_.hardware) {
    opt_.hardware->set_triggers(false);
  }
}

void AcquisitionService::enter_fault_locked(std::string reason, std::string_view who) {
  const AcqState s = machine_.state();
  triggers_off_locked();  // a run in fault takes no more data (SRS-HW-014)
  if (pipeline_ && (s == AcqState::running || s == AcqState::stopping)) {
    pipeline_->request_stop();  // stop taking data; reset() waits for the drain
    run_ended_ = std::chrono::steady_clock::now();
    run_ended_set_ = true;
  }
  fault_ = std::move(reason);
  const auto source = fault_.starts_with("detector:") ? FaultSource::detector
                      : fault_.starts_with("sink:")   ? FaultSource::sink
                      : fault_.starts_with("sort:")   ? FaultSource::sorter
                      : fault_.starts_with("hw:")     ? FaultSource::hardware
                                                      : FaultSource::other;
  trace(TraceCode::fault, run_id_, std::to_underlying(source));
  note(who, "fault", fault_, false);
  const bool had_run = pipeline_ && (s == AcqState::running || s == AcqState::stopping);
  (void)machine_.apply(AcqEvent::error);
  constexpr std::array<std::string_view, 5> sources{"other", "detector", "sink", "sorter",
                                                    "hardware"};
  events_->publish(EventKind::fault, json{{"source", sources.at(std::to_underlying(source))},
                                          {"fault", fault_},
                                          {"run_id", run_id_}});
  if (had_run) {
    publish_integrity_locked(status_locked()["integrity"]);  // a faulted run is incomplete
  }
}

void AcquisitionService::take_latency_snapshot_locked() {
  LatencySnapshot snap;
  snap.taken = std::chrono::steady_clock::now();
  for (std::size_t i = 0; i < num_stages; ++i) {
    snap.histograms[i] = snapshot_counts(pipeline_->stage_latency(static_cast<StageId>(i)));
  }
  snap.histograms[num_stages] = snapshot_counts(pipeline_->end_to_end_latency());
  snapshot_previous_ = std::move(snapshot_latest_);
  snapshot_latest_ = std::move(snap);
}

// [snippet:monitor]
void AcquisitionService::check_run_locked() {
  const AcqState s = machine_.state();
  // The boards are watched in every state: a fault while idle is reported at once, not when
  // the next run starts.
  if (auto f = opt_.hardware && s != AcqState::fault ? opt_.hardware->fault() : std::nullopt) {
    return enter_fault_locked("hw: " + *f, "service");
  }
  if (s != AcqState::running && s != AcqState::stopping) {
    return;
  }
  if (auto f = detector_ ? detector_->fault() : std::nullopt) {
    return enter_fault_locked("detector: " + *f, "service");
  }
  // [snippet:node-loss-check]
  // CR-0047: a readout node lost (ADR 0050). The run ends as a stop would end it, so that what
  // the other nodes delivered is drained and made durable; the fault comes after the sink closed.
  if (detector_ && !node_loss_) {
    const std::vector<NodeReport> reports = detector_->nodes();
    for (std::size_t n = 0; n < reports.size(); ++n) {
      if (reports[n].state == "lost") {
        begin_node_loss_locked(n, reports[n]);
        break;
      }
    }
  }
  // [/snippet:node-loss-check]
  if (auto f = sink_ ? sink_->fault() : std::nullopt) {
    return enter_fault_locked("sink: " + *f, "service");
  }
  if (pipeline_ && pipeline_->late_singles() > 0) {
    // The sorter cannot put these back in order, so coincidences may be
    // missing or wrong: stop instead of producing them silently (Chapter 1).
    return enter_fault_locked("sort: " + std::to_string(pipeline_->late_singles()) +
                                  " singles arrived out of time order",
                              "service");
  }
  // [snippet:board-sequence]
  const auto now = std::chrono::steady_clock::now();
  if (triggers_on_by_ && opt_.hardware) {
    if (opt_.hardware->triggers_are(true)) {
      triggers_on_by_.reset();
    } else if (now >= *triggers_on_by_) {
      return enter_fault_locked("hw: the boards did not switch their triggers on within " +
                                    std::to_string(opt_.trigger_timeout.count()) + " ms",
                                "service");
    }
  }
  if (drain_by_ && opt_.hardware) {
    const bool drained = opt_.hardware->drained();
    if (drained || now >= *drain_by_) {
      if (!drained) {
        ++drain_timeouts_;  // the run is incomplete: data was left on a board
        note("service", "drain_timeout",
             "run " + std::to_string(run_id_) + ": the boards still held data after " +
                 std::to_string(opt_.drain_timeout.count()) + " ms",
             false);
      }
      drain_by_.reset();
      pipeline_->request_stop();
    }
  }
  // [/snippet:board-sequence]
  // [snippet:clock-audit]
  // A board's clock that lost lock during the run (register map 1.3, RC-54): an audit event when
  // it happens, and the count in the integrity verdict. Only once the triggers are on: before,
  // the boards' counts may still be the previous run's.
  if (opt_.hardware && !triggers_on_by_) {
    const std::vector<HardwareBoard> boards = opt_.hardware->boards();
    clock_losses_noted_.resize(boards.size(), 0);
    for (std::size_t i = 0; i < boards.size(); ++i) {
      const std::uint32_t n = boards[i].clock_lock_losses.value_or(0);
      if (n > clock_losses_noted_[i]) {
        clock_losses_noted_[i] = n;
        note("service", "clock_lock_lost",
             "run " + std::to_string(run_id_) + ": board " + std::to_string(i) + " (slot " +
                 std::to_string(boards[i].slot) + ") lost its clock's lock, " + std::to_string(n) +
                 (n == 1 ? " time" : " times") + " this run",
             false);
      }
    }
  }
  // [/snippet:clock-audit]
  if (snapshot_latest_ && now - snapshot_latest_->taken >= opt_.interval_period) {
    take_latency_snapshot_locked();
  }
  if (pipeline_ && pipeline_->finished()) {
    pipeline_->wait();  // all stages are done: this only joins the threads
    triggers_off_locked();  // a run that ended on its own (a finite source)
    // The last write() has returned: the sink can make the run durable, with
    // the run's record (counters included) next to the data. A run whose data
    // did not reach stable storage ends in a fault.
    json record = status_locked();
    // [snippet:corrections-record]
    // What the corrections need besides the coincidences (Chapter 27); only in the record, since
    // the 18,432 counts would make every status report 150 KB longer.
    record["corrections"] = corrections_record(pipeline_->singles().snapshot(), pipeline_->config().sorter,
                                               pipeline_->sorter_stats());
    // [/snippet:corrections-record]
    if (auto e = sink_ ? sink_->close(record.dump()) : std::nullopt) {
      return enter_fault_locked("sink: " + *e, "service");
    }
    run_ended_ = std::chrono::steady_clock::now();
    run_ended_set_ = true;
    note("service", "run_ended", "run " + std::to_string(run_id_));
    trace(TraceCode::run_end, run_id_, record["integrity"]["complete"].get<bool>() ? 1U : 0U);
    // [snippet:incomplete]
    if (!record["integrity"]["complete"].get<bool>()) {
      std::string losses;
      for (const auto& l : record["integrity"]["losses"]) {
        losses += (losses.empty() ? "" : ", ") + l["counter"].get<std::string>() + " = " + l["count"].dump();
      }
      note("service", "data_incomplete", "run " + std::to_string(run_id_) + ": " + losses, false);
    }
    // [/snippet:incomplete]
    if (node_loss_) {
      // CR-0047: the data of the other nodes is durable, with a record that says the run is
      // incomplete and why; now the fault, which the operator acknowledges with reset. It
      // publishes the verdict before the state.
      return enter_fault_locked("node " + node_loss_->name + " lost", "service");
    }
    publish_integrity_locked(record["integrity"]);  // before the state: a waiter has it first
    (void)machine_.apply(AcqEvent::drained);
  }
}

// [snippet:node-loss]
void AcquisitionService::begin_node_loss_locked(std::size_t node, const NodeReport& report) {
  NodeLoss loss;
  loss.node = node;
  loss.name = config_ && node < config_->topology.nodes.size() ? config_->topology.nodes[node].name
                                                               : "#" + std::to_string(node);
  loss.t_last_ps = report.last_ps;
  if (report.last_ps && config_) {
    // A coincidence whose earlier single is at or before this time was formed with every node's
    // singles: its partners, prompt or delayed, are at most window + delay later.
    loss.complete_until_ps =
        *report.last_ps - (config_->sorter.window_ps + config_->sorter.delay_ps);
  }
  node_loss_ = loss;
  const std::string at =
      loss.t_last_ps ? std::to_string(*loss.t_last_ps) + " ps" : "no time (it delivered nothing)";
  const std::string until =
      loss.complete_until_ps ? std::to_string(*loss.complete_until_ps) + " ps" : "no time";
  note("service", "node_lost",
       "run " + std::to_string(run_id_) + ": node " + loss.name + " lost, last delivered at " + at +
           "; the run's coincidences are complete until " + until,
       false);
  events_->publish(EventKind::node,
                   json{{"run_id", run_id_},
                        {"node", node},
                        {"name", loss.name},
                        {"state", "lost"},
                        {"t_last_ps", loss.t_last_ps ? json(*loss.t_last_ps) : json(nullptr)},
                        {"complete_until_ps",
                         loss.complete_until_ps ? json(*loss.complete_until_ps) : json(nullptr)}});
  if (sink_ && loss.t_last_ps && config_) {
    const auto timeout_us = static_cast<std::int32_t>(config_->topology.loss_timeout_ms * 1'000);
    sink_->note_node_lost(static_cast<std::uint8_t>(node), Picoseconds{*loss.t_last_ps},
                          timeout_us);
  }
  // As stop() does: with boards, triggers off and the pipeline after their drain; else now.
  if (machine_.state() == AcqState::running) {
    if (opt_.hardware) {
      triggers_off_locked();
      drain_by_ = std::chrono::steady_clock::now() + opt_.drain_timeout;
    } else {
      pipeline_->request_stop();
    }
    (void)machine_.apply(AcqEvent::stop);
  }
}
// [/snippet:node-loss]

// [snippet:nodes-status]
// CR-0047: each readout node of a topology of several, with what its detector reports; the
// lost node with its last delivered time and the time up to which the run is complete.
json AcquisitionService::nodes_json_locked() const {
  if (!config_ || config_->topology.nodes.size() < 2) {
    return nullptr;
  }
  const std::vector<NodeReport> reports =
      detector_ ? detector_->nodes() : std::vector<NodeReport>{};
  const json topology = config::to_json(*config_)["topology"]["nodes"];
  json nodes = json::array();
  for (std::size_t n = 0; n < config_->topology.nodes.size(); ++n) {
    json j{{"name", config_->topology.nodes[n].name}, {"blocks", topology[n]["blocks"]}};
    if (n < reports.size()) {
      const NodeReport& r = reports[n];
      j["state"] = r.state;
      j["singles"] = r.singles;
      j["foreign_singles"] = r.foreign_singles;
      j["after_loss"] = r.after_loss;
      j["last_ps"] = r.last_ps ? json(*r.last_ps) : json(nullptr);
    } else {
      j["state"] = pipeline_ ? "delivering" : "idle";
    }
    if (node_loss_ && node_loss_->node == n) {
      j["state"] = "lost";
      j["t_last_ps"] = node_loss_->t_last_ps ? json(*node_loss_->t_last_ps) : json(nullptr);
      j["complete_until_ps"] =
          node_loss_->complete_until_ps ? json(*node_loss_->complete_until_ps) : json(nullptr);
    }
    nodes.push_back(std::move(j));
  }
  return nodes;
}
// [/snippet:nodes-status]

void AcquisitionService::monitor(const std::stop_token& st) {
  while (!st.stop_requested()) {
    {
      const std::lock_guard lock{mu_};
      check_run_locked();
    }
    heartbeat_->beat();  // Chapter 25: a pass that never ends stops it
    // CR-0044: a port's ring ends the wait at once; without one, the next poll is a period away.
    std::unique_lock lock{wait_mu_};
    wait_cv_.wait_for(lock, st, opt_.monitor_period, [this] { return monitor_rung_; });
    monitor_rung_ = false;
  }
}
// [/snippet:monitor]

bool AcquisitionService::wait_for(AcqState s, std::chrono::milliseconds timeout) const {
  std::unique_lock lock{wait_mu_};
  return wait_cv_.wait_for(lock, timeout, [&] { return observed_.load() == s; });
}

json AcquisitionService::status() const {
  const std::lock_guard lock{mu_};
  return status_locked();
}

json AcquisitionService::status_locked() const {
  json j;
  j["state"] = std::string{to_string(machine_.state())};
  j["run_id"] = run_id_;
  j["fault"] = fault_.empty() ? json(nullptr) : json(fault_);
  j["config"] = config_ ? config::to_json(*config_) : json(nullptr);
  j["detector"] = detector_ ? json(detector_->describe()) : json(nullptr);
  if (detector_) {
    json counters = json::object();
    for (const auto& c : detector_->counters()) {
      counters[c.name] = c.value;
    }
    j["detector_counters"] = std::move(counters);
  }
  j["sink"] = sink_ ? json(sink_->describe()) : json(nullptr);
  if (sink_) {
    json counters = json::object();
    for (const auto& c : sink_->counters()) {
      counters[c.name] = c.value;
    }
    j["sink_counters"] = std::move(counters);
  }
  if (pipeline_) {
    const auto end = run_ended_set_ ? run_ended_ : std::chrono::steady_clock::now();
    j["run"] = {{"started_utc", run_started_utc_},
                {"elapsed_s", std::chrono::duration<double>(end - run_started_).count()}};
    json stages = json::array();
    for (const StageSnapshot& st : pipeline_->stats()) {
      stages.push_back({{"name", st.name},
                        {"in", st.items_in},
                        {"out", st.items_out},
                        {"dropped", st.items_dropped},
                        {"filtered", st.items_filtered},
                        {"batches", st.batches}});
      if (st.name == std::string_view{"decode"}) {
        stages.back()["markers"] = pipeline_->markers();  // 2.5: time markers, not singles
      }
    }
    j["stages"] = std::move(stages);
    json lat;
    for (std::size_t i = 0; i < num_stages; ++i) {
      lat[std::string{pipeline_->stats()[i].name}] = latency_json(pipeline_->stage_latency(static_cast<StageId>(i)));
    }
    lat["end_to_end"] = latency_json(pipeline_->end_to_end_latency());
    j["latency_ns"] = std::move(lat);
    j["late_singles"] = pipeline_->late_singles();
    const SorterStats so = pipeline_->sorter_stats();
    j["sorter_counters"] = {{"singles_in", so.singles_in},
                            {"energy_rejected", so.energy_rejected},
                            {"out_of_order", so.out_of_order},
                            {"singles_alone", so.singles_alone},
                            {"pair_windows", so.pair_windows},
                            {"multiple_windows", so.multiple_windows},
                            {"singles_in_multiples", so.singles_in_multiples},
                            {"geometry_rejected", so.geometry_rejected},
                            {"prompts", so.prompts},
                            {"prompts_from_multiples", so.prompts_from_multiples},
                            {"delayed", so.delayed}};
    if (snapshot_previous_ && snapshot_latest_) {
      // The last completed interval: between the two most recent snapshots.
      json recent;
      recent["interval_s"] = std::chrono::duration<double>(snapshot_latest_->taken - snapshot_previous_->taken).count();
      for (std::size_t i = 0; i <= num_stages; ++i) {
        const LatencyHistogram& h = i < num_stages ? pipeline_->stage_latency(static_cast<StageId>(i))
                                                   : pipeline_->end_to_end_latency();
        const std::string name = i < num_stages ? std::string{pipeline_->stats()[i].name} : "end_to_end";
        recent[name] = interval_json(h, snapshot_previous_->histograms[i], snapshot_latest_->histograms[i]);
      }
      j["recent_latency_ns"] = std::move(recent);
    }
  }
  j["hardware"] = opt_.hardware ? hardware_json(*opt_.hardware) : json(nullptr);  // 2.2: Chapter 22
  if (opt_.hardware) {
    j["hardware"]["drain_timeouts"] = drain_timeouts_;  // 2.3: Chapter 24
  }
  j["calibration"] = calibration_json_locked();  // 2.4: Chapter 26
  j["timing"] = timing_json_locked();            // 3.1: Chapter 38
  j["nodes"] = nodes_json_locked();              // 4.0: CR-0047
  j["integrity"] = assess_integrity(j);  // risk control RC-01
  return j;
}

// [snippet:calibration-status]
// The table in use and, during and after a run, each block's photopeak: how many calibrated
// singles fell between 430 and 590 keV and their mean, and the blocks whose mean is further
// from 511 keV than the tolerance once they have enough singles to say so (SRS-CAL-006).
json AcquisitionService::calibration_json_locked() const {
  if (!config_) {
    return nullptr;
  }
  const auto& table = config_->calibration.loaded;
  json j = table ? config::to_json(*table) : json{{"id", "identity"}};
  j["drift_tolerance_percent"] = config_->calibration.drift_tolerance_percent;
  if (!pipeline_) {
    return j;
  }
  constexpr std::uint64_t enough = 1'000;
  constexpr double peak_kev = 511.0;
  const double tolerance = config_->calibration.drift_tolerance_percent / 100.0;
  json blocks = json::array();
  json drifted = json::array();
  const auto snap = pipeline_->photopeak().snapshot();
  for (std::size_t b = 0; b < snap.size(); ++b) {
    blocks.push_back({{"singles", snap[b].singles}, {"mean_kev", snap[b].mean_kev}});
    if (snap[b].singles >= enough && std::abs(snap[b].mean_kev - peak_kev) > tolerance * peak_kev) {
      drifted.push_back(b);
    }
  }
  j["photopeak"] = {{"window_kev", {PhotopeakMonitor::window_lo_kev, PhotopeakMonitor::window_hi_kev}},
                    {"blocks", std::move(blocks)},
                    {"drifted_blocks", std::move(drifted)}};
  return j;
}
// [/snippet:calibration-status]

// [snippet:timing-status]
// The time base monitor's latest evaluation (SRS-TIM-004): its settings, each block's clock offset
// against the run's first intervals with its level, and the blocks at alarm. Null before the first
// configuration; without a run, the settings only.
json AcquisitionService::timing_json_locked() const {
  if (!config_) {
    return nullptr;
  }
  const auto& m = config_->timing_monitor;
  json j{{"interval_s", m.interval_s},
         {"warning_ps", m.warning_ps},
         {"alarm_ps", m.alarm_ps},
         {"significance", m.significance}};
  if (!pipeline_) {
    return j;
  }
  const TimingSnapshot snap = pipeline_->timing().snapshot();
  json blocks = json::array();
  json alarm_blocks = json::array();
  for (std::size_t b = 0; b < snap.blocks.size(); ++b) {
    const TimingBlock& k = snap.blocks[b];
    blocks.push_back(
        {{"level", to_string(k.level)},
         {"offset_ps", k.offset_ps},
         {"sigma_ps", k.sigma_ps},
         {"worst_ps", k.worst_ps},
         {"alarm_intervals", k.alarm_intervals},
         {"first_alarm_s", k.first_alarm_ps < 0
                               ? json(nullptr)
                               : json(static_cast<double>(k.first_alarm_ps) * 1e-12)}});
    if (k.alarm_intervals > 0) {
      alarm_blocks.push_back(b);
    }
  }
  j["intervals"] = snap.intervals;
  j["baseline_done"] = snap.baseline_done;
  j["level"] = to_string(snap.level);
  j["pairs"] = snap.pairs;
  j["groups"] = snap.groups;
  j["chi2_per_dof"] = snap.chi2_per_dof;
  j["alarm_intervals"] = snap.alarm_intervals;
  j["alarm_blocks"] = std::move(alarm_blocks);
  j["blocks"] = std::move(blocks);
  return j;
}
// [/snippet:timing-status]

}  // namespace minidaq::control
