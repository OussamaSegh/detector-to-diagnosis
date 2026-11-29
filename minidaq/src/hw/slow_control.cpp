// SPDX-License-Identifier: MIT
#include "minidaq/hw/slow_control.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <utility>

#include "minidaq/core/flight_recorder.hpp"
#include "minidaq/hw/feb_regs.hpp"

namespace minidaq::hw {

const char* to_string(BoardState s) noexcept {
  switch (s) {
    case BoardState::off:
      return "off";
    case BoardState::ramping:
      return "ramping";
    case BoardState::ready:
      return "ready";
    case BoardState::fault:
      return "fault";
  }
  return "unknown";
}

const char* to_string(TempLevel l) noexcept {
  switch (l) {
    case TempLevel::normal:
      return "normal";
    case TempLevel::warning:
      return "warning";
    case TempLevel::alarm:
      return "alarm";
  }
  return "unknown";
}

namespace {

// A number with `digits` decimals, for the messages of faults.
std::string fixed(double v, int digits) {
  std::array<char, 32> buf{};
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg)
  (void)std::snprintf(buf.data(), buf.size(), "%.*f", digits, v);
  return buf.data();
}

std::string where(const HwError& e) {
  std::array<char, 64> buf{};
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg)
  (void)std::snprintf(buf.data(), buf.size(), " (%s at 0x%03X)",
                      std::string{to_string(e.code)}.c_str(), static_cast<unsigned>(e.address));
  return buf.data();
}

}  // namespace

SlowControl::SlowControl(const SlowControlSettings& settings,
                         const std::vector<RegisterBus*>& boards)
    : settings_{settings} {
  boards_.reserve(boards.size());
  for (std::size_t i = 0; i < boards.size(); ++i) {
    Board b{boards[i], {}, false, 0, std::nullopt};
    b.s.index = i;
    boards_.push_back(std::move(b));
  }
  published_.reserve(boards_.size());
  for (const auto& b : boards_) {
    published_.push_back(b.s);
  }
}

SlowControl::~SlowControl() { stop(); }

void SlowControl::latch(Board& b, HwFaultCause cause, std::string why) {
  if (b.s.state == BoardState::fault) {
    return;
  }
  b.s.state = BoardState::fault;
  b.s.fault = std::move(why);
  b.configured = false;
  b.ready_deadline_ns.reset();
  b.s.triggers = false;
  b.s.fifo_empty = false;
  latched_ = true;
  trace(TraceCode::hw_fault, b.s.index, std::to_underlying(cause));
  // The fail-safe state of a SiPM is unbiased, and a board in fault sends no data: bias and
  // triggers off in one write. Best effort: a board that does not answer cannot be told, and
  // its own protection is all that is left.
  (void)write<feb::Control>(*b.bus, 0);
}

