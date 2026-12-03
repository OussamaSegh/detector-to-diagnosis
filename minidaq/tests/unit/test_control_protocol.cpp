// SPDX-License-Identifier: MIT
#include <gtest/gtest.h>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "minidaq/control/adapters.hpp"
#include "minidaq/control/control_protocol.hpp"
#include "minidaq/control/control_server.hpp"
#include "minidaq/core/flight_recorder.hpp"
#include "eventually.hpp"
#include "test_client.hpp"

using namespace minidaq;
using namespace minidaq::control;
using nlohmann::json;
using namespace std::chrono_literals;

TEST(LineFramer, SplitsAndJoinsLikeTcpDoes) {
  LineFramer f;
  f.feed("{\"cmd\":");
  EXPECT_FALSE(f.next()) << "half a request";
  f.feed("\"status\"}\n{\"cmd\":\"hello\"}\r\n{\"cm");
  EXPECT_EQ(f.next(), R"({"cmd":"status"})");
  EXPECT_EQ(f.next(), R"({"cmd":"hello"})") << "CRLF is accepted";
  EXPECT_FALSE(f.next());
  f.feed("d\":\"stop\"}\n\n");
  EXPECT_EQ(f.next(), R"({"cmd":"stop"})");
  EXPECT_EQ(f.next(), "") << "an empty line is a (bad) request, not nothing";
  EXPECT_FALSE(f.overflowed());
}

TEST(LineFramer, AnOverlongLineIsFatal) {
  // REQ: SRS-CTL-021
  LineFramer f{16};
  f.feed("0123456789");
  EXPECT_FALSE(f.next());
  f.feed("0123456789");  // 20 bytes and still no newline
  EXPECT_FALSE(f.next());
  EXPECT_TRUE(f.overflowed());
  f.feed("\n{}\n");
  EXPECT_FALSE(f.next()) << "no resynchronization after an overflow";

  LineFramer g{16};
  g.feed(std::string(20, 'x') + "\n");
  EXPECT_FALSE(g.next());
  EXPECT_TRUE(g.overflowed()) << "also when the newline arrived in the same read";
}

namespace {
// The protocol layer alone, for a session that is already an operator. Every request of API 3.0
// and later names its API (ADR 0036): call() adds it when a request leaves it out, raw() sends the
// line as is.
json raw(AcquisitionService& svc, std::string_view line) {
  Session s{"test", {"test", Role::operator_}};
  return json::parse(handle_request(line, svc, s, nullptr));
}
json call(AcquisitionService& svc, std::string_view line) {
  json req = json::parse(line, nullptr, false);
  if (!req.is_object() || req.contains("api")) {
    return raw(svc, line);
  }
  req["api"] = api_version;
  return raw(svc, req.dump());
}
}  // namespace

TEST(ControlProtocol, CommandsAndErrors) {
  // REQ: SRS-CTL-020
  AcquisitionService svc{with_default_adapters()};
  auto r = call(svc, R"({"api":"4.0","id":"a1","cmd":"hello"})");
  EXPECT_EQ(r["ok"], true);
  EXPECT_EQ(r["id"], "a1") << "id echoed unchanged";
  EXPECT_NE(r["server"].get<std::string>().find("minidaq"), std::string::npos);

  r = call(svc, R"({"api":"4.0","id":2,"cmd":"start"})");
  EXPECT_EQ(r["ok"], false);
  EXPECT_EQ(r["error"]["code"], "illegal_transition");
  EXPECT_EQ(r["state"], "idle");

  r = call(
      svc,
      R"({"id":3,"cmd":"configure","config":{"schema_version":"3.0","topology":{"nodes":[{"name":"node-0","blocks":[[0,71]]}]},"source":{"type":"synthetic"},"pipeline":{"batchsize":1}}})");
  EXPECT_EQ(r["error"]["code"], "config_error");
  ASSERT_EQ(r["error"]["details"].size(), 1U);
  EXPECT_EQ(r["error"]["details"][0]["path"], "/pipeline/batchsize");

  r = call(
      svc,
      R"({"id":4,"cmd":"configure","config":{"schema_version":"3.0","topology":{"nodes":[{"name":"node-0","blocks":[[0,71]]}]},"source":{"type":"synthetic","stop_after_s":0.01,"rate_hz":1e6}}})");
  EXPECT_EQ(r["ok"], true);
  EXPECT_EQ(r["state"], "configured");
  r = call(svc, R"({"id":5,"cmd":"status"})");
  EXPECT_EQ(r["status"]["state"], "configured");
  EXPECT_EQ(r["status"]["config"]["source"]["rate_hz"], 1e6);
}

