// SPDX-License-Identifier: MIT
// MiniDAQ - the control protocol (Chapter 6): newline-delimited JSON over TCP.
//
// One request per line, one response per line, in order:
//
//   -> {"api": "4.0", "id": 1, "cmd": "auth", "token": "mdq_..."}
//   <- {"api": "4.0", "id": 1, "ok": true, "identity": "console", "role": "operator"}
//   -> {"api": "4.0", "id": 7, "cmd": "start"}
//   <- {"api": "4.0", "id": 7, "ok": true, "state": "running"}
//   <- {"api": "4.0", "id": 8, "ok": false, "state": "running",
//       "error": {"code": "illegal_transition", "message": "cannot start in state running"}}
//
// Commands: hello, auth (with "token"), configure (with "config"), start,
// stop, reset, status, diagnostics (with an optional "events" count), subscribe (with "events",
// the kinds) and unsubscribe. After subscribe, the server also writes event lines, which have
// "event" and "seq" and no "id" (4.0, CR-0044, ADR 0047):
//
//   -> {"api": "4.0", "id": 3, "cmd": "subscribe", "events": ["state", "fault"]}
//   <- {"api": "4.0", "id": 3, "ok": true, "state": "configured", "seq": 41, "snapshot": {...}}
//   <- {"api": "4.0", "event": "state", "seq": 42, "time_utc": "...", "state": "running", ...}
//   Compatibility rules
// (docs/adr/0003, ADR 0036): a request must name its API, and one without "api" or whose major
// version differs is refused with "unsupported_api";
// unknown fields are ignored, so a newer client may send fields an older server does not know; new
// commands and new response fields are added only in minor versions; "id" is echoed unchanged so a
// client can match responses to requests. The status object is part of the versioned API too (ADR
// 0013): status_fields lists its top-level fields for this version.
//
// 1.0: Chapter 6. 1.1: Chapter 16, the status fields of Chapters 9 to 15.
// 2.0: Chapter 17 (ADR 0014): a connection authenticates with "auth" before any
// command but hello; status needs an observer, the other commands an operator.
// 2.1: Chapter 21 (ADR 0016): diagnostics, for an observer: the build ID and the newest
// events of the flight recorder.
// 2.2: Chapter 22 (ADR 0017): status field "hardware", the front-end boards' slow control.
// 2.3: Chapter 24 (ADR 0019): the boards' triggers, FIFOs and drain timeouts in "hardware".
// 2.4: Chapter 26 (ADR 0021): status field "calibration", the table in use and the photopeak of
// each detector block.
// 2.5: Chapter 24 (ADR 0033): each board in "hardware" says whether its time markers are on and
// how many datagrams it has sent; the decode stage counts the markers.
#pragma once

#include <array>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "minidaq/control/access.hpp"
#include "minidaq/control/acquisition_service.hpp"
#include "minidaq/control/events.hpp"

namespace minidaq::control {

// 3.0: CR-0030 (ADR 0036): every request names its API; status.hardware.describe is
// "description", each board's "temperature" is "temperature_level", status.sorter is
// "sorter_counters"; configure takes the configuration schema 2.0.
// 3.1: CR-0031 (Chapter 38): status.timing, each board's clock status; schema 2.1.
// 4.0: CR-0044 (ADR 0047): subscribe, unsubscribe and the event lines; configure takes the
// configuration schema 3.0 (CR-0045); a command's response follows the events it caused.
inline constexpr std::string_view api_version = "4.0";
// What a refused client is told.
inline constexpr std::string_view api_migration_hint = "see docs/migration-3.0.md";

// diagnostics: how many flight-recorder events it returns without "events", and at most.
inline constexpr std::size_t diagnostics_default_events = 64;
inline constexpr std::size_t diagnostics_max_events = 1024;

// The top-level fields of `status` in this API version. A status has no other
// field. A field that is not `always` there appears while its part exists: a
// detector, a sink, a run (`recent_latency_ns` after the first interval).
// Adding a field means a new minor version (test StatusFieldsMatchTheApiVersion).
struct StatusField {
  std::string_view name;
  bool always;
};
// [snippet:status_fields]
inline constexpr std::array status_fields{
    StatusField{"state", true},
    StatusField{"run_id", true},
    StatusField{"fault", true},
    StatusField{"config", true},
    StatusField{"detector", true},
    StatusField{"sink", true},
    StatusField{"integrity", true},           // 1.1: Chapter 15, risk control RC-01
    StatusField{"hardware", true},            // 2.2: Chapter 22, null without hardware
    StatusField{"calibration", true},         // 2.4: Chapter 26, null until configured
    StatusField{"timing", true},              // 3.1: Chapter 38, null until configured
    StatusField{"nodes", true},               // 4.0: CR-0047, null without several readout nodes
    StatusField{"detector_counters", false},  // 1.1: Chapter 9
    StatusField{"sink_counters", false},      // 1.1: Chapter 12
    StatusField{"run", false},
    StatusField{"stages", false},
    StatusField{"latency_ns", false},
    StatusField{"recent_latency_ns", false},
    StatusField{"late_singles", false},
    StatusField{"sorter_counters", false},  // 1.1: Chapter 10 ("sorter" before 3.0)
};
// [/snippet:status_fields]
inline constexpr std::size_t max_request_bytes = std::size_t{64} * 1024;

// [snippet:framer]
// Splits a byte stream into lines. TCP delivers bytes, not messages: one
// recv() may hold half a request or three of them.
class LineFramer {
 public:
  explicit LineFramer(std::size_t max_line = max_request_bytes) : max_line_{max_line} {}
  void feed(std::string_view bytes) { buffer_.append(bytes); }
  // The next complete line, without "\n" or "\r\n"; nullopt if none yet, or
  // after a line longer than the limit (then overflowed() is true and the
  // connection should be closed: there is no way to resynchronize safely).
  std::optional<std::string> next();
  [[nodiscard]] bool overflowed() const noexcept { return overflowed_; }

 private:
  std::size_t max_line_;
  std::string buffer_;
  std::size_t scanned_ = 0;  // bytes of buffer_ already searched for '\n'
  bool overflowed_ = false;
};
// [/snippet:framer]

// [snippet:session]
// One client connection, as the protocol sees it.
struct Session {
  std::string peer;   // "tcp:127.0.0.1:50422"
  Identity identity;  // role none until "auth" succeeds
  bool failed_auth = false;  // set by a refused "auth": the server closes the connection
  // 4.0: the connection's subscription, if any, and what wakes its server when an event is
  // queued (the server's eventfd). The server writes the events before each response.
  std::shared_ptr<Subscription> subscription{};
  std::function<void()> wake{};
  // For the audit trail: "console@tcp:127.0.0.1:50422", or the peer alone.
  [[nodiscard]] std::string who() const;
};
// [/snippet:session]

// One event as a line of the protocol (without "\n"): "api", "event", "seq", "time_utc" and the
// kind's members.
[[nodiscard]] std::string event_line(const Event& e);

// Handles one request line and returns the response line (without "\n").
// Never throws: malformed input gets an error response. `tokens` checks "auth";
// without a token store, authentication is off and the session's identity is
// whatever the server gave it when the client connected.
[[nodiscard]] std::string handle_request(std::string_view line, AcquisitionService& service, Session& session,
                                         const TokenStore* tokens);

}  // namespace minidaq::control