// [snippet:step-board]
void SlowControl::step_board(Board& b, std::int64_t now_ns) {
  auto& s = b.s;
  if (s.state == BoardState::fault) {
    if (auto t = read_field<feb::Temperature::CelsiusQ7>(*b.bus)) {
      s.temperature_c =
          feb::Temperature::CelsiusQ7::get_signed(*t) / 128.0;  // for the display only
    }
    return;
  }
  // One failed access, a read or a write, makes the whole cycle of this board fail; a run of
  // them latches a fault. Only a cycle whose every access succeeded ends the run (MDQ-PR-044).
  const auto failed_cycle = [&](const HwError& e) {
    ++s.failed_accesses;
    if (++b.consecutive_failures >= settings_.max_failed_cycles) {
      latch(b, HwFaultCause::no_answer,
            "no answer in " + std::to_string(b.consecutive_failures) + " cycles" + where(e));
    }
  };
  // Read everything first.
  std::optional<HwError> failed;
  auto rd = [&](std::uint32_t address) -> std::uint32_t {
    if (failed) {
      return 0;
    }
    auto v = b.bus->read32(address);
    if (!v) {
      failed = v.error();
      return 0;
    }
    return *v;
  };
  const std::uint32_t id = rd(feb::BoardId::address);
  const std::uint32_t fw = rd(feb::FwVersion::address);
  const std::uint32_t temp = rd(feb::Temperature::address);
  const std::uint32_t status = rd(feb::Status::address);
  const std::uint32_t errors = rd(feb::ErrorFlags::address);
  const std::uint32_t fifo = rd(feb::FifoLevel::address);
  const std::uint32_t monitor = rd(feb::BiasMonitor::address);
  const std::uint32_t current = rd(feb::BiasCurrent::address);
  if (failed) {
    failed_cycle(*failed);
    return;
  }
  if (feb::BoardId::Magic::get(id) != 0x4D51) {
    std::array<char, 96> buf{};
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg)
    (void)std::snprintf(buf.data(), buf.size(), "board identity 0x%08X is not a front-end board%s",
                        id, id == 0xFFFF'FFFFU ? " (all ones: the device may have gone)" : "");
    latch(b, HwFaultCause::identity, buf.data());
    return;
  }
  s.slot = feb::BoardId::Slot::get(id);
  // [snippet:firmware-check]
  // Every cycle, not once: a board can be swapped or reflashed while the software runs. A
  // register map from another major version may put other meanings at the same addresses, so
  // nothing else of this board is believed.
  const std::uint32_t major = feb::FwVersion::Major::get(fw);
  const std::uint32_t minor = feb::FwVersion::Minor::get(fw);
  s.firmware = std::to_string(major) + "." + std::to_string(minor) + "." +
               std::to_string(feb::FwVersion::Patch::get(fw));
  if (major != settings_.firmware_major || minor < settings_.firmware_min_minor) {
    latch(b, HwFaultCause::firmware,
          "firmware " + s.firmware + " is not supported: this software needs " +
              std::to_string(settings_.firmware_major) + "." +
              std::to_string(settings_.firmware_min_minor) + " or a later " +
              std::to_string(settings_.firmware_major) + ".x");
    return;
  }
  // [/snippet:firmware-check]
  s.temperature_c = feb::Temperature::CelsiusQ7::get_signed(temp) / 128.0;
  s.monitor_mv = feb::BiasMonitor::Millivolts::get(monitor);
  s.current_ua = feb::BiasCurrent::Microamps::get(current);

  // Temperature: a warning with hysteresis, an alarm that latches, a reading not believed.
  const double t = s.temperature_c;
  if (t < settings_.temp_min_c) {
    latch(b, HwFaultCause::temperature,
          "temperature " + fixed(t, 2) + " C is below " + fixed(settings_.temp_min_c, 1) +
              " C: the sensor is not believed");
    return;
  }
  if (t >= settings_.temp_alarm_c) {
    s.temp_level = TempLevel::alarm;
    latch(b, HwFaultCause::temperature,
          "temperature " + fixed(t, 2) + " C is at or above the alarm limit " +
              fixed(settings_.temp_alarm_c, 1) + " C");
    return;
  }
  if (t >= settings_.temp_warning_c) {
    s.temp_level = TempLevel::warning;
  } else if (t < settings_.temp_warning_c - settings_.temp_hysteresis_c) {
    s.temp_level = TempLevel::normal;
  }
  // The board's own findings.
  if (feb::Status::Overtemp::get(status) != 0 || feb::ErrorFlags::OvertempTrip::get(errors) != 0) {
    latch(b, HwFaultCause::board_overtemp, "the board switched its bias off for overtemperature");
    return;
  }
  if (feb::ErrorFlags::Overcurrent::get(errors) != 0) {  // its own sensor, faster than ours
    latch(b, HwFaultCause::overcurrent,
          "the board switched its bias off for overcurrent (" + fixed(s.current_ua, 0) +
              " uA measured, limit " + fixed(settings_.max_current_ua, 0) + " uA)");
    return;
  }
  if (s.current_ua > settings_.max_current_ua) {
    latch(b, HwFaultCause::overcurrent,
          "bias current " + fixed(s.current_ua, 0) + " uA is above the limit " +
              fixed(settings_.max_current_ua, 0) + " uA");
    return;
  }
  if (feb::Status::BiasFault::get(status) != 0) {
    latch(b, HwFaultCause::supply,
          "the bias supply cannot hold the setpoint: " + fixed(s.monitor_mv / 1000.0, 3) +
              " V measured, " + fixed(s.setpoint_mv / 1000.0, 3) + " V set");
    return;
  }

  // [snippet:triggers]
  // The output FIFO, and the triggers the service asked for. An overflow is a loss of data, not
  // a fault of the board: it is counted for the run's integrity and cleared. An overflow from
  // before the triggers go on belongs to no run.
  s.fifo_words = feb::FifoLevel::Words::get(fifo);
  s.fifo_empty = feb::Status::FifoEmpty::get(status) != 0;
  const bool triggers = triggers_wanted_.load();
  if (feb::ErrorFlags::FifoOverflow::get(errors) != 0) {
    if (s.triggers || !triggers) {
      ++s.fifo_overflows;
    }
    (void)clear<feb::ErrorFlags>(*b.bus, feb::ErrorFlags::FifoOverflow::mask);
  }
  // Register map 1.2: the time markers go on with the triggers (Chapter 24, CR-0026).
  const bool map_1_2 = major > 1 || minor >= 3;
  const bool markers = map_1_2 && triggers && settings_.marker_interval_us > 0;
  if (triggers != s.triggers && markers) {
    if (const auto w = write<feb::MarkerInterval>(*b.bus, settings_.marker_interval_us); !w) {
      failed_cycle(w.error);
      return;
    }
    if (const auto w = write_field<feb::Control::MarkerEnable>(*b.bus, 1U); !w) {
      failed_cycle(w.error);
      return;
    }
    s.markers = true;
  }
  if (triggers != s.triggers) {
    if (const auto w = write_field<feb::Control::TriggerEnable>(*b.bus, triggers ? 1U : 0U); !w) {
      failed_cycle(w.error);
      return;
    }
    s.triggers = triggers;
    if (triggers) {
      s.fifo_overflows = 0;
    } else {
      // The status was read before this write: what the FIFO holds after it is not known
      // until the next cycle reads it again.
      s.fifo_empty = false;
    }
  }
  if (map_1_2) {
    // What the board has sent since the triggers went on; after a drain, the run's total, which
    // the integrity verdict compares with the datagrams the link accounted for (SRS-HW-016).
    auto sent = b.bus->read32(feb::DatagramsSent::address);
    if (!sent) {
      failed_cycle(sent.error());
      return;
    }
    s.datagrams_sent = feb::DatagramsSent::Count::get(*sent);
  } else {
    s.datagrams_sent.reset();
    s.markers = false;
  }
  // [/snippet:triggers]
  // [snippet:clock-status]
  // Register map 1.3 (Chapter 38, CR-0031): the board's sampling clock. Read after the triggers
  // are switched, so that the count of lock losses is the run's from the first cycle of the run.
  if (major > 1 || minor >= 4) {
    auto clock = b.bus->read32(feb::ClockStatus::address);
    if (!clock) {
      failed_cycle(clock.error());
      return;
    }
    s.clock_locked = feb::ClockStatus::PllLocked::get(*clock) != 0;
    s.clock_lock_losses = feb::ClockStatus::LockLosses::get(*clock);
  } else {
    s.clock_locked.reset();
    s.clock_lock_losses.reset();
  }
  // [/snippet:clock-status]

  // The bias for this temperature, inside the limits; the setpoint is written before the
  // supply is enabled, so that it never drives an old value.
  s.target_mv = settings_.law.bias_mv(t);
  const double wanted = std::clamp(s.target_mv, settings_.bias_min_mv, settings_.bias_max_mv);
  s.at_limit = wanted != s.target_mv;
  const auto code = static_cast<std::uint32_t>(std::lround(wanted));
  if (!b.configured) {
    HwStatus w = write<feb::BiasRampRate>(*b.bus, settings_.ramp_mv_per_s);
    if (w) {
      w = write<feb::BiasSetpoint>(*b.bus, code);
    }
    if (w) {
      w = write_field<feb::Control::BiasEnable>(*b.bus, 1);
    }
    if (!w) {
      failed_cycle(w.error);
      return;
    }
    b.configured = true;
    s.setpoint_mv = code;
  } else if (std::abs(wanted - s.setpoint_mv) >= settings_.update_step_mv) {
    if (const auto w = write<feb::BiasSetpoint>(*b.bus, code); !w) {
      failed_cycle(w.error);
      return;
    }
    s.setpoint_mv = code;
  }
  b.consecutive_failures = 0;  // every access of this cycle succeeded

  // Ready, ramping, or late: a supply that has not reached its setpoint by the time the ramp
  // needs plus a grace period has failed, whatever its status says.
  if (feb::Status::BiasReady::get(status) != 0 &&
      std::abs(s.monitor_mv - s.setpoint_mv) <= settings_.readback_tolerance_mv) {
    s.state = BoardState::ready;
    b.ready_deadline_ns.reset();
    return;
  }
  s.state = BoardState::ramping;
  if (!b.ready_deadline_ns) {
    const double ramp_s =
        std::abs(s.setpoint_mv - s.monitor_mv) / std::max(1.0, double(settings_.ramp_mv_per_s));
    b.ready_deadline_ns = now_ns + static_cast<std::int64_t>(ramp_s * 1e9) +
                          std::chrono::nanoseconds{settings_.readback_grace}.count();
  }
  if (now_ns > *b.ready_deadline_ns) {
    latch(b, HwFaultCause::not_reached,
          "the bias did not reach the setpoint in time: " + fixed(s.monitor_mv / 1000.0, 3) +
              " V measured, " + fixed(s.setpoint_mv / 1000.0, 3) + " V set");
  }
}
// [/snippet:step-board]

