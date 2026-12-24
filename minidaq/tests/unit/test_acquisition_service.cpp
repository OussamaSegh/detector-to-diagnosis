// SPDX-License-Identifier: MIT
// The acquisition service with simulated ports: the whole control flow is
// tested without hardware, which is what the ports are for.
#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "eventually.hpp"
#include "minidaq/control/acquisition_service.hpp"
#include "minidaq/control/adapters.hpp"
#include "minidaq/control/build.hpp"
#include "minidaq/core/geometry.hpp"
#include "minidaq/format/packed_single.hpp"
#include "minidaq/sim/synthetic_source.hpp"
#include "traced.hpp"

using namespace minidaq;
using namespace minidaq::control;
using namespace std::chrono_literals;

namespace {

// A detector that delivers synthetic words as fast as it is asked, and can be
// told to fail. Shared state lives in a Script the test keeps.
struct Script {
  std::atomic<bool> fail{false};
  std::atomic<std::uint64_t> words{0};
  std::atomic<int> created{0};
  std::atomic<std::uint64_t> lost{0};  // reported as the link's packets_lost
};

class ScriptedDetector final : public DetectorPort {
 public:
  explicit ScriptedDetector(Script& s) : script_{s}, gen_{sim::SyntheticConfig{}} {
    script_.created.fetch_add(1);
  }
  std::size_t read(std::span<std::uint64_t> out) override {
    const std::size_t n = gen_.generate(out.first(std::min<std::size_t>(out.size(), 1024)));
    script_.words.fetch_add(n);
    return n;
  }
  [[nodiscard]] std::optional<std::string> fault() const override {
    return script_.fail.load() ? std::optional<std::string>{"link down"} : std::nullopt;
  }
  [[nodiscard]] std::string describe() const override { return "scripted"; }
  [[nodiscard]] std::vector<DetectorCounter> counters() const override {
    return {{"packets_lost", script_.lost.load()}};
  }

 private:
  Script& script_;
  sim::SyntheticSource gen_;
};

struct Audit {
  std::mutex mu;
  std::vector<AuditRecord> records;
  AuditSink sink() {
    return [this](const AuditRecord& r) {
      const std::lock_guard lock{mu};
      records.push_back(r);
    };
  }
  bool contains(std::string_view action, std::string_view detail_part) {
    const std::lock_guard lock{mu};
    for (const auto& r : records) {
      if (r.action == action && r.detail.find(detail_part) != std::string::npos) {
        return true;
      }
    }
    return false;
  }
};

ServiceOptions options(Script& s, Audit* audit = nullptr) {
  ServiceOptions o = with_default_adapters();
  o.detector = [&s](const config::AcquisitionConfig&, std::string&) {
    return std::make_unique<ScriptedDetector>(s);
  };
  if (audit != nullptr) {
    o.audit = audit->sink();
  }
  o.monitor_period = 5ms;
  return o;
}

config::AcquisitionConfig small() {
  config::AcquisitionConfig c;
  c.pipeline.batch_size = 512;
  c.pipeline.batches_per_channel = 8;
  return c;
}

}  // namespace

TEST(AcquisitionService, FullLifecycleWithConservation) {
  // REQ: SRS-CTL-010
  Script script;
  Audit audit;
  AcquisitionService svc{options(script, &audit)};
  EXPECT_EQ(svc.state(), AcqState::idle);
  ASSERT_TRUE(svc.configure(small(), "test").ok);
  ASSERT_TRUE(svc.start("test").ok);
  EXPECT_EQ(svc.state(), AcqState::running);
  while (script.words.load() < 200'000) {
    std::this_thread::sleep_for(1ms);  // sleep: poll
  }
  const auto r = svc.stop("test");
  ASSERT_TRUE(r.ok);
  EXPECT_TRUE(r.state == AcqState::stopping || r.state == AcqState::configured);
  ASSERT_TRUE(svc.wait_for(AcqState::configured, test_support::patience)) << to_string(svc.state());

  const auto st = svc.status();
  EXPECT_EQ(st["state"], "configured");
  EXPECT_EQ(st["run_id"], 1);
  const auto& stages = st["stages"];
  ASSERT_EQ(stages.size(), 5U);
  EXPECT_EQ(stages[0]["in"].get<std::uint64_t>(), script.words.load())
      << "every word read is counted";
  EXPECT_EQ(stages[1]["in"], stages[0]["out"]);
  EXPECT_EQ(stages[4]["in"], stages[3]["out"]) << "everything paired was written";
  EXPECT_GT(st["latency_ns"]["end_to_end"]["count"].get<std::uint64_t>(), 0U);
  EXPECT_TRUE(audit.contains("transition", "running -> stopping (stop)"));
  EXPECT_TRUE(audit.contains("transition", "stopping -> configured (drained)"));
}

