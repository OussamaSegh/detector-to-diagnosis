// SPDX-License-Identifier: MIT
// MiniDAQ - slow control of the front-end boards (Chapter 22).
//
// A SiPM's gain is proportional to its overvoltage, the bias above its breakdown voltage, and
// the breakdown voltage rises with temperature (34 mV/C for the SiPM this book models, at an
// overvoltage of 2.7 V: 1.3% of gain per degree). A detector whose temperature drifts by 5 C
// under a fixed bias moves its 511 keV photopeak by about 6%, and the energy window of the
// coincidence sorter then cuts a different share of the events. The slow control keeps the
// overvoltage constant: every cycle it reads each board's temperature and sets its bias to
// V_bd(T) + V_ov, inside fixed limits.
//
// It is also the part of the software that watches the hardware. It raises a warning, and above
// a second limit an alarm, for temperature; it compares the bias the board measures with the
// setpoint; it counts accesses that fail. Any of these that persists latches a fault on that
// board, switches its bias off when the board still answers (the fail-safe state of a SiPM is
// unbiased), and stays latched until an operator acknowledges it and the cause has gone. The
// acquisition service reads the faults and stops a run (fault source "hw").
//
// Since Chapter 24 it also checks that each board runs firmware this software was written for
// (the interface control document, docs/hw/icd-feb.md), switches the boards' triggers on and
// off when the service asks, and reports what each board's output FIFO holds and how often it
// overflowed, so that the service can end a run only once the boards have sent everything.
//
// Since Chapter 38 (register map 1.3, firmware 1.4) it reads each board's clock status every
// cycle: a board whose phase-locked loop is not locked keeps an acquisition from starting, and
// the loop's lock losses since the triggers went on are reported for the run's integrity
// (risk control RC-54). A lost lock is not a fault of the board: its bias stays on.
//
// One thread writes the boards' state (the cycle, step()); any thread reads a copy of it.
#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "minidaq/hw/register.hpp"
#include "minidaq/rt/health.hpp"

namespace minidaq::hw {

// [snippet:settings]
struct BiasLaw {
  double vbd_25c_mv = 38'000.0;  // breakdown voltage at 25 C
  double vbd_mv_per_c = 34.0;    // its temperature coefficient
  double overvoltage_mv = 2'700.0;
  // The bias that keeps the overvoltage at temperature t.
  [[nodiscard]] double bias_mv(double t_c) const noexcept {
    return vbd_25c_mv + vbd_mv_per_c * (t_c - 25.0) + overvoltage_mv;
  }
};

struct SlowControlSettings {
  BiasLaw law;
  double bias_min_mv = 36'000.0;  // never set a bias outside these limits,
  double bias_max_mv = 43'000.0;  // whatever the temperature says
  std::uint32_t ramp_mv_per_s = 1'000;
  double update_step_mv = 5.0;  // write a new setpoint only when the target moved this much
  double temp_warning_c = 35.0;
  double temp_alarm_c = 40.0;  // fault: bias off
  double temp_hysteresis_c = 1.0;
  double temp_min_c = 5.0;  // below: the sensor is not believed (fault)
  double readback_tolerance_mv = 100.0;
  std::chrono::milliseconds readback_grace{2'000};  // beyond the ramp's own duration
  double max_current_ua = 500.0;
  int max_failed_cycles = 3;  // consecutive cycles with a failed access: fault
  std::chrono::milliseconds period{100};
  // The firmware this software supports (docs/hw/icd-feb.md): the same major version, and at
  // least this minor version.
  std::uint32_t firmware_major = 1;
  std::uint32_t firmware_min_minor = 2;
  // Register map 1.2 (firmware 1.3 and later, Chapter 24): the time between two time markers
  // that the boards send while their triggers are on; 0 sends none.
  std::uint32_t marker_interval_us = 100;
};
// [/snippet:settings]

enum class BoardState : std::uint8_t { off, ramping, ready, fault };
// Why a board's fault latched; the flight recorder's hw_fault event carries it.
enum class HwFaultCause : std::uint8_t {
  no_answer = 1,
  identity,
  temperature,
  board_overtemp,
  overcurrent,
  supply,
  not_reached,
  firmware,
};
enum class TempLevel : std::uint8_t { normal, warning, alarm };
[[nodiscard]] const char* to_string(BoardState s) noexcept;
[[nodiscard]] const char* to_string(TempLevel l) noexcept;

struct BoardSnapshot {
  std::size_t index = 0;
  std::uint32_t slot = 0;
  BoardState state = BoardState::off;
  TempLevel temp_level = TempLevel::normal;
  double temperature_c = 0;
  double target_mv = 0;    // V_bd(T) + V_ov
  double setpoint_mv = 0;  // what the board was told, after the limits
  double monitor_mv = 0;   // what it measures
  double current_ua = 0;
  bool at_limit = false;  // the target was outside the limits
  std::string fault;      // empty unless state == fault
  std::uint64_t failed_accesses = 0;
  std::string firmware;     // "1.2.0", as the board reports it
  bool triggers = false;    // TRIGGER_ENABLE, as this software last set it
  bool fifo_empty = false;  // false also when not known
  std::uint32_t fifo_words = 0;
  std::uint64_t fifo_overflows = 0;  // overflows seen since the triggers were last switched on
  // Register map 1.2 (Chapter 24); a board with older firmware has neither.
  bool markers = false;                         // MARKER_ENABLE, as this software last set it
  std::optional<std::uint32_t> datagrams_sent;  // DATAGRAMS_SENT, read in the last good cycle
  // Register map 1.3 (Chapter 38); a board with older firmware has neither.
  std::optional<bool> clock_locked;                // CLOCK_STATUS.PLL_LOCKED
  std::optional<std::uint32_t> clock_lock_losses;  // since the triggers were last switched on
};

class SlowControl {
 public:
  // The buses must outlive the SlowControl. Board i is boards[i].
  SlowControl(const SlowControlSettings& settings, const std::vector<RegisterBus*>& boards);
  ~SlowControl();
  SlowControl(const SlowControl&) = delete;
  SlowControl& operator=(const SlowControl&) = delete;
  SlowControl(SlowControl&&) = delete;
  SlowControl& operator=(SlowControl&&) = delete;

