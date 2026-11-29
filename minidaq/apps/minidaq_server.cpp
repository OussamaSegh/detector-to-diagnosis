// SPDX-License-Identifier: MIT
// minidaq_server: the acquisition service behind the TCP control API (Chapter 6).
//
//   minidaq_server [--port 7700] [--bind 127.0.0.1] [--audit audit.jsonl] [--config acq.json]
//                  [--tokens tokens.json] [--tls-cert cert.pem --tls-key key.pem] [--no-auth]
//                  [--crash-report FILE] [--hardware FILE]
//                  [--signing-key key.pem] [--calibration-keys DIR] [--data-root DIR]
//
// Clients authenticate with a token (Chapter 17). With --tokens, the server
// accepts the tokens whose hashes that file lists; without it, the server makes
// one operator token at start-up and writes it where minidaq_ctl looks for it,
// readable only by this user, and removes it at shutdown. --no-auth turns
// authentication off, for a test bench on loopback only. Binding to anything
// but loopback needs --tls-cert, --tls-key and --tokens.
//
// If the server dies of a fatal signal, it first writes a crash report (Chapter 21): to FILE,
// appended, with --crash-report, otherwise to standard error. It then dies of the same signal,
// with a core dump where the system keeps them (tools/postmortem.sh reads it).
//
// With --hardware, the server runs the slow control of the front-end boards that FILE describes
// (Chapter 22, minidaq/config/hardware_config.hpp) from start-up to shutdown: a run starts only
// when every board is ready, the boards' triggers follow the run (Chapter 24), a hardware fault
// stops it, and at shutdown every bias is switched off.
//
// Release 1.3.0 (ADR 0034): with --signing-key, an Ed25519 private key, every run's record lists
// the SHA-256 of its list-mode files and is signed into <record>.sig, which
// `minidaq_listmode verify-run --keys DIR` checks. With --calibration-keys, a directory of
// Ed25519 public keys, a calibration table is used only with a signature in <table>.sig that one
// of them verifies.
//
// CR-0048: the output directory, calibration table and real-time profile of a configuration, sent
// by a client or given with --config, must be below the data root: --data-root DIR, or the working
// directory at start-up (WorkingDirectory=/var/lib/minidaq under the shipped unit). A relative
// path is taken below it; ".." and a link that leaves it are refused (SRS-SEC-010).
//
// Under systemd (Chapter 25, packaging/systemd/minidaq.service), the server says READY once its
// control API is listening and STOPPING at shutdown, and, with WatchdogSec=, pings the watchdog
// only while its loops beat: the acquisition service's monitor, the control server and the
// slow control. A loop that stops makes systemd kill the server, which writes its crash report,
// and start it again. Changes of health go to the audit trail.
//
// Runs until SIGINT or SIGTERM; a running acquisition is stopped and drained
// first. Control it with minidaq_ctl, or with any client that writes one JSON
// object per line to the socket.
#include <fcntl.h>

#include <csignal>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <memory>
#include <print>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>

#include "minidaq/config/acquisition_config.hpp"
#include "minidaq/config/hardware_config.hpp"
#include "minidaq/control/access.hpp"
#include "minidaq/control/acquisition_service.hpp"
#include "minidaq/control/adapters.hpp"
#include "minidaq/control/audit_log.hpp"
#include "minidaq/control/control_server.hpp"
#include "minidaq/control/file_ops.hpp"
#include "minidaq/control/hardware.hpp"
#include "minidaq/control/service_manager.hpp"
#include "minidaq/control/signing.hpp"
#include "minidaq/control/tls.hpp"
#include "minidaq/core/parse_number.hpp"
#include "minidaq/rt/crash_report.hpp"
#include "minidaq/rt/health.hpp"

#ifndef MINIDAQ_VERSION_STRING
#define MINIDAQ_VERSION_STRING "unknown"
#endif