TEST(ControlProtocol, VersioningAndMalformedInput) {
  // REQ: SRS-CTL-022
  AcquisitionService svc{with_default_adapters()};
  EXPECT_EQ(raw(svc, R"({"api":"5.0","id":1,"cmd":"status"})")["error"]["code"], "unsupported_api");
  EXPECT_EQ(raw(svc, R"({"api":"1.1","id":1,"cmd":"status"})")["error"]["code"], "unsupported_api")
      << "a 1.x client does not authenticate, so 2.0 refused it (ADR 0014)";
  EXPECT_EQ(raw(svc, R"({"api":"4.7","id":1,"cmd":"status","priority":"high"})")["ok"], true)
      << "newer minor version and unknown fields are accepted";
  EXPECT_EQ(raw(svc, R"({"api":4,"cmd":"status"})")["error"]["code"], "unsupported_api");
  EXPECT_EQ(raw(svc, R"({"id":1,"cmd":"status"})")["error"]["code"], "unsupported_api")
      << "3.0 (ADR 0036): a request without an API version is refused, as a 2.x client sends";
  const auto v2 = raw(svc, R"({"api":"2.1","id":1,"cmd":"status"})");
  EXPECT_EQ(v2["error"]["code"], "unsupported_api") << "a 2.x client, which CR-0030 broke";
  // CR-0044: a 3.x client is refused clearly, with the note that says what changed.
  for (const char* old :
       {R"({"api":"3.0","id":1,"cmd":"status"})", R"({"api":"3.1","id":1,"cmd":"hello"})"}) {
    const auto v3 = raw(svc, old);
    EXPECT_EQ(v3["error"]["code"], "unsupported_api") << old;
    EXPECT_NE(v3["error"]["message"].get<std::string>().find("docs/migration-3.0.md"),
              std::string::npos)
        << "the refusal of a version names the migration note (SRS-CTL-022)";
  }
  EXPECT_EQ(raw(svc, "not json")["error"]["code"], "bad_request");
  EXPECT_EQ(call(svc, "[1,2]")["error"]["code"], "bad_request");
  EXPECT_EQ(call(svc, "")["error"]["code"], "bad_request");
  EXPECT_EQ(call(svc, R"({"id":9})")["error"]["code"], "bad_request");
  EXPECT_EQ(call(svc, R"({"id":9,"cmd":"launch"})")["error"]["code"], "unknown_command");
  EXPECT_EQ(call(svc, R"({"cmd":"configure"})")["error"]["code"], "bad_request");
  const std::string bad_utf8 = "{\"api\":\"3.0\",\"cmd\":\"\xff\xfe\"}";
  EXPECT_EQ(raw(svc, bad_utf8)["ok"], false) << "invalid UTF-8 is rejected, not a crash";
}