  // One cycle over every board, at time now_ns (monotonic). Tests call it directly.
  void step(std::int64_t now_ns);
  // A thread that calls step() every period until stop() or destruction; before_each, if
  // given, runs on that thread before every cycle (a simulation updates its sensors there).
  using Clock = std::function<std::int64_t()>;
  void start(Clock clock, std::function<void()> before_each = {});
  void stop();
  // Switches every board's bias off, best effort; for shutdown, after stop().
  void power_down();

  [[nodiscard]] std::vector<BoardSnapshot> snapshot() const;
  // The first board's fault, "board 1 (slot 3): ...", or empty. Empty too while an
  // acknowledgment waits for its cycle: the fault it acknowledged is not reported again.
  [[nodiscard]] std::optional<std::string> fault() const;
  // Why an acquisition may not start now (a board not ready, a fault, an acknowledgment not yet
  // processed), or empty.
  [[nodiscard]] std::optional<std::string> not_ready() const;
  // Asks the next cycle to clear every latched fault and power the board up again; a fault whose
  // cause remains latches again in that cycle.
  void acknowledge();
  // CR-0044: called from the cycle's thread after a cycle in which a board's fault latched, once
  // fault() reports it; under the SlowControl's listener mutex, so that set_fault_listener({})
  // returns once no call is in progress. The listener must not call back into this object.
  void set_fault_listener(std::function<void()> listener);
  // [snippet:trigger-api]
  // Asks the next cycle, which starts at once, to switch every board's triggers on or off.
  void set_triggers(bool on);
  // Whether the last cycle left every board's triggers as `on`.
  [[nodiscard]] bool triggers_are(bool on) const;
  // Whether the last cycle found every board with its triggers off and its output FIFO empty.
  [[nodiscard]] bool drained() const;
  // [/snippet:trigger-api]
  [[nodiscard]] std::uint64_t cycles() const noexcept {
    return cycles_.load(std::memory_order_relaxed);
  }
  [[nodiscard]] const SlowControlSettings& settings() const noexcept { return settings_; }
  // Beats at the end of every cycle (Chapter 25): a cycle that hangs, in a register read that
  // never returns for example, stops it.
  [[nodiscard]] std::shared_ptr<const rt::Heartbeat> heartbeat() const noexcept {
    return heartbeat_;
  }

 private:
  struct Board {
    RegisterBus* bus = nullptr;
    BoardSnapshot s;
    bool configured = false;  // ramp rate, setpoint and enable written since the last fault
    int consecutive_failures = 0;
    std::optional<std::int64_t> ready_deadline_ns;  // set when the board stops being ready
  };
  void step_board(Board& b, std::int64_t now_ns);
  void latch(Board& b, HwFaultCause cause, std::string why);

  SlowControlSettings settings_;
  std::vector<Board> boards_;  // the cycle's own state: only step() touches it
  mutable std::mutex mu_;
  std::vector<BoardSnapshot> published_;  // a copy for readers, under mu_
  std::uint64_t published_ack_ = 0;       // the acknowledgments that copy has seen, under mu_
  std::atomic<std::uint64_t> ack_requested_{0};
  std::uint64_t ack_done_ = 0;  // the cycle's own
  std::atomic<std::uint64_t> cycles_{0};
  std::shared_ptr<rt::Heartbeat> heartbeat_ = std::make_shared<rt::Heartbeat>();
  std::atomic<bool> triggers_wanted_{false};
  // Wakes the cycle's thread before its period is over (set_triggers).
  std::mutex wake_mu_;
  std::condition_variable_any wake_cv_;
  bool wake_ = false;  // under wake_mu_
  std::mutex listener_mu_;
  std::function<void()> listener_;  // under listener_mu_
  bool latched_ = false;            // the cycle's own: a fault latched in this step()
  std::jthread thread_;
};

}  // namespace minidaq::hw