void SlowControl::step(std::int64_t now_ns) {
  if (const std::uint64_t ack = ack_requested_.load(); ack != ack_done_) {
    ack_done_ = ack;
    for (auto& b : boards_) {
      if (b.s.state == BoardState::fault) {
        b.s.state = BoardState::off;
        b.s.fault.clear();
        b.s.temp_level = TempLevel::normal;
        b.consecutive_failures = 0;
        b.ready_deadline_ns.reset();
        // Clear the board's sticky errors, or the next cycle would latch them again.
        (void)clear<feb::ErrorFlags>(
            *b.bus, feb::ErrorFlags::Overcurrent::mask | feb::ErrorFlags::OvertempTrip::mask);
      }
    }
  }
  for (auto& b : boards_) {
    step_board(b, now_ns);
  }
  cycles_.fetch_add(1, std::memory_order_relaxed);
  heartbeat_->beat();
  {
    const std::lock_guard lock{mu_};
    for (std::size_t i = 0; i < boards_.size(); ++i) {
      published_[i] = boards_[i].s;
    }
    published_ack_ = ack_done_;
  }
  if (std::exchange(latched_, false)) {
    const std::lock_guard lock{listener_mu_};  // after mu_: the listener may read fault()
    if (listener_) {
      listener_();
    }
  }
}