// [snippet:type_confusion]
TEST(ControlProtocol, EveryFieldOfEveryTypeIsAnswered) {
  // REQ: SRS-CTL-034
  // MDQ-PR-013: {"cmd":"auth","token":5} threw out of handle_request and ended the server. Each
  // field the protocol reads gets every JSON type, for every command and every kind of client.
  AcquisitionService svc{with_default_adapters()};
  const TokenStore tokens = TokenStore::single("op", Role::operator_, new_token());
  const std::vector<std::string> commands{"hello",       "auth",        "status", "configure",
                                          "start",       "stop",        "reset",  "subscribe",
                                          "unsubscribe", "diagnostics", "launch"};
  const std::vector<std::string> fields{"api", "id", "cmd", "token", "config", "events"};
  const std::vector<json> values{5,
                                 -1,
                                 1.5,
                                 "x",
                                 std::string{api_version},
                                 nullptr,
                                 true,
                                 json::array(),
                                 json::array({1}),
                                 json::object(),
                                 json{{"a", 1}}};
  const std::vector<Identity> clients{{}, {"op", Role::operator_}, {"obs", Role::observer}};
  int requests = 0;
  int past_api = 0;  // with "api": "3.0" every request once stopped at the version check
  for (const auto& cmd : commands) {
    for (const auto& field : fields) {
      for (const auto& value : values) {
        for (std::size_t k = 0; k <= clients.size(); ++k) {
          json req{{"api", api_version}, {"id", 1}, {"cmd", cmd}};
          req[field] = value;
          const bool no_auth = k == clients.size();  // the last: a server started with --no-auth
          Session s{"test", no_auth ? Identity{"local", Role::operator_} : clients[k]};
          const TokenStore* store = no_auth ? nullptr : &tokens;
          std::string out;
          ASSERT_NO_THROW(out = handle_request(req.dump(), svc, s, store)) << req.dump();
          EXPECT_EQ(out.find('\n'), std::string::npos) << req.dump();
          const auto r = json::parse(out, nullptr, false);
          ASSERT_TRUE(r.is_object() && r.contains("ok") && r["ok"].is_boolean())
              << req.dump() << " -> " << out;
          // Only a wrong "api" stops at the version check; every other request reaches the
          // command and the field under test.
          const bool refused_api = !r["ok"].get<bool>() && r.contains("error") &&
                                   r["error"].value("code", "") == "unsupported_api";
          const bool api_ok = field != "api" || value == json(std::string{api_version});
          EXPECT_EQ(refused_api, !api_ok) << req.dump() << " -> " << out;
          past_api += refused_api ? 0 : 1;
          ++requests;
        }
      }
    }
  }
  EXPECT_EQ(requests, 11 * 6 * 11 * 4);
  EXPECT_EQ(past_api, 11 * 5 * 11 * 4 + 11 * 4)
      << "all but the ten wrong \"api\" values pass the version check";
  EXPECT_EQ(call(svc, R"({"cmd":"hello"})")["ok"], true) << "and the protocol still answers";
}
// [/snippet:type_confusion]

// [snippet:status_fields_test]
TEST(ControlProtocol, StatusFieldsMatchTheApiVersion) {
  // REQ: SRS-CTL-033
  ServiceOptions o = with_default_adapters();
  o.interval_period = 30ms;
  AcquisitionService svc{o};
  std::set<std::string> seen;
  const auto check = [&](const json& status, const char* when) {
    for (const auto& [name, value] : status.items()) {
      seen.insert(name);
      EXPECT_TRUE(std::any_of(status_fields.begin(), status_fields.end(), [&](const StatusField& f) { return f.name == name; }))
          << when << ": field '" << name << "' is not in status_fields of API " << api_version;
    }
    for (const auto& f : status_fields) {
      if (f.always) {
        EXPECT_TRUE(status.contains(std::string{f.name})) << when << ": no field '" << f.name << "'";
      }
    }
  };
  check(call(svc, R"({"cmd":"status"})")["status"], "idle");
  ASSERT_EQ(
      call(
          svc,
          R"({"cmd":"configure","config":{"schema_version":"3.0","topology":{"nodes":[{"name":"node-0","blocks":[[0,71]]}]},"source":{"type":"synthetic","rate_hz":1e6}}})")
          ["ok"],
      true);
  check(call(svc, R"({"cmd":"status"})")["status"], "configured");
  ASSERT_EQ(call(svc, R"({"cmd":"start"})")["ok"], true);
  json running;
  ASSERT_TRUE(test_support::eventually([&] {
    running = call(svc, R"({"cmd":"status"})")["status"];
    return running.contains("recent_latency_ns");
  }));
  check(running, "running");
  ASSERT_EQ(call(svc, R"({"cmd":"stop"})")["ok"], true);
  ASSERT_TRUE(svc.wait_for(AcqState::configured, test_support::patience));
  check(call(svc, R"({"cmd":"status"})")["status"], "after the run");
  for (const auto& f : status_fields) {
    EXPECT_TRUE(seen.contains(std::string{f.name})) << "status_fields lists '" << f.name << "', which never appeared";
  }
  EXPECT_EQ(call(svc, R"({"cmd":"hello"})")["api"], "4.0");
}
// [/snippet:status_fields_test]

