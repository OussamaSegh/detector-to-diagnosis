// SPDX-License-Identifier: MIT
// minidaq_ctl: command-line client for the control API (Chapter 6).
//
//   minidaq_ctl [OPTIONS] hello|status|start|stop|reset
//   minidaq_ctl [OPTIONS] configure acq.json
//   minidaq_ctl [OPTIONS] wait STATE [SECONDS]      (API 4.0: subscribes, does not poll)
//   minidaq_ctl [OPTIONS] events [SECONDS]          (API 4.0: prints the events as they come)
//   minidaq_ctl [OPTIONS] diagnostics [EVENTS]      (API 2.1: the newest flight-recorder events)
//   minidaq_ctl new-token NAME observer|operator
//
// OPTIONS: --host 127.0.0.1, --port 7700, --token-file FILE (default: where
// minidaq_server writes its start-up token for that port), --tls-ca FILE (use
// TLS and trust the server certificates that this CA signed).
//
// Before the command, the client authenticates with the token (Chapter 17).
// new-token prints a new token on the first line and, on the second, the entry
// for the server's token file, which holds only the token's hash.
//
// Prints the server's response as indented JSON; exit status 0 if "ok" is
// true, 1 if the server refused the command, 2 on a usage or connection error.
#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <optional>
#include <print>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "minidaq/control/access.hpp"
#include "minidaq/control/tls.hpp"
#include "minidaq/core/parse_number.hpp"

namespace {

using nlohmann::json;

class Connection {
 public:
  Connection(const std::string& host, std::uint16_t port, const minidaq::control::TlsContext* tls)
      : fd_{::socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0)} {
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    if (fd_ < 0 || ::inet_pton(AF_INET, host.c_str(), &a.sin_addr) != 1 ||
        // The sockets API takes every address family as a sockaddr*.
        ::connect(fd_, reinterpret_cast<const sockaddr*>(&a), sizeof a) != 0) {  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
      error_ = errno_text();
      return;
    }
    if (tls != nullptr) {
      auto s = minidaq::control::TlsStream::connect(*tls, fd_, host);
      if (!s) {
        error_ = s.error();
        return;
      }
      tls_.emplace(std::move(*s));
    }
  }
  ~Connection() {
    if (tls_) {
      tls_->shutdown();
    }
    if (fd_ >= 0) {
      ::close(fd_);
    }
  }
  Connection(const Connection&) = delete;
  Connection& operator=(const Connection&) = delete;
  Connection(Connection&&) = delete;
  Connection& operator=(Connection&&) = delete;
  [[nodiscard]] const std::string& error() const { return error_; }

  // Sends one request line and reads one response line. The events the server writes before the
  // response (API 4.0, if subscribed) go to `events` when it is given, else they are skipped.
  bool call(const json& request, json& response, std::vector<json>* events = nullptr) {
    const std::string line = request.dump() + "\n";
    for (std::size_t sent = 0; sent < line.size();) {
      const ssize_t n = send(line.data() + sent, line.size() - sent);
      if (n <= 0) {
        return false;
      }
      sent += static_cast<std::size_t>(n);
    }
    for (;;) {
      if (next(response, std::nullopt) != Next::line) {
        return false;
      }
      if (!response.contains("event")) {
        return true;
      }
      if (events != nullptr) {
        events->push_back(std::move(response));
      }
    }
  }