int main(int argc, char** argv) try {
  using namespace minidaq;
  std::uint16_t port = 7700;
  std::string bind = "127.0.0.1";
  std::string audit_path;
  std::string config_path;
  std::string tokens_path;
  std::string cert_path;
  std::string key_path;
  std::string crash_path;
  std::string hardware_path;
  std::string signing_key_path;
  std::string calibration_keys;
  std::string data_root_path;
  bool no_auth = false;
  for (int i = 1; i < argc; ++i) {
    const std::string_view a{argv[i]};
    if (a == "--no-auth") {
      no_auth = true;
      continue;
    }
    const char* v = i + 1 < argc ? argv[++i] : nullptr;  // every other option takes a value
    if (a == "--port" && v) {
      if (!parse_into<std::uint16_t>(v, port, 0, 65535)) {  // 0: any free port (tests use it)
        std::println(stderr, "--port: \"{}\" is not a port number (0 to 65535)", v);
        return 2;
      }
    } else if (a == "--bind" && v) {
      bind = v;
    } else if (a == "--audit" && v) {
      audit_path = v;
    } else if (a == "--config" && v) {
      config_path = v;
    } else if (a == "--tokens" && v) {
      tokens_path = v;
    } else if (a == "--tls-cert" && v) {
      cert_path = v;
    } else if (a == "--tls-key" && v) {
      key_path = v;
    } else if (a == "--crash-report" && v) {
      crash_path = v;
    } else if (a == "--hardware" && v) {
      hardware_path = v;
    } else if (a == "--signing-key" && v) {
      signing_key_path = v;
    } else if (a == "--calibration-keys" && v) {
      calibration_keys = v;
    } else if (a == "--data-root" && v) {
      data_root_path = v;
    } else {
      std::println(stderr,
                   "usage: {} [--port N] [--bind ADDR] [--audit FILE] [--config FILE]\n"
                   "          [--tokens FILE] [--tls-cert FILE --tls-key FILE] [--no-auth]\n"
                   "          [--crash-report FILE] [--hardware FILE]\n"
                   "          [--signing-key FILE] [--calibration-keys DIR] [--data-root DIR]",
                   argv[0]);
      return 2;
    }
  }
  if (no_auth && !tokens_path.empty()) {
    std::println(stderr, "--no-auth and --tokens contradict each other");
    return 2;
  }
  if (cert_path.empty() != key_path.empty()) {
    std::println(stderr, "--tls-cert and --tls-key go together");
    return 2;
  }

  // [snippet:crash_report]
  // First, before any thread: the handler's alternate stack serves this thread, and every
  // thread started later inherits the handler.
  int crash_fd = 2;  // standard error: the service manager's journal keeps it
  if (!crash_path.empty()) {
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg): open(2) is variadic
    crash_fd = ::open(crash_path.c_str(), O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0600);
    if (crash_fd < 0) {
      std::println(stderr, "cannot open the crash report file {}", crash_path);
      return 1;
    }
  }
  if (auto installed = rt::install_crash_report(crash_fd, MINIDAQ_VERSION_STRING); !installed) {
    std::println(stderr, "crash report: {}", installed.error().message());
    return 1;
  }
  // [/snippet:crash_report]

  // [snippet:security]
  control::ServerSecurity security;
  std::string startup_token;  // made here when no token file is given; written once the port is known
  if (!tokens_path.empty()) {
    auto store = control::TokenStore::load(tokens_path);
    if (!store) {
      std::println(stderr, "tokens: {}", store.error());
      return 1;
    }
    security.tokens = std::make_shared<const control::TokenStore>(std::move(*store));
  } else if (no_auth) {
    security.allow_unauthenticated = true;
  } else {
    startup_token = control::new_token();
    if (startup_token.empty()) {
      std::println(stderr, "cannot make a token: no random numbers from the operating system");
      return 1;
    }
    security.tokens = std::make_shared<const control::TokenStore>(
        control::TokenStore::single("local", control::Role::operator_, startup_token));
  }
  if (!cert_path.empty()) {
    auto tls = control::TlsContext::server(cert_path, key_path);
    if (!tls) {
      std::println(stderr, "TLS: {}", tls.error());
      return 1;
    }
    security.tls = std::make_shared<const control::TlsContext>(std::move(*tls));
  }
  // [/snippet:security]

  auto manager = control::ServiceManagerLink::from_environment();
  if (!manager) {
    std::println(stderr, "service manager: {}", manager.error());
    return 1;
  }

  // Block the signals before any thread starts, so that only sigwait() below sees them.
  sigset_t signals;
  sigemptyset(&signals);
  sigaddset(&signals, SIGINT);
  sigaddset(&signals, SIGTERM);
  pthread_sigmask(SIG_BLOCK, &signals, nullptr);

  std::unique_ptr<control::JsonLinesAuditLog> audit;
  // Release 1.3.0 (ADR 0034): the key is read once, now, so that a missing or wrong key stops the
  // server at start-up instead of the first run's end.
  std::shared_ptr<const signing::SigningKey> run_key;
  if (!signing_key_path.empty()) {
    auto key = signing::SigningKey::load(signing_key_path);
    if (!key) {
      std::println(stderr, "--signing-key: {}", key.error());
      return 1;
    }
    run_key = std::make_shared<const signing::SigningKey>(std::move(*key));
  }
  control::ServiceOptions opt = control::with_default_adapters({}, run_key);
  {
    std::error_code ec;
    auto root =
        control::DataRoot::open(data_root_path.empty() ? std::filesystem::current_path(ec)
                                                       : std::filesystem::path{data_root_path});
    if (!root) {
      std::println(stderr, "--data-root: {}", root.error());
      return 2;
    }
    opt.data_root = std::move(*root);
  }
  if (!calibration_keys.empty()) {
    opt.calibration_verifier = [dir = std::filesystem::path{calibration_keys}](
                                   std::string_view table,
                                   std::string_view sig) -> std::optional<std::string> {
      auto key = signing::verify(table, sig, dir);
      return key ? std::nullopt : std::optional<std::string>{key.error()};
    };
  }
  if (!audit_path.empty()) {
    audit = std::make_unique<control::JsonLinesAuditLog>(audit_path);
    if (!audit->is_open()) {
      std::println(stderr, "cannot open audit trail {}", audit_path);
      return 1;
    }
    opt.audit = audit->sink();
  }
  if (!hardware_path.empty()) {
    const std::ifstream in{hardware_path};
    std::stringstream text;
    text << in.rdbuf();
    auto hw = config::parse_hardware_config(text.str());
    if (!in || !hw) {
      std::print(stderr, "{}:\n{}", hardware_path,
                 in ? config::format_errors(hw.error()).c_str() : "cannot read\n");
      return 1;
    }
    auto opened = control::SlowControlHardware::open(*hw);
    if (!opened) {
      std::println(stderr, "hardware: {}", opened.error());
      return 1;
    }
    opt.hardware = std::shared_ptr<control::HardwarePort>(std::move(*opened));
    opt.trigger_timeout = hw->trigger_timeout;  // Chapter 24
    opt.drain_timeout = hw->drain_timeout;
  }
  control::AcquisitionService service{opt};
  if (!config_path.empty()) {
    const std::ifstream in{config_path};
    std::stringstream text;
    text << in.rdbuf();
    auto cfg = config::parse_config(text.str());
    if (!in || !cfg) {
      std::print(stderr, "{}:\n{}", config_path,
                 in ? config::format_errors(cfg.error()).c_str() : "cannot read\n");
      return 1;
    }
    const auto r = service.configure(*cfg, "command line");
    if (!r.ok) {
      std::println(stderr, "{}", r.message);
      return 1;
    }
  }
  control::ControlServer server{service, port, security, bind};
  const auto bound = server.start();
  if (!bound) {
    std::println(stderr, "control server: {}", bound.error());
    return 1;
  }
  std::filesystem::path token_file;
  if (!startup_token.empty()) {
    auto written = control::write_secret(control::default_token_path(*bound), startup_token);
    if (!written) {
      std::println(stderr, "cannot write the token: {}", written.error());
      return 1;
    }
    token_file = *written;
  }
  const std::string auth = !token_file.empty() ? "token in " + token_file.string()
                           : security.tokens    ? std::string{"tokens from "} + tokens_path
                                                : std::string{"NO AUTHENTICATION"};
  std::println("minidaq_server: control API on {}:{} ({}, {}; state {})", bind, *bound,
               security.tls ? "TLS" : "plain TCP", auth, std::string{to_string(service.state())});
  (void)std::fflush(stdout);  // a line for a human or a test harness; nothing to do if it fails

  // [snippet:watchdog]
  // Chapter 25: what must keep beating for the process to be healthy. A loop gets its silence
  // limit to start; the limits are several times each loop's own period, so that a busy moment
  // is not a hang.
  rt::HealthMonitor health;
  health.watch("acquisition service", service.heartbeat(), std::chrono::seconds{2});
  health.watch("control server", server.heartbeat(), std::chrono::seconds{5});
  if (opt.hardware && opt.hardware->heartbeat()) {
    health.watch("slow control", opt.hardware->heartbeat(), std::chrono::seconds{3});
  }
  // READY first: the watchdog thread pings at once, and systemd should hear that the server is
  // up before it hears that the server is alive.
  if (const int err = manager->ready("state " + std::string{to_string(service.state())}); err != 0) {
    std::println(stderr, "minidaq_server: READY not sent to {}: {}", manager->socket(),
                 control::errno_message(err));
  }
  const control::Watchdog watchdog{*manager, health, [&service](bool healthy, const std::string& why) {
                                     service.note("watchdog", healthy ? "healthy" : "unhealthy", why, healthy);
                                   }};
  // [/snippet:watchdog]

  int sig = 0;
  if (sigwait(&signals, &sig) != 0) {  // fails only for an invalid set
    std::println(stderr, "sigwait failed");
  }
  std::println("minidaq_server: signal {}, shutting down", sig);
  (void)manager->stopping("signal " + std::to_string(sig));  // nothing to do if it is lost
  server.stop();
  if (!token_file.empty()) {
    std::error_code ignored;  // a token file left behind is useless once the server is gone
    (void)std::filesystem::remove(token_file, ignored);
  }
  if (service.state() == control::AcqState::running) {
    (void)service.stop("signal");
    (void)service.wait_for(control::AcqState::configured, std::chrono::seconds{10});
  }
  service.note("signal", "shutdown", "signal " + std::to_string(sig));
  if (audit && audit->failed_writes() > 0) {
    std::println(stderr, "minidaq_server: {} audit records could not be written to {}",
                 static_cast<unsigned long long>(audit->failed_writes()), audit_path);
    return 1;
  }
  return 0;
} catch (const std::exception& e) {  // e.g. std::print failing to write (std::system_error)
  // Not std::print: it throws when it cannot write, and nothing would catch it here.
  // NOLINTNEXTLINE(modernize-use-std-print)
  std::fprintf(stderr, "minidaq_server: %s\n", e.what());
  return 1;
}