TEST(ControlProtocol, DiagnosticsReturnTheNewestEventsOfTheFlightRecorder) {
  // REQ: SRS-DIAG-003, SRS-DIAG-004
  AcquisitionService svc{with_default_adapters()};
  ASSERT_EQ(
      call(
          svc,
          R"({"cmd":"configure","config":{"schema_version":"3.0","topology":{"nodes":[{"name":"node-0","blocks":[[0,71]]}]},"source":{"type":"synthetic","stop_after_s":0.01}}})")
          ["ok"],
      true);
  ASSERT_EQ(call(svc, R"({"cmd":"start"})")["ok"], true);
  ASSERT_TRUE(svc.wait_for(AcqState::configured, test_support::patience));
  const json r = call(svc, R"({"cmd":"diagnostics","events":1024})");
  ASSERT_EQ(r["ok"], true) << r.dump();
  const json& d = r["diagnostics"];
  EXPECT_NE(d["server"].get<std::string>().find("minidaq"), std::string::npos);
  EXPECT_FALSE(d["build_id"].get<std::string>().empty());
  EXPECT_GE(d["recorder"]["recorded"].get<std::uint64_t>(), d["events"].size());
  // This run, as the recorder saw it: the commands, the state changes, the run's begin and end.
  std::vector<std::string> seen;
  for (const auto& e : d["events"]) {
    seen.push_back(e["code"].get<std::string>() + " " + e["a"].dump() + " " + e["b"].dump());
  }
  const auto has = [&](const std::string& what) { return std::ranges::find(seen, what) != seen.end(); };
  const auto st = [](AcqState x) { return std::to_string(static_cast<int>(x)); };
  EXPECT_TRUE(has("command " + std::to_string(static_cast<int>(CommandId::configure)) + " 1"));
  EXPECT_TRUE(has("command " + std::to_string(static_cast<int>(CommandId::start)) + " 1"));
  EXPECT_TRUE(has("state " + st(AcqState::idle) + " " + st(AcqState::configured)));
  EXPECT_TRUE(has("state " + st(AcqState::configured) + " " + st(AcqState::running)));
  const std::uint64_t run = call(svc, R"({"cmd":"status"})")["status"]["run_id"].get<std::uint64_t>();
  EXPECT_TRUE(has("run_begin " + std::to_string(run) + " 0"));
  EXPECT_TRUE(has("run_end " + std::to_string(run) + " 1")) << "complete";
  // Oldest first, and only as many as asked.
  for (std::size_t i = 1; i < d["events"].size(); ++i) {
    EXPECT_LE(d["events"][i - 1]["t_ns"], d["events"][i]["t_ns"]);
  }
  EXPECT_EQ(call(svc, R"({"cmd":"diagnostics","events":2})")["diagnostics"]["events"].size(), 2U);
  // The count before the call: the command is traced after its snapshot, and the two operands
  // of EXPECT_EQ may be evaluated in either order (Clang and GCC differ here).
  const std::uint64_t before = flight_recorder().counts().recorded;
  EXPECT_EQ(call(svc, R"({"cmd":"diagnostics"})")["diagnostics"]["events"].size(),
            std::min<std::size_t>(diagnostics_default_events, before));
  for (const char* bad : {R"({"cmd":"diagnostics","events":1025})", R"({"cmd":"diagnostics","events":-1})",
                          R"({"cmd":"diagnostics","events":"5"})", R"({"cmd":"diagnostics","events":1.5})"}) {
    EXPECT_EQ(call(svc, bad)["error"]["code"], "bad_request") << bad;
  }
}