  // [snippet:next]
  // Reads the next line, a response or an event; waits until `deadline` at most, or for ever.
  enum class Next : std::uint8_t { line, timeout, failed };
  Next next(json& line, std::optional<std::chrono::steady_clock::time_point> deadline) {
    std::size_t nl = 0;
    while ((nl = buffer_.find('\n')) == std::string::npos) {
      if (deadline && !(tls_ && tls_->pending())) {
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
            *deadline - std::chrono::steady_clock::now());
        pollfd p{fd_, POLLIN, 0};
        const int r = left.count() <= 0 ? 0 : ::poll(&p, 1, static_cast<int>(left.count()));
        if (r == 0) {
          return Next::timeout;
        }
        if (r < 0 && errno != EINTR) {
          error_ = errno_text();
          return Next::failed;
        }
        if (r < 0) {
          continue;
        }
      }
      char buf[4096];
      const ssize_t n = receive(buf, sizeof buf);
      if (n <= 0) {
        return Next::failed;
      }
      buffer_.append(buf, static_cast<std::size_t>(n));
    }
    line = json::parse(buffer_.substr(0, nl), nullptr, false);
    buffer_.erase(0, nl + 1);
    if (!line.is_object()) {  // a discarded (unparsable) line is not an object either
      error_ = "the server's response is not a JSON object";
      return Next::failed;
    }
    return Next::line;
  }
  // [/snippet:next]

 private:
  // std::strerror may return a buffer shared between threads (concurrency-mt-unsafe).
  static std::string errno_text() { return std::system_category().message(errno); }

  ssize_t send(const char* data, std::size_t n) {
    if (tls_) {  // a blocking socket: done or failed, never "again"
      const auto r = tls_->write(data, n);
      if (r.io != minidaq::control::TlsStream::Io::done) {
        error_ = r.io == minidaq::control::TlsStream::Io::closed ? "connection closed by server" : tls_->error();
        return -1;
      }
      return static_cast<ssize_t>(r.bytes);
    }
    const ssize_t sent = ::send(fd_, data, n, MSG_NOSIGNAL);
    if (sent <= 0) {
      error_ = errno_text();
    }
    return sent;
  }

  ssize_t receive(char* buf, std::size_t n) {
    if (tls_) {
      const auto r = tls_->read(buf, n);
      if (r.io != minidaq::control::TlsStream::Io::done) {
        error_ = r.io == minidaq::control::TlsStream::Io::closed ? "connection closed by server" : tls_->error();
        return -1;
      }
      return static_cast<ssize_t>(r.bytes);
    }
    const ssize_t got = ::recv(fd_, buf, n, 0);
    if (got <= 0) {
      error_ = got == 0 ? "connection closed by server" : errno_text();
    }
    return got;
  }

  int fd_ = -1;
  std::optional<minidaq::control::TlsStream> tls_;
  std::string error_;
  std::string buffer_;
};

int usage(const char* argv0) {
  std::println(stderr,
               "usage: {} [OPTIONS] hello|status|start|stop|reset\n"
               "       {} [OPTIONS] configure FILE.json\n"
               "       {} [OPTIONS] wait STATE [SECONDS]\n"
               "       {} [OPTIONS] events [SECONDS]\n"
               "       {} [OPTIONS] diagnostics [EVENTS]\n"
               "       {} new-token NAME observer|operator\n"
               "OPTIONS: --host H, --port N, --token-file FILE, --tls-ca FILE",
               argv0, argv0, argv0, argv0, argv0, argv0);
  return 2;
}

// [snippet:new_token]
int new_token(const std::string& name, const std::string& role) {
  if (name.empty() || !minidaq::control::role_from_string(role)) {
    std::println(stderr, "new-token: give a name and the role observer or operator");
    return 2;
  }
  const std::string token = minidaq::control::new_token();
  if (token.empty()) {
    std::println(stderr, "new-token: no random numbers from the operating system");
    return 2;
  }
  // The token goes to its user; only the hash goes into the server's token file.
  std::println(
      "{}\n"
      "{}",
      token,
      json{{"name", name}, {"role", role}, {"sha256", minidaq::control::token_sha256_hex(token)}}
          .dump());
  return 0;
}
// [/snippet:new_token]