TEST(AcquisitionService, AFiniteRunEndsByItself) {
  Script script;
  AcquisitionService svc{options(script)};
  auto c = small();
  c.source.rate_hz = 1e6;
  c.source.stop_after_s = 0.05;  // 50,000 words
  ASSERT_TRUE(svc.configure(c, "test").ok);
  ASSERT_TRUE(svc.start("test").ok);
  ASSERT_TRUE(svc.wait_for(AcqState::configured, test_support::patience));
  EXPECT_EQ(svc.status()["stages"][0]["out"], 50'000);
  // A second run gets fresh ports.
  ASSERT_TRUE(svc.start("test").ok);
  ASSERT_TRUE(svc.wait_for(AcqState::configured, test_support::patience));
  EXPECT_EQ(script.created.load(), 2);
  EXPECT_EQ(svc.status()["run_id"], 2);
}

TEST(AcquisitionService, IllegalCommandsChangeNothing) {
  // REQ: SRS-CTL-001
  Script script;
  Audit audit;
  AcquisitionService svc{options(script, &audit)};
  auto r = svc.start("test");
  EXPECT_FALSE(r.ok);
  EXPECT_EQ(r.code, "illegal_transition");
  EXPECT_EQ(r.message, "cannot start in state idle");
  EXPECT_EQ(svc.state(), AcqState::idle);
  ASSERT_TRUE(svc.configure(small(), "test").ok);
  ASSERT_TRUE(svc.start("test").ok);
  EXPECT_EQ(svc.configure(small(), "test").code, "illegal_transition")
      << "no reconfiguring a running acquisition";
  EXPECT_EQ(svc.reset("test").code, "illegal_transition") << "reset does not abort a run";
  EXPECT_EQ(svc.state(), AcqState::running);
  EXPECT_TRUE(audit.contains("configure", "rejected: cannot configure in state running"));
  ASSERT_TRUE(svc.stop("test").ok);
  ASSERT_TRUE(svc.wait_for(AcqState::configured, test_support::patience));
  ASSERT_TRUE(svc.reset("test").ok);
  EXPECT_EQ(svc.state(), AcqState::idle);
  EXPECT_TRUE(svc.status()["config"].is_null());
}

TEST(AcquisitionService, DetectorFaultStopsTheRunAndNeedsAReset) {
  // REQ: SRS-CTL-011, SRS-DIAG-004
  const std::uint64_t began = test_support::trace_clock_ns();
  Script script;
  AcquisitionService svc{options(script)};
  ASSERT_TRUE(svc.configure(small(), "test").ok);
  ASSERT_TRUE(svc.start("test").ok);
  ASSERT_TRUE(test_support::eventually([&] { return script.words.load() > 0; }))
      << "the run is under way";
  script.fail = true;
  ASSERT_TRUE(svc.wait_for(AcqState::fault, test_support::patience));
  const auto st = svc.status();
  EXPECT_EQ(st["fault"], "detector: link down");
  const auto faults = test_support::traced_since(began, TraceCode::fault);
  ASSERT_EQ(faults.size(), 1U);
  EXPECT_EQ(faults[0].a, st["run_id"].get<std::uint64_t>());
  EXPECT_EQ(faults[0].b, static_cast<std::uint64_t>(FaultSource::detector));
  EXPECT_EQ(svc.start("test").code, "illegal_transition");
  EXPECT_EQ(svc.configure(small(), "test").code, "illegal_transition");
  script.fail = false;
  ASSERT_TRUE(svc.reset("test").ok);  // waits for the pipeline to drain
  EXPECT_EQ(svc.state(), AcqState::idle);
  EXPECT_TRUE(svc.status()["fault"].is_null());
  ASSERT_TRUE(svc.configure(small(), "test").ok);
  ASSERT_TRUE(svc.start("test").ok) << "recovered";
}

namespace {

// A detector that delivers nothing and fails when told to; with `rings`, it rings the service's
// listener as a port that detects its fault on its own thread does (CR-0044).
struct Bell {
  bool rings = true;
  std::atomic<bool> fail{false};
  FaultBell bell;
  void fail_now() {
    fail = true;
    bell.ring();
  }
};

class BellDetector final : public DetectorPort {
 public:
  explicit BellDetector(Bell& b) : b_{b} {}
  ~BellDetector() override { b_.bell.set({}); }
  BellDetector(const BellDetector&) = delete;
  BellDetector& operator=(const BellDetector&) = delete;
  BellDetector(BellDetector&&) = delete;
  BellDetector& operator=(BellDetector&&) = delete;
  std::size_t read(std::span<std::uint64_t> /*out*/) override { return 0; }
  [[nodiscard]] std::optional<std::string> fault() const override {
    return b_.fail.load() ? std::optional<std::string>{"link down"} : std::nullopt;
  }
  bool set_fault_listener(std::function<void()> listener) override {
    if (!b_.rings) {
      return false;
    }
    b_.bell.set(std::move(listener));
    return true;
  }
  [[nodiscard]] std::string describe() const override { return "bell"; }

 private:
  Bell& b_;
};

ServiceOptions bell_options(Bell& b, std::chrono::milliseconds period) {
  ServiceOptions o = with_default_adapters();
  o.detector = [&b](const config::AcquisitionConfig&, std::string&) {
    return std::make_unique<BellDetector>(b);
  };
  o.monitor_period = period;
  return o;
}

}  // namespace

// [snippet:signalled-fault-test]
TEST(AcquisitionService, ASignalledFaultStopsTheRunWithoutWaitingForThePoll) {
  // REQ: SRS-CTL-011, SRS-CTL-014
  // MDQ-PR-006: with a monitor period of 10 s, only the port's ring can stop the run in time.
  Bell bell;
  AcquisitionService svc{bell_options(bell, 10s)};
  ASSERT_TRUE(svc.configure(small(), "test").ok);
#if defined(MINIDAQ_SANITIZED)
  constexpr int repeats = 100;  // ThreadSanitizer checks the locks; it slows every one of them
#else
  constexpr int repeats = 1'000;
#endif
  std::vector<double> ms;
  ms.reserve(repeats);
  for (int i = 0; i < repeats; ++i) {
    ASSERT_TRUE(svc.start("test").ok);
    bell.fail = false;
    // clock: measure (the reaction time, the test's result)
    const auto rung = std::chrono::steady_clock::now();
    bell.fail_now();
    ASSERT_TRUE(svc.wait_for(AcqState::fault, 1s)) << "repeat " << i << ": the poll is 10 s away";
    // clock: measure
    const auto took = std::chrono::steady_clock::now() - rung;
    ms.push_back(std::chrono::duration<double, std::milli>(took).count());
    ASSERT_EQ(svc.status()["fault"], "detector: link down");
    bell.fail = false;
    ASSERT_TRUE(svc.reset("test").ok);
    ASSERT_TRUE(svc.configure(small(), "test").ok);
  }
  std::ranges::sort(ms);
  const double p99 = ms[static_cast<std::size_t>(repeats * 99 / 100)];
  RecordProperty("p99_ms", std::to_string(p99));
  RecordProperty("max_ms", std::to_string(ms.back()));
#if !defined(MINIDAQ_SANITIZED)
  EXPECT_LT(p99, 5.0) << "SRS-CTL-011: within 5 ms of the port's report; max " << ms.back()
                      << " ms";
#endif
  EXPECT_LT(ms.back(), 100.0) << "no repeat waited for a poll (10 s)";
}
// [/snippet:signalled-fault-test]

TEST(AcquisitionService, AFaultOfAPortThatCannotSignalIsFoundAtTheNextPoll) {
  // REQ: SRS-CTL-011
  Bell bell;
  bell.rings = false;  // a port written before 4.0, or one whose faults are only polled
  AcquisitionService svc{bell_options(bell, 1s)};
  // The monitor's first pass, which comes when its thread has started; the next is 1 s later.
  ASSERT_TRUE(test_support::eventually([&] { return svc.heartbeat()->last().has_value(); }));
  ASSERT_TRUE(svc.configure(small(), "test").ok);
  ASSERT_TRUE(svc.start("test").ok);
  bell.fail_now();  // rings nothing: the port gave no listener a place
  EXPECT_FALSE(svc.wait_for(AcqState::fault, 100ms)) << "found at the poll, not before";
  EXPECT_TRUE(svc.wait_for(AcqState::fault, 2s)) << "within one monitor period";
  EXPECT_EQ(svc.status()["fault"], "detector: link down");
}

TEST(AcquisitionService, PublishesItsStateFaultAndVerdictInOrder) {
  // REQ: SRS-CTL-024, SRS-CTL-011
  Bell bell;
  AcquisitionService svc{bell_options(bell, 1s)};
  auto sub = svc.subscribe({EventKind::state, EventKind::fault, EventKind::integrity}, {});
  EXPECT_EQ(sub.snapshot["state"], "idle");
  EXPECT_TRUE(sub.snapshot["fault"].is_null());
  ASSERT_TRUE(svc.configure(small(), "test").ok);
  ASSERT_TRUE(svc.start("test").ok);
  bell.fail_now();
  ASSERT_TRUE(svc.wait_for(AcqState::fault, 1s));
  // The state is observed before its event is published, and the fault and the verdict follow
  // under the same lock: status() returns once they are all on the bus.
  (void)svc.status();
  const auto events = sub.subscription->take();
  std::vector<std::string> seen;
  std::uint64_t seq = sub.seq;
  for (const auto& e : events) {
    EXPECT_GT(e.seq, seq) << "increasing";
    seq = e.seq;
    seen.push_back(e.kind + (e.kind == "state" ? ":" + e.body["state"].get<std::string>() : ""));
  }
  const std::vector<std::string> want{"state:configured", "state:running", "state:fault", "fault",
                                      "integrity"};
  EXPECT_EQ(seen, want);
  EXPECT_EQ(events[3].body["source"], "detector");
  EXPECT_EQ(events[4].body["integrity"]["complete"], false) << "a faulted run is incomplete";
  EXPECT_EQ(events[1].body["run_id"], 1);
}

TEST(AcquisitionService, DeviceErrorAtStartKeepsTheConfiguration) {
  ServiceOptions o = with_default_adapters();
  o.detector = [](const config::AcquisitionConfig&,
                  std::string& err) -> std::unique_ptr<DetectorPort> {
    err = "no detector on /dev/fake0";
    return nullptr;
  };
  AcquisitionService svc{o};
  ASSERT_TRUE(svc.configure(small(), "test").ok);
  const auto r = svc.start("test");
  EXPECT_FALSE(r.ok);
  EXPECT_EQ(r.code, "device_error");
  EXPECT_EQ(r.message, "no detector on /dev/fake0");
  EXPECT_EQ(svc.state(), AcqState::configured);
}

TEST(AcquisitionService, MissingRealTimeProfileIsAConfigurationError) {
  Script script;
  AcquisitionService svc{options(script)};
  auto c = small();
  c.rt_profile_file = "/nonexistent/rt.conf";
  const auto r = svc.configure(c, "test");
  EXPECT_FALSE(r.ok);
  EXPECT_EQ(r.code, "config_error");
  EXPECT_EQ(svc.state(), AcqState::idle);
  c.rt_profile_file = MINIDAQ_SOURCE_DIR "/minidaq/profiles/default.conf";
  EXPECT_TRUE(svc.configure(c, "test").ok);
}

TEST(AcquisitionService, OnlyTheProductRefusesTheFsyncPolicyNone) {
  // REQ: SRS-PLT-013
  // The refusal at configure needs a product build: test_product_system.py runs it there.
  EXPECT_FALSE(accepts_fsync_policy("none", true));
  EXPECT_TRUE(accepts_fsync_policy("close", true));
  EXPECT_TRUE(accepts_fsync_policy("interval", true));
  EXPECT_TRUE(accepts_fsync_policy("none", false)) << "a development build measures with it";
}

TEST(AcquisitionService, DestructionStopsARunningAcquisition) {
  Script script;
  {
    AcquisitionService svc{options(script)};
    ASSERT_TRUE(svc.configure(small(), "test").ok);
    ASSERT_TRUE(svc.start("test").ok);
    ASSERT_TRUE(test_support::eventually([&] { return script.words.load() > 0; }));
  }  // must not hang
  EXPECT_GT(script.words.load(), 0U);
}

TEST(AcquisitionService, DefaultAdaptersRunAtTheConfiguredRate) {
  AcquisitionService svc{with_default_adapters()};
  auto c = small();
  c.source.rate_hz = 2e6;
  c.source.stop_after_s = 0.1;
  ASSERT_TRUE(svc.configure(c, "test").ok);
  ASSERT_TRUE(svc.start("test").ok);
  ASSERT_TRUE(svc.wait_for(AcqState::configured, test_support::patience));
  const auto st = svc.status();
  EXPECT_EQ(st["stages"][0]["out"], 200'000);
  EXPECT_GE(st["run"]["elapsed_s"].get<double>(), 0.09) << "paced at 2 M/s";
  EXPECT_EQ(st["sink"], "counting sink (discards data)");
}

namespace {

// Two full batches, the second older than the first: the sorter sees time go
// backwards across batches, which it cannot repair.
class BackwardsDetector final : public DetectorPort {
 public:
  std::size_t read(std::span<std::uint64_t> out) override {
    if (reads_ >= 2 || out.size() < 512) {
      return 0;
    }
    const std::uint64_t base = reads_ == 0 ? 1'000'000 : 0;
    for (std::size_t i = 0; i < 512; ++i) {
      out[i] = packed::pack(packed::Fields{static_cast<std::uint32_t>(i), 1022, base + 100 * i});
    }
    ++reads_;
    return 512;
  }
  [[nodiscard]] std::string describe() const override { return "backwards"; }

 private:
  int reads_ = 0;
};

}  // namespace

TEST(AcquisitionService, OutOfOrderSinglesAreAFault) {
  // REQ: SRS-CTL-012
  ServiceOptions o = with_default_adapters();
  o.detector = [](const config::AcquisitionConfig&, std::string&) {
    return std::make_unique<BackwardsDetector>();
  };
  o.monitor_period = 5ms;
  AcquisitionService svc{o};
  ASSERT_TRUE(svc.configure(small(), "test").ok);
  ASSERT_TRUE(svc.start("test").ok);
  ASSERT_TRUE(svc.wait_for(AcqState::fault, test_support::patience)) << to_string(svc.state());
  const auto st = svc.status();
  EXPECT_EQ(st["fault"], "sort: 512 singles arrived out of time order");
  EXPECT_EQ(st["late_singles"], 512);
  ASSERT_TRUE(st.contains("sorter_counters")) << "the sorter's counters are part of the status";
  EXPECT_TRUE(st["sorter_counters"].contains("out_of_order"));
}

// [snippet:effectiveness]
TEST(AcquisitionService, ALossMakesTheRunIncomplete) {
  // REQ: SRS-CTL-030, SRS-CTL-031
  Script script;
  Audit audit;
  AcquisitionService svc{options(script, &audit)};
  auto c = small();
  c.source.rate_hz = 1e6;
  c.source.stop_after_s = 0.02;
  ASSERT_TRUE(svc.configure(c, "test").ok);
  ASSERT_TRUE(svc.start("test").ok);
  ASSERT_TRUE(svc.wait_for(AcqState::configured, test_support::patience));
  EXPECT_EQ(svc.status()["integrity"]["complete"], true) << "a clean run is complete";
  EXPECT_FALSE(audit.contains("data_incomplete", ""));

  script.lost = 3;  // the link loses three packets in the second run; the run ends normally
  ASSERT_TRUE(svc.start("test").ok);
  ASSERT_TRUE(svc.wait_for(AcqState::configured, test_support::patience));
  const auto st = svc.status();
  EXPECT_TRUE(st["fault"].is_null()) << "a loss is not a fault: the run ends normally";
  EXPECT_EQ(st["integrity"]["complete"], false);
  ASSERT_EQ(st["integrity"]["losses"].size(), 1U);
  EXPECT_EQ(st["integrity"]["losses"][0]["counter"], "/detector_counters/packets_lost");
  EXPECT_TRUE(audit.contains("data_incomplete", "run 2: /detector_counters/packets_lost = 3"));
}
// [/snippet:effectiveness]

TEST(AcquisitionService, StatusReportsTheLastIntervalSeparately) {
  Script script;
  auto o = options(script);
  o.interval_period = 30ms;
  AcquisitionService svc{o};
  ASSERT_TRUE(svc.configure(small(), "test").ok);
  // clock: measure (a delay can only skip the first check)
  const auto t0 = std::chrono::steady_clock::now();
  ASSERT_TRUE(svc.start("test").ok);
  const bool early = svc.status().contains("recent_latency_ns");
  // clock: measure
  if (std::chrono::steady_clock::now() - t0 < o.interval_period) {
    EXPECT_FALSE(early)
        << "no complete interval yet";  // only checkable if this thread was not delayed
  }
  // Wait for an interval that holds a part of the run's data, however long the machine takes.
  nlohmann::json st;
  ASSERT_TRUE(test_support::eventually([&] {
    st = svc.status();
    if (!st.contains("recent_latency_ns")) {
      return false;
    }
    const auto in_interval = st["recent_latency_ns"]["decode"]["count"].get<std::uint64_t>();
    return in_interval > 0 &&
           in_interval < st["latency_ns"]["decode"]["count"].get<std::uint64_t>();
  })) << st.dump(2);
  // clock: measure (compared with the interval of the same run)
  const double since_start =
      std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  const double interval_s = st["recent_latency_ns"]["interval_s"].get<double>();
  EXPECT_GE(interval_s, 0.025);
  EXPECT_LT(interval_s, since_start) << "an interval, not the whole run";
  ASSERT_TRUE(svc.stop("test").ok);
}

TEST(AcquisitionService, ASinkThatCannotCloseEndsTheRunInAFault) {
  // REQ: SRS-CTL-013
  // Chapter 12: the data of a run must reach stable storage before the run
  // counts as complete; a failure at the end is a fault, not a clean stop.
  struct FailingClose final : CoincidenceSinkPort {
    void write(std::span<const Coincidence>) override {}
    std::optional<std::string> close(std::string_view /*run_record*/) override {
      return "fsync /data: Input/output error";
    }
    [[nodiscard]] std::string describe() const override { return "failing close"; }
  };
  Script script;
  auto o = options(script);
  o.sink = [](const config::AcquisitionConfig&, std::string&) {
    return std::make_unique<FailingClose>();
  };
  AcquisitionService svc{o};
  auto c = small();
  c.source.rate_hz = 1e6;
  c.source.stop_after_s = 0.01;
  ASSERT_TRUE(svc.configure(c, "test").ok);
  ASSERT_TRUE(svc.start("test").ok);
  ASSERT_TRUE(svc.wait_for(AcqState::fault, test_support::patience)) << to_string(svc.state());
  EXPECT_EQ(svc.status()["fault"], "sink: fsync /data: Input/output error");
}

TEST(AcquisitionService, WithoutAdaptersStartIsADeviceError) {
  AcquisitionService svc;  // ports only: nothing to read from or write to
  ASSERT_TRUE(svc.configure(small(), "test").ok);
  const auto r = svc.start("test");
  EXPECT_EQ(r.code, "device_error");
  EXPECT_EQ(svc.state(), AcqState::configured);
}

TEST(AcquisitionService, ProfilePathMustBeASmallRegularFile) {
  // The rt_profile path arrives from a control client: untrusted input.
  Script script;
  AcquisitionService svc{options(script)};
  auto c = small();
  for (const char* path : {"/dev/zero", "/tmp", "/nonexistent/rt.conf"}) {
    c.rt_profile_file = path;
    const auto r = svc.configure(c, "test");
    EXPECT_EQ(r.code, "config_error") << path;
    EXPECT_EQ(svc.state(), AcqState::idle);
  }
  c.rt_profile_file = "/dev/zero";
  EXPECT_NE(svc.configure(c, "test").message.find("not a regular file"), std::string::npos);
  // A regular file one byte over the limit of 64 KiB.
  const std::string big = ::testing::TempDir() + "minidaq_big_rt_profile.conf";
  {
    std::ofstream f{big, std::ios::binary | std::ios::trunc};
    f << std::string(std::size_t{64} * 1024 + 1, '#');
  }
  c.rt_profile_file = big;
  const auto r = svc.configure(c, "test");
  EXPECT_EQ(r.code, "config_error");
  EXPECT_NE(r.message.find("larger than 64 KiB"), std::string::npos) << r.message;
  EXPECT_EQ(svc.state(), AcqState::idle);
  std::remove(big.c_str());
}

TEST(AcquisitionService, ReportsTheTimeBaseOfEachBlock) {
  // REQ: SRS-TIM-004
  AcquisitionService svc{with_default_adapters()};
  EXPECT_TRUE(svc.status()["timing"].is_null()) << "nothing configured";
  config::AcquisitionConfig c;
  c.source.rate_hz = 2e6;
  c.source.stop_after_s = 0.6;
  c.timing_monitor.interval_s = 0.1;
  ASSERT_TRUE(svc.configure(c, "test").ok);
  EXPECT_EQ(svc.status()["timing"]["alarm_ps"], 250.0);
  EXPECT_FALSE(svc.status()["timing"].contains("blocks")) << "no run yet";
  ASSERT_TRUE(svc.start("test").ok);
  ASSERT_TRUE(svc.wait_for(AcqState::configured, test_support::patience));
  const auto st = svc.status();
  const auto& t = st["timing"];
  ASSERT_EQ(t["blocks"].size(), ScannerGeometry::num_blocks) << t.dump();
  EXPECT_GE(t["intervals"].get<std::uint64_t>(), 5U);
  EXPECT_EQ(t["baseline_done"], true);
  // The synthetic source pairs each crystal with the opposite one of its ring: 36 groups of two
  // blocks, every block observed, and a healthy run raises no alarm.
  EXPECT_EQ(t["groups"], 36);
  EXPECT_EQ(t["level"], "normal") << t.dump();
  EXPECT_EQ(t["alarm_intervals"], 0);
  EXPECT_TRUE(t["alarm_blocks"].empty());
  for (const auto& b : t["blocks"]) {
    EXPECT_EQ(b["level"], "normal");
    EXPECT_TRUE(b["first_alarm_s"].is_null());
  }
  EXPECT_EQ(st["integrity"]["complete"], true) << st["integrity"].dump();
}

namespace {

// CR-0047: a detector of two readout nodes whose second node can be declared lost, as the node
// merge declares it, and a sink that records what the service asks of it.
struct NodeScript {
  std::atomic<bool> lose{false};
  std::atomic<bool> west_silent{false};  // the second node has delivered nothing
  std::atomic<std::uint64_t> words{0};
};

class TwoNodeDetector final : public DetectorPort {
 public:
  explicit TwoNodeDetector(NodeScript& s) : script_{s}, gen_{sim::SyntheticConfig{}} {}
  std::size_t read(std::span<std::uint64_t> out) override {
    const std::size_t n = gen_.generate(out.first(std::min<std::size_t>(out.size(), 1024)));
    script_.words.fetch_add(n);
    return n;
  }
  [[nodiscard]] std::string describe() const override { return "two nodes"; }
  [[nodiscard]] std::vector<NodeReport> nodes() const override {
    std::vector<NodeReport> r(2);
    r[0].state = "delivering";
    r[0].singles = 1'000;
    r[0].last_ps = 9'000'000;
    r[1].state = script_.lose.load() ? "lost" : "delivering";
    if (script_.west_silent.load()) {
      r[1].singles = 0;
      r[1].last_ps = std::nullopt;
    } else {
      r[1].singles = 900;
      r[1].last_ps = 5'000'000;
    }
    return r;
  }

 private:
  NodeScript& script_;
  sim::SyntheticSource gen_;
};

struct SinkLog {
  std::mutex mu;
  int closes = 0;
  std::string record;
  std::vector<std::pair<std::uint8_t, std::int64_t>> lost;  // node, t_last in ps
};

class LoggingSink final : public CoincidenceSinkPort {
 public:
  explicit LoggingSink(SinkLog& l) : log_{l} {}
  void write(std::span<const Coincidence> /*batch*/) override {}
  std::optional<std::string> close(std::string_view run_record) override {
    const std::lock_guard lock{log_.mu};
    ++log_.closes;
    log_.record = std::string{run_record};
    return std::nullopt;
  }
  void note_node_lost(std::uint8_t node, Picoseconds t_last, std::int32_t /*value*/) override {
    const std::lock_guard lock{log_.mu};
    log_.lost.emplace_back(node, t_last.count());
  }
  [[nodiscard]] std::string describe() const override { return "logging"; }

 private:
  SinkLog& log_;
};

// Boards whose output FIFOs empty when the test says so (review of release 3.0.0, MDQ-PR-134):
// the service's side of the boards, with nothing behind it.
struct BoardScript {
  std::atomic<bool> triggers{false};
  std::atomic<bool> fifo_empty{true};
  std::atomic<int> switched_off{0};
};

class ScriptedBoards final : public HardwarePort {
 public:
  explicit ScriptedBoards(BoardScript& s) : script_{s} {}
  [[nodiscard]] std::optional<std::string> not_ready() const override { return std::nullopt; }
  [[nodiscard]] std::optional<std::string> fault() const override { return std::nullopt; }
  void acknowledge() override {}
  [[nodiscard]] std::vector<HardwareBoard> boards() const override { return {}; }
  [[nodiscard]] std::string describe() const override { return "scripted boards"; }
  void set_triggers(bool on) override {
    if (!on && script_.triggers.load()) {
      script_.switched_off.fetch_add(1);
    }
    script_.triggers = on;
  }
  [[nodiscard]] bool triggers_are(bool on) const override { return script_.triggers.load() == on; }
  [[nodiscard]] bool drained() const override {
    return !script_.triggers.load() && script_.fifo_empty.load();
  }

 private:
  BoardScript& script_;
};

config::AcquisitionConfig two_nodes() {
  config::AcquisitionConfig c = small();
  c.topology.nodes.assign(2, config::ReadoutNode{});
  c.topology.nodes[0].name = "east";
  c.topology.nodes[1].name = "west";
  for (std::uint32_t b = 0; b < ScannerGeometry::num_blocks; ++b) {
    c.topology.nodes[b < ScannerGeometry::num_blocks / 2 ? 0 : 1].blocks.push_back(b);
  }
  return c;
}

}  // namespace

// [snippet:node-loss-test]
TEST(AcquisitionService, ALostNodeEndsTheRunWithItsDataClosedIncompleteAndThenAFault) {
  // REQ: SRS-CTL-045, SRS-CTL-035, SRS-CTL-030
  NodeScript script;
  SinkLog log;
  Audit audit;
  ServiceOptions o = with_default_adapters();
  o.detector = [&script](const config::AcquisitionConfig&, std::string&) {
    return std::make_unique<TwoNodeDetector>(script);
  };
  o.sink = [&log](const config::AcquisitionConfig&, std::string&) {
    return std::make_unique<LoggingSink>(log);
  };
  o.audit = audit.sink();
  o.monitor_period = 5ms;
  AcquisitionService svc{o};
  const config::AcquisitionConfig c = two_nodes();
  ASSERT_TRUE(svc.configure(c, "test").ok);
  ASSERT_TRUE(svc.start("test").ok);
  ASSERT_TRUE(test_support::eventually([&] { return script.words.load() > 50'000; }));
  const auto running = svc.status();
  ASSERT_EQ(running["nodes"].size(), 2U) << running.dump(2);
  EXPECT_EQ(running["nodes"][1]["name"], "west");
  EXPECT_EQ(running["nodes"][1]["state"], "delivering");

  script.lose = true;
  ASSERT_TRUE(svc.wait_for(AcqState::fault, test_support::patience)) << to_string(svc.state());
  const auto st = svc.status();
  EXPECT_EQ(st["fault"], "node west lost");
  const std::int64_t until = 5'000'000 - (c.sorter.window_ps + c.sorter.delay_ps);
  EXPECT_EQ(st["nodes"][1]["state"], "lost");
  EXPECT_EQ(st["nodes"][1]["t_last_ps"], 5'000'000);
  EXPECT_EQ(st["nodes"][1]["complete_until_ps"], until);
  {
    const std::lock_guard lock{log.mu};
    EXPECT_EQ(log.closes, 1) << "the sink is closed once: the other nodes' data is durable";
    ASSERT_EQ(log.lost.size(), 1U);
    EXPECT_EQ(log.lost[0].first, 1U);
    EXPECT_EQ(log.lost[0].second, 5'000'000);
    const auto record = nlohmann::json::parse(log.record);
    EXPECT_EQ(record["integrity"]["complete"], false);
    ASSERT_EQ(record["integrity"]["lost_nodes"].size(), 1U) << record["integrity"].dump();
    EXPECT_EQ(record["integrity"]["lost_nodes"][0]["name"], "west");
    EXPECT_EQ(record["integrity"]["lost_nodes"][0]["complete_until_ps"], until);
  }
  EXPECT_TRUE(audit.contains("node_lost", "node west lost, last delivered at 5000000 ps"));
  EXPECT_TRUE(audit.contains("transition", "running -> stopping (stop)")) << "drained as a stop";

  // The operator acknowledges the fault; the next run starts with no node lost.
  script.lose = false;
  ASSERT_TRUE(svc.reset("test").ok);
  ASSERT_TRUE(svc.configure(c, "test").ok);
  ASSERT_TRUE(svc.start("test").ok);
  EXPECT_EQ(svc.status()["nodes"][1]["state"], "delivering");
  ASSERT_TRUE(svc.stop("test").ok);
  ASSERT_TRUE(svc.wait_for(AcqState::configured, test_support::patience));
  const std::lock_guard lock{log.mu};
  EXPECT_EQ(log.closes, 2);
  EXPECT_EQ(nlohmann::json::parse(log.record)["integrity"]["complete"], true);
}
// [/snippet:node-loss-test]

TEST(AcquisitionService, ANodeLostWithBoardsDrainsTheOtherNodesBoardsBeforeTheRunIsClosed) {
  // REQ: SRS-CTL-045, SRS-HW-013
  // The loss of a node on a scanner with boards (review of release 3.0.0, MDQ-PR-134): the
  // triggers go off at once, the pipeline runs on until the boards have sent what they hold, so
  // the other nodes' data is whole up to the loss, and only then is the run closed, incomplete,
  // and the fault entered.
  NodeScript script;
  BoardScript boards;
  SinkLog log;
  ServiceOptions o = with_default_adapters();
  o.detector = [&script](const config::AcquisitionConfig&, std::string&) {
    return std::make_unique<TwoNodeDetector>(script);
  };
  o.sink = [&log](const config::AcquisitionConfig&, std::string&) {
    return std::make_unique<LoggingSink>(log);
  };
  o.hardware = std::make_shared<ScriptedBoards>(boards);
  o.monitor_period = 5ms;
  o.drain_timeout = std::chrono::duration_cast<std::chrono::milliseconds>(test_support::patience);
  AcquisitionService svc{o};
  ASSERT_TRUE(svc.configure(two_nodes(), "test").ok);
  ASSERT_TRUE(svc.start("test").ok);
  ASSERT_TRUE(test_support::eventually([&] { return boards.triggers.load(); }));
  ASSERT_TRUE(test_support::eventually([&] { return script.words.load() > 50'000; }));

  boards.fifo_empty = false;  // a board of the node that still delivers holds data
  script.lose = true;
  ASSERT_TRUE(svc.wait_for(AcqState::stopping, test_support::patience)) << to_string(svc.state());
  ASSERT_TRUE(test_support::eventually([&] { return boards.switched_off.load() == 1; }));
  const std::uint64_t at_loss = script.words.load();
  ASSERT_TRUE(test_support::eventually([&] { return script.words.load() > at_loss + 10'000; }))
      << "the pipeline still reads while the boards hold data";
  EXPECT_EQ(svc.state(), AcqState::stopping);
  {
    const std::lock_guard lock{log.mu};
    EXPECT_EQ(log.closes, 0) << "the run is not closed before the boards are drained";
  }

  boards.fifo_empty = true;
  ASSERT_TRUE(svc.wait_for(AcqState::fault, test_support::patience)) << to_string(svc.state());
  EXPECT_EQ(svc.status()["fault"], "node west lost");
  const std::lock_guard lock{log.mu};
  EXPECT_EQ(log.closes, 1);
  const auto record = nlohmann::json::parse(log.record);
  EXPECT_EQ(record["integrity"]["complete"], false);
  EXPECT_EQ(record["integrity"]["lost_nodes"][0]["name"], "west");
  EXPECT_EQ(record["hardware"]["drain_timeouts"], 0) << "the drain ended, it did not time out";
  EXPECT_EQ(boards.switched_off.load(), 1);
}

TEST(AcquisitionService, ANodeLostBeforeItDeliveredAnythingIsNamedWithNoTime) {
  // REQ: SRS-CTL-045
  // The node has no last time: the verdict, the audit trail and the event still name it, with
  // no time, and the file gets no node_lost tag, which needs one.
  NodeScript script;
  script.west_silent = true;
  SinkLog log;
  Audit audit;
  ServiceOptions o = with_default_adapters();
  o.detector = [&script](const config::AcquisitionConfig&, std::string&) {
    return std::make_unique<TwoNodeDetector>(script);
  };
  o.sink = [&log](const config::AcquisitionConfig&, std::string&) {
    return std::make_unique<LoggingSink>(log);
  };
  o.audit = audit.sink();
  o.monitor_period = 5ms;
  AcquisitionService svc{o};
  ASSERT_TRUE(svc.configure(two_nodes(), "test").ok);
  ASSERT_TRUE(svc.start("test").ok);
  ASSERT_TRUE(test_support::eventually([&] { return script.words.load() > 10'000; }));
  script.lose = true;
  ASSERT_TRUE(svc.wait_for(AcqState::fault, test_support::patience)) << to_string(svc.state());
  EXPECT_EQ(svc.status()["fault"], "node west lost");
  const std::lock_guard lock{log.mu};
  EXPECT_EQ(log.closes, 1);
  EXPECT_TRUE(log.lost.empty()) << "a node_lost tag needs the node's last time";
  const auto record = nlohmann::json::parse(log.record);
  EXPECT_EQ(record["integrity"]["complete"], false);
  ASSERT_EQ(record["integrity"]["lost_nodes"].size(), 1U) << record["integrity"].dump();
  EXPECT_EQ(record["integrity"]["lost_nodes"][0]["name"], "west");
  EXPECT_TRUE(record["integrity"]["lost_nodes"][0]["t_last_ps"].is_null());
  EXPECT_TRUE(record["integrity"]["lost_nodes"][0]["complete_until_ps"].is_null());
  EXPECT_TRUE(audit.contains("node_lost", "node west lost, last delivered at no time"));
}

TEST(AcquisitionService, ReportsNoNodesForATopologyOfOne) {
  // REQ: SRS-CTL-033
  Script script;
  AcquisitionService svc{options(script)};
  ASSERT_TRUE(svc.configure(small(), "test").ok);
  const auto st = svc.status();
  ASSERT_TRUE(st.contains("nodes"));
  EXPECT_TRUE(st["nodes"].is_null()) << "one node: the run's other fields say it all";
}