namespace {

using test_support::Client;

// A server whose one operator token the tests know.
struct Secured {
  std::string token = new_token();
  ServerSecurity security{std::make_shared<const TokenStore>(TokenStore::single("test", Role::operator_, token)), nullptr};
};

}  // namespace

TEST(ControlServer, PipelinedRequestsAndManyClients) {
  AcquisitionService svc{with_default_adapters()};
  const Secured sec;
  ControlServer server{svc, 0, sec.security};
  const auto port = server.start();
  ASSERT_TRUE(port) << port.error();
  Client a{*port};
  Client b{*port};
  ASSERT_TRUE(a.ok() && b.ok());
  ASSERT_TRUE(a.auth(sec.token) && b.auth(sec.token));
  // Three requests in one write: three responses, in order.
  a.send(R"({"api":"4.0","id":1,"cmd":"hello"})"
         "\n"
         R"({"api":"4.0","id":2,"cmd":"status"})"
         "\n"
         R"({"api":"4.0","id":3,"cmd":"start"})"
         "\n");
  EXPECT_EQ(json::parse(a.line())["id"], 1);
  EXPECT_EQ(json::parse(a.line())["id"], 2);
  EXPECT_EQ(json::parse(a.line())["id"], 3);
  EXPECT_EQ(b.call({{"id", 7}, {"cmd", "status"}})["status"]["state"], "idle");
}

TEST(ControlServer, AClientThatDisconnectsDoesNotStopTheAcquisition) {
  // REQ: SRS-CTL-023
  AcquisitionService svc{with_default_adapters()};
  const Secured sec;
  ControlServer server{svc, 0, sec.security};
  const auto port = server.start();
  ASSERT_TRUE(port);
  {
    Client c{*port};
    ASSERT_TRUE(c.auth(sec.token));
    ASSERT_EQ(
        c.call(
            {{"cmd", "configure"},
             {"config",
              {{"schema_version", "3.0"},
               {"topology", json::parse(R"({"nodes": [{"name": "node-0", "blocks": [[0, 71]]}]})")},
               {"source", {{"type", "synthetic"}, {"rate_hz", 1e6}}}}}})["ok"],
        true);
    ASSERT_EQ(c.call({{"cmd", "start"}})["state"], "running");
  }  // the client goes away mid-run
  std::this_thread::sleep_for(50ms);  // sleep: hides only (gives a wrong stop the time to happen)
  EXPECT_EQ(svc.state(), AcqState::running);
  Client again{*port};
  ASSERT_TRUE(again.auth(sec.token));
  const auto st = again.call({{"cmd", "status"}});
  EXPECT_EQ(st["status"]["state"], "running");
  EXPECT_EQ(st["status"]["run_id"], 1) << "a new client sees the same run";
  EXPECT_EQ(again.call({{"cmd", "stop"}})["ok"], true);
  EXPECT_TRUE(svc.wait_for(AcqState::configured, test_support::patience));
}