void SlowControl::set_fault_listener(std::function<void()> listener) {
  const std::lock_guard lock{listener_mu_};
  listener_ = std::move(listener);
}

void SlowControl::start(Clock clock, std::function<void()> before_each) {
  stop();
  thread_ = std::jthread{[this, clock = std::move(clock),
                          before_each = std::move(before_each)](const std::stop_token& st) {
    auto next = std::chrono::steady_clock::now();
    while (!st.stop_requested()) {
      if (before_each) {
        before_each();
      }
      step(clock());
      next += settings_.period;
      std::unique_lock lock{wake_mu_};
      // Wakes early on stop, and for set_triggers(): a run should not wait a whole period.
      if (wake_cv_.wait_until(lock, st, next, [this] { return wake_; })) {
        next = std::chrono::steady_clock::now();
      }
      wake_ = false;
    }
  }};
}

void SlowControl::set_triggers(bool on) {
  triggers_wanted_.store(on);
  {
    const std::lock_guard lock{wake_mu_};
    wake_ = true;
  }
  wake_cv_.notify_all();
}

bool SlowControl::triggers_are(bool on) const {
  const std::lock_guard lock{mu_};
  return cycles_.load(std::memory_order_relaxed) > 0 &&
         std::ranges::all_of(published_, [on](const BoardSnapshot& s) {
           return s.state != BoardState::fault && s.triggers == on;
         });
}

bool SlowControl::drained() const {
  const std::lock_guard lock{mu_};
  return cycles_.load(std::memory_order_relaxed) > 0 &&
         std::ranges::all_of(published_, [](const BoardSnapshot& s) {
           return s.state != BoardState::fault && !s.triggers && s.fifo_empty;
         });
}

void SlowControl::stop() {
  if (thread_.joinable()) {
    thread_.request_stop();
    thread_.join();
  }
}

void SlowControl::power_down() {
  for (auto& b : boards_) {
    (void)write<feb::Control>(*b.bus, 0);  // bias and triggers off
    b.configured = false;
  }
}

std::vector<BoardSnapshot> SlowControl::snapshot() const {
  const std::lock_guard lock{mu_};
  return published_;
}

std::optional<std::string> SlowControl::fault() const {
  const std::lock_guard lock{mu_};
  if (published_ack_ != ack_requested_.load()) {
    return std::nullopt;
  }
  for (const auto& s : published_) {
    if (s.state == BoardState::fault) {
      return "board " + std::to_string(s.index) + " (slot " + std::to_string(s.slot) +
             "): " + s.fault;
    }
  }
  return std::nullopt;
}

std::optional<std::string> SlowControl::not_ready() const {
  if (auto f = fault()) {
    return f;
  }
  const std::lock_guard lock{mu_};
  if (cycles_.load(std::memory_order_relaxed) == 0) {
    return std::string{"the slow control has not run yet"};
  }
  if (published_ack_ != ack_requested_.load()) {
    return std::string{"an acknowledgment waits for the next cycle"};
  }
  for (const auto& s : published_) {
    if (s.state != BoardState::ready) {
      return "board " + std::to_string(s.index) + " (slot " + std::to_string(s.slot) + ") is " +
             to_string(s.state);
    }
    // A clock that is not locked stamps times that drift against the other boards' (RC-54).
    if (s.clock_locked == false) {
      return "board " + std::to_string(s.index) + " (slot " + std::to_string(s.slot) +
             ") has no locked clock";
    }
  }
  return std::nullopt;
}

void SlowControl::acknowledge() { ack_requested_.fetch_add(1); }

}  // namespace minidaq::hw