int run(int argc, char** argv) {
  std::string host = "127.0.0.1";
  std::uint16_t port = 7700;
  std::string token_file;
  std::string ca_file;
  int i = 1;
  for (; i + 1 < argc && std::string_view{argv[i]}.starts_with("--"); i += 2) {
    const std::string_view opt{argv[i]};
    if (opt == "--host") {
      host = argv[i + 1];
    } else if (opt == "--port") {
      const auto p = minidaq::parse_number<std::uint16_t>(argv[i + 1], 1, 65535);
      if (!p) {
        std::println(stderr, "--port: \"{}\" is not a port number (1 to 65535)", argv[i + 1]);
        return 2;
      }
      port = *p;
    } else if (opt == "--token-file") {
      token_file = argv[i + 1];
    } else if (opt == "--tls-ca") {
      ca_file = argv[i + 1];
    } else {
      return usage(argv[0]);
    }
  }
  if (i >= argc) {
    return usage(argv[0]);
  }
  const std::string cmd = argv[i];
  if (cmd == "-h" || cmd == "--help" || cmd == "help") {
    usage(argv[0]);
    return 0;
  }
  if (cmd == "new-token") {
    return i + 2 < argc ? new_token(argv[i + 1], argv[i + 2]) : usage(argv[0]);
  }
  std::optional<minidaq::control::TlsContext> tls;
  if (!ca_file.empty()) {
    auto ctx = minidaq::control::TlsContext::client(ca_file);
    if (!ctx) {
      std::println(stderr, "TLS: {}", ctx.error());
      return 2;
    }
    tls.emplace(std::move(*ctx));
  }
  // An explicit token file must be readable; the default one may be missing
  // (a server started with --no-auth), and then the server says what it needs.
  std::string token;
  const auto path = token_file.empty() ? minidaq::control::default_token_path(port) : std::filesystem::path{token_file};
  if (!token_file.empty() || std::filesystem::exists(path)) {
    auto secret = minidaq::control::read_secret(path);
    if (!secret) {
      std::println(stderr, "token: {}", secret.error());
      return 2;
    }
    token = std::move(*secret);
  }
  Connection conn{host, port, tls ? &*tls : nullptr};
  if (!conn.error().empty()) {
    std::println(stderr, "cannot connect to {}:{}: {}", host, port, conn.error());
    return 2;
  }
  json response;
  if (!token.empty()) {
    if (!conn.call(json{{"api", "4.0"}, {"id", 0}, {"cmd", "auth"}, {"token", token}}, response)) {
      std::println(stderr, "{}", conn.error());
      return 2;
    }
    if (!response.value("ok", false)) {
      std::println("{}", response.dump(2));
      return 1;
    }
  }
  if (cmd == "wait") {  // CR-0044: subscribe, and return on the event, never poll the status
    if (i + 1 >= argc) {
      return usage(argv[0]);
    }
    const std::string want = argv[i + 1];
    const auto seconds = i + 2 < argc ? minidaq::parse_number<double>(argv[i + 2], 0.0, 86400.0) : 30.0;
    if (!seconds) {
      std::println(stderr, "wait: \"{}\" is not a number of seconds (0 to 86400)", argv[i + 2]);
      return 2;
    }
    const auto deadline = std::chrono::steady_clock::now() +
                          std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                              std::chrono::duration<double>(*seconds));
    // MDQ-PR-122: an event published after the snapshot can reach the connection before the
    // response of subscribe itself, which is written after the events of its own command (API
    // rule 3). Those events are kept, and the ones after the snapshot's seq are applied to it.
    std::vector<json> early;
    if (!conn.call(
            json{{"api", "4.0"}, {"id", 1}, {"cmd", "subscribe"}, {"events", {"state", "fault"}}},
            response, &early)) {
      std::println(stderr, "{}", conn.error());
      return 2;
    }
    if (!response.value("ok", false)) {
      std::println("{}", response.dump(2));
      return 1;
    }
    // A response or an event from another program may not have this shape: value() does not throw.
    std::string state = response.value(json::json_pointer{"/snapshot/state"}, std::string{});
    const auto snapshot_seq = response.value("seq", std::uint64_t{0});
    for (const json& e : early) {
      if (e.value("event", std::string{}) == "state" &&
          e.value("seq", std::uint64_t{0}) > snapshot_seq) {
        state = e.value("state", state);
      }
    }
    for (;;) {
      if (state == want) {
        std::println("{}", state);
        return 0;
      }
      if (state == "fault") {  // the state waited for will not come before a reset
        std::println(stderr, "fault: {}", response.value("fault", std::string{"(see status)"}));
        return 1;
      }
      switch (conn.next(response, deadline)) {
        case Connection::Next::line:
          break;
        case Connection::Next::timeout:
          std::println(stderr, "timeout: state is {}", state);
          return 1;
        case Connection::Next::failed:
          std::println(stderr, "{}", conn.error());
          return 2;
      }
      const auto kind = response.value("event", std::string{});
      if (kind == "state") {
        state = response.value("state", std::string{});
      } else if (kind == "events_lost") {
        std::println(stderr, "events lost: {}", response.dump());
        return 1;  // the state may have passed by: the caller decides what to do
      }
    }
  }
  if (cmd == "events") {  // CR-0044: every kind, one line each, until the deadline or a signal
    std::optional<std::chrono::steady_clock::time_point> deadline;
    if (i + 1 < argc) {
      const auto seconds = minidaq::parse_number<double>(argv[i + 1], 0.0, 86400.0);
      if (!seconds) {
        std::println(stderr, "events: \"{}\" is not a number of seconds (0 to 86400)", argv[i + 1]);
        return 2;
      }
      deadline = std::chrono::steady_clock::now() +
                 std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                     std::chrono::duration<double>(*seconds));
    }
    std::vector<json> early;
    if (!conn.call(json{{"api", "4.0"},
                        {"id", 1},
                        {"cmd", "subscribe"},
                        {"events", {"state", "fault", "integrity", "node", "audit"}}},
                   response, &early)) {
      std::println(stderr, "{}", conn.error());
      return 2;
    }
    std::println("{}", response.dump());
    if (!response.value("ok", false)) {
      (void)std::fflush(stdout);
      return 1;
    }
    // MDQ-PR-122: the events that came before the response are printed after it, in order.
    for (const json& e : early) {
      std::println("{}", e.dump());
    }
    (void)std::fflush(stdout);  // lines for a script; nothing to do if it fails
    for (;;) {
      switch (conn.next(response, deadline)) {
        case Connection::Next::line:
          std::println("{}", response.dump());
          (void)std::fflush(stdout);
          break;
        case Connection::Next::timeout:
          return 0;
        case Connection::Next::failed:
          std::println(stderr, "{}", conn.error());
          return 2;
      }
    }
  }
  json request{
      {"api", "4.0"}, {"id", 1}, {"cmd", cmd}};  // any 4.x server accepts it (ADR 0003, 0036)
  if (cmd == "configure") {
    if (i + 1 >= argc) {
      return usage(argv[0]);
    }
    const std::ifstream in{argv[i + 1]};
    std::stringstream text;
    text << in.rdbuf();
    request["config"] = json::parse(text.str(), nullptr, false, true);
    if (!in || request["config"].is_discarded()) {
      std::println(stderr, "{}: cannot read or not valid JSON", argv[i + 1]);
      return 2;
    }
  }
  if (cmd == "diagnostics") {
    if (i + 1 < argc) {
      const auto n = minidaq::parse_number<std::uint64_t>(argv[i + 1], 0, 1024);
      if (!n) {
        std::println(stderr, "diagnostics: \"{}\" is not a number of events (0 to 1024)",
                     argv[i + 1]);
        return 2;
      }
      request["events"] = *n;
    }
  }
  if (!conn.call(request, response)) {
    std::println(stderr, "{}", conn.error());
    return 2;
  }
  std::println("{}", response.dump(2));
  return response.value("ok", false) ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
  // A server that closes the connection must not end the client with SIGPIPE: the write fails instead.
  (void)std::signal(SIGPIPE, SIG_IGN);
  try {
    return run(argc, argv);
  } catch (const std::exception& e) {  // e.g. std::bad_alloc, or a JSON error not foreseen above
    // Not std::print: it throws when it cannot write, and nothing would catch it here.
    // NOLINTNEXTLINE(modernize-use-std-print)
    std::fprintf(stderr, "minidaq_ctl: %s\n", e.what());
    return 2;
  }
}