TEST(ControlServer, RecordsEveryCommandWithTheClientsAddress) {
  // REQ: SRS-CTL-032
  std::mutex mu;
  std::vector<AuditRecord> records;
  ServiceOptions opt = with_default_adapters();
  opt.audit = [&](const AuditRecord& r) {
    const std::lock_guard lock{mu};
    records.push_back(r);
  };
  AcquisitionService svc{std::move(opt)};
  const Secured sec;
  ControlServer server{svc, 0, sec.security};
  const auto port = server.start();
  ASSERT_TRUE(port);
  Client c{*port};
  ASSERT_TRUE(c.ok());
  ASSERT_TRUE(c.auth(sec.token));
  EXPECT_EQ(c.call({{"cmd", "start"}})["ok"], false);  // rejected: not configured
  EXPECT_EQ(
      c.call(
          {{"cmd", "configure"},
           {"config",
            {{"schema_version", "3.0"},
             {"topology", json::parse(R"({"nodes": [{"name": "node-0", "blocks": [[0, 71]]}]})")},
             {"source", {{"type", "synthetic"}}}}}})["ok"],
      true);
  EXPECT_EQ(
      c.call(
          {{"cmd", "configure"},
           {"config",
            {{"schema_version", "3.0"},
             {"topology", json::parse(R"({"nodes": [{"name": "node-0", "blocks": [[0, 71]]}]})")},
             {"sorce", {}}}}})["ok"],
      false);
  EXPECT_EQ(c.call({{"cmd", "reset"}})["ok"], true);
  const std::lock_guard lock{mu};
  std::vector<std::pair<std::string, bool>> seen;
  for (const auto& r : records) {
    if (r.action != "configure" && r.action != "start" && r.action != "stop" && r.action != "reset") {
      continue;  // transitions, connections: recorded too, not commands
    }
    EXPECT_TRUE(r.who.starts_with("test@tcp:127.0.0.1:")) << r.action << " by " << r.who << ": identity and address";
    seen.emplace_back(r.action, r.ok);
  }
  const std::vector<std::pair<std::string, bool>> expected{
      {"start", false}, {"configure", true}, {"configure", false}, {"reset", true}};
  EXPECT_EQ(seen, expected);
}

TEST(ControlServer, OverlongRequestClosesOnlyThatConnection) {
  // REQ: SRS-CTL-021
  AcquisitionService svc{with_default_adapters()};
  const Secured sec;
  ControlServer server{svc, 0, sec.security};
  const auto port = server.start();
  ASSERT_TRUE(port);
  Client bad{*port};
  Client good{*port};
  bad.send(std::string(max_request_bytes + 10, 'x'));
  const std::string l = bad.line();
  ASSERT_FALSE(l.empty());
  EXPECT_EQ(json::parse(l)["error"]["message"], "request too long");
  EXPECT_EQ(bad.line(), "") << "then the server closes the connection";
  EXPECT_EQ(good.call({{"cmd", "hello"}})["ok"], true);
}

TEST(ControlServer, RefusesClientsBeyondTheLimit) {
  AcquisitionService svc{with_default_adapters()};
  const Secured sec;
  ControlServer server{svc, 0, sec.security, "127.0.0.1", 2};
  const auto port = server.start();
  ASSERT_TRUE(port);
  Client a{*port};
  Client b{*port};
  ASSERT_EQ(a.call({{"cmd", "hello"}})["ok"], true);
  ASSERT_EQ(b.call({{"cmd", "hello"}})["ok"], true);
  Client c{*port};
  const std::string l = c.line();
  ASSERT_FALSE(l.empty());
  EXPECT_EQ(json::parse(l)["error"]["code"], "busy");
}

TEST(ControlServer, BadBindAddressIsReported) {
  AcquisitionService svc{with_default_adapters()};
  const Secured sec;
  ControlServer server{svc, 0, sec.security, "not-an-address"};
  const auto r = server.start();
  ASSERT_FALSE(r);
  EXPECT_NE(r.error().find("bad bind address"), std::string::npos);
}

namespace {
const json one_node_config{
    {"schema_version", "3.0"},
    {"topology", json::parse(R"({"nodes": [{"name": "node-0", "blocks": [[0, 71]]}]})")},
    {"source", {{"type", "synthetic"}, {"rate_hz", 1e5}}}};
}  // namespace

TEST(ControlProtocol, SubscribeAnswersWithASnapshotAndTheSequence) {
  // REQ: SRS-CTL-024
  AcquisitionService svc{with_default_adapters()};
  Session observer{"test", {"watch", Role::observer}};
  auto ask = [&](Session& s, json req) {
    req["api"] = api_version;
    return json::parse(handle_request(req.dump(), svc, s, nullptr));
  };
  auto r =
      ask(observer, {{"id", 1}, {"cmd", "subscribe"}, {"events", {"state", "fault", "state"}}});
  ASSERT_EQ(r["ok"], true) << r.dump();
  EXPECT_EQ(r["id"], 1);
  EXPECT_EQ(r["state"], "idle");
  EXPECT_EQ(r["events"], json({"state", "fault"})) << "each kind once";
  EXPECT_EQ(r["snapshot"]["state"], "idle");
  EXPECT_TRUE(r["snapshot"]["fault"].is_null());
  EXPECT_EQ(r["snapshot"]["integrity"]["complete"], true);
  ASSERT_NE(observer.subscription, nullptr);
  const std::uint64_t seq = r["seq"].get<std::uint64_t>();
  EXPECT_EQ(seq, svc.events().seq() - 1) << "the subscribe audit entry came after the snapshot";

  Session op{"test", {"op", Role::operator_}};
  ASSERT_EQ(ask(op, {{"cmd", "configure"}, {"config", one_node_config}})["ok"], true);
  const auto events = observer.subscription->take();
  ASSERT_EQ(events.size(), 1U) << "a state event, and no audit entry: not subscribed";
  const json line = json::parse(event_line(events[0]));
  EXPECT_EQ(line["api"], api_version);
  EXPECT_EQ(line["event"], "state");
  EXPECT_EQ(line["state"], "configured");
  EXPECT_EQ(line["from"], "idle");
  EXPECT_GT(line["seq"].get<std::uint64_t>(), seq);
  EXPECT_FALSE(line.contains("id")) << "an event answers no request";

  for (const json& bad :
       {json(nullptr), json::array(), json({"state", "weather"}), json("state")}) {
    r = ask(observer, {{"cmd", "subscribe"}, {"events", bad}});
    EXPECT_EQ(r["error"]["code"], "bad_request") << bad.dump();
  }
  Session nobody{"test", {}};
  EXPECT_EQ(ask(nobody, {{"cmd", "subscribe"}, {"events", {"audit"}}})["error"]["code"],
            "unauthenticated")
      << "the observer role, as for status";
  EXPECT_EQ(nobody.subscription, nullptr);
  r = ask(observer, {{"cmd", "unsubscribe"}});
  EXPECT_EQ(r["ok"], true);
  EXPECT_EQ(r["subscribed"], true);
  EXPECT_EQ(observer.subscription, nullptr);
  EXPECT_EQ(ask(observer, {{"cmd", "hello"}})["commands"].size(), 10U);
}

// [snippet:response-after-events-test]
TEST(ControlServer, AResponseFollowsTheEventsItsCommandCaused) {
  // REQ: SRS-CTL-025, SRS-CTL-024
  AcquisitionService svc{with_default_adapters()};
  const Secured sec;
  ControlServer server{svc, 0, sec.security};
  const auto port = server.start();
  ASSERT_TRUE(port);
  Client a{*port};
  Client b{*port};
  ASSERT_TRUE(a.auth(sec.token) && b.auth(sec.token));
  ASSERT_EQ(a.call({{"cmd", "subscribe"}, {"events", {"state"}}})["ok"], true);
  ASSERT_EQ(b.call({{"cmd", "subscribe"}, {"events", {"state", "integrity"}}})["ok"], true);
  // a's command: a reads the event before the response, and b has the event too.
  a.send(json{{"api", api_version}, {"id", 9}, {"cmd", "configure"}, {"config", one_node_config}}
             .dump() +
         "\n");
  json first = json::parse(a.line());
  EXPECT_EQ(first["event"], "state") << first.dump();
  EXPECT_EQ(first["state"], "configured");
  json response = json::parse(a.line());
  EXPECT_EQ(response["id"], 9);
  EXPECT_EQ(response["ok"], true);
  json at_b = json::parse(b.line());
  EXPECT_EQ(at_b["event"], "state");
  EXPECT_EQ(at_b["seq"], first["seq"]) << "one sequence for the whole server";
  // Events the monitor publishes later reach both without any request.
  json cfg = one_node_config;
  cfg["source"]["stop_after_s"] = 0.01;
  ASSERT_EQ(a.call({{"cmd", "reset"}})["ok"], true);
  ASSERT_EQ(a.call({{"cmd", "configure"}, {"config", cfg}})["ok"], true);
  ASSERT_EQ(a.call({{"cmd", "start"}})["ok"], true);
  std::vector<std::string> kinds;
  std::uint64_t seq = at_b["seq"].get<std::uint64_t>();
  for (;;) {
    const std::string l = b.line();
    ASSERT_FALSE(l.empty()) << "the run ends by itself, and b is told";
    const json e = json::parse(l);
    EXPECT_GT(e["seq"].get<std::uint64_t>(), seq);
    seq = e["seq"].get<std::uint64_t>();
    kinds.push_back(e["event"].get<std::string>() +
                    (e.contains("state") ? ":" + e["state"].get<std::string>() : ""));
    if (kinds.back() == "state:configured" && kinds.size() > 2) {
      break;
    }
  }
  const std::vector<std::string> want{"state:idle", "state:configured", "state:running",
                                      "integrity", "state:configured"};
  EXPECT_EQ(kinds, want) << "the verdict before the state a waiter waits for";
  // A subscriber that goes away is forgotten.
  b.close();
  ASSERT_TRUE(test_support::eventually([&] {
    (void)a.call({{"cmd", "status"}});
    return svc.events().subscriptions() == 1U;
  }));
}
// [/snippet:response-after-events-test]

TEST(ControlServer, ASubscriberThatNeverReadsLosesEventsAndSlowsNobody) {
  // REQ: SRS-CTL-026
  AcquisitionService svc{with_default_adapters()};
  const Secured sec;
  ControlServer server{svc, 0, sec.security};
  const auto port = server.start();
  ASSERT_TRUE(port);
  Client idle{*port};
  Client busy{*port};
  ASSERT_TRUE(idle.auth(sec.token) && busy.auth(sec.token));
  ASSERT_EQ(idle.call({{"cmd", "subscribe"}, {"events", {"audit", "state"}}})["ok"], true);
  // idle reads nothing from now on, while busy works the service hard.
  // clock: measure (how long the busy client's commands take)
  const auto t0 = std::chrono::steady_clock::now();
  double slowest_ms = 0;
  for (int i = 0; i < 3'000; ++i) {
    // clock: measure
    const auto t = std::chrono::steady_clock::now();
    ASSERT_EQ(busy.call({{"cmd", "configure"}, {"config", one_node_config}})["ok"], true) << i;
    ASSERT_EQ(busy.call({{"cmd", "reset"}})["ok"], true) << i;
    // clock: measure
    const auto took = std::chrono::steady_clock::now() - t;
    slowest_ms = std::max(slowest_ms, std::chrono::duration<double, std::milli>(took).count());
  }
  RecordProperty("slowest_pair_ms", std::to_string(slowest_ms));
  // clock: measure
  const auto all_pairs = std::chrono::steady_clock::now() - t0;
  RecordProperty("all_pairs_s", std::to_string(std::chrono::duration<double>(all_pairs).count()));
  // The requirement is that no command waits for the reader, which the slowest pair shows. The
  // time of all 3,000 pairs is the machine's speed: it was bounded at 60 s, and the stress run
  // under ThreadSanitizer took 99 s with every pair well under a second (MDQ-PR-124).
  EXPECT_LT(slowest_ms, 1'000.0) << "no command waited for the reader that does not read";
  // Now idle reads: what it has missed is said in one events_lost, and it continues after it.
  bool told = false;
  std::uint64_t last = 0;
  for (;;) {
    const std::string l = idle.line();
    if (l.empty()) {
      break;  // nothing more within the client's 5 s
    }
    const json e = json::parse(l);
    if (e["event"] == "events_lost") {
      told = true;
      EXPECT_GT(e["count"].get<std::uint64_t>(), 0U);
      last = e["last_seq"].get<std::uint64_t>();
      continue;
    }
    if (last != 0) {
      EXPECT_EQ(e["seq"].get<std::uint64_t>(), last + 1) << "a gap only where events_lost said";
    }
    last = e["seq"].get<std::uint64_t>();
    if (told && last == svc.events().seq()) {
      break;
    }
  }
  EXPECT_TRUE(told);
  EXPECT_EQ(idle.call({{"cmd", "status"}})["status"]["state"], "idle")
      << "and it can resynchronize";
}
