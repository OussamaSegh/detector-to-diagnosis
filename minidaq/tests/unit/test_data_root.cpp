// SPDX-License-Identifier: MIT
// The data root (CR-0048): every file path a control client gives stays below one directory.
#include <gtest/gtest.h>

#include <unistd.h>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include "minidaq/control/acquisition_service.hpp"
#include "minidaq/control/adapters.hpp"
#include "minidaq/control/data_root.hpp"

using namespace minidaq;
using namespace minidaq::control;
namespace fs = std::filesystem;

namespace {

// A fresh directory with a data root `root` and a directory `outside` beside it.
class Tree {
 public:
  Tree() {
    std::string tmpl = (fs::temp_directory_path() / "minidaq-data-root-XXXXXX").string();
    base_ = ::mkdtemp(tmpl.data());
    fs::create_directories(base_ / "root" / "runs");
    fs::create_directories(base_ / "outside");
    std::ofstream{base_ / "outside" / "secret.txt"} << "not for clients\n";
  }
  ~Tree() {
    std::error_code ec;
    fs::remove_all(base_, ec);
  }
  Tree(const Tree&) = delete;
  Tree& operator=(const Tree&) = delete;
  [[nodiscard]] fs::path root() const { return fs::canonical(base_ / "root"); }
  [[nodiscard]] fs::path outside() const { return fs::canonical(base_ / "outside"); }
  [[nodiscard]] fs::path base() const { return base_; }

 private:
  fs::path base_;
};

DataRoot open_root(const Tree& t) {
  auto r = DataRoot::open(t.root());
  EXPECT_TRUE(r) << (r ? "" : r.error());
  return std::move(*r);
}

struct Audit {
  std::mutex mu;
  std::vector<AuditRecord> records;
  AuditSink sink() {
    return [this](const AuditRecord& r) {
      const std::lock_guard lock{mu};
      records.push_back(r);
    };
  }
  bool refused(std::string_view action, std::string_view part) {
    const std::lock_guard lock{mu};
    return std::ranges::any_of(records, [&](const AuditRecord& r) {
      return r.action == action && !r.ok && r.detail.find(part) != std::string::npos;
    });
  }
};

config::AcquisitionConfig small() {
  config::AcquisitionConfig c;
  c.pipeline.batch_size = 512;
  c.pipeline.batches_per_channel = 8;
  return c;
}

}  // namespace

TEST(DataRoot, APathBelowTheRootIsAcceptedInItsCanonicalForm) {
  // REQ: SRS-SEC-010
  const Tree t;
  const DataRoot root = open_root(t);
  EXPECT_EQ(root.resolve("runs").value(), t.root() / "runs");
  EXPECT_EQ(root.resolve((t.root() / "runs").string()).value(), t.root() / "runs");
  EXPECT_EQ(root.resolve(".").value(), t.root());
  EXPECT_EQ(root.resolve("runs/not-made-yet").value(), t.root() / "runs" / "not-made-yet");
  const auto empty = root.resolve("");
  ASSERT_FALSE(empty) << "an empty path is not the root";
  EXPECT_NE(empty.error().find("is not a path"), std::string::npos) << empty.error();
}

TEST(DataRoot, APathOutsideTheRootIsRefused) {
  // REQ: SRS-SEC-010
  const Tree t;
  const DataRoot root = open_root(t);
  for (const std::string& p :
       {t.outside().string(), std::string{"/etc"}, (t.outside() / "secret.txt").string(),
        t.root().string() + "-and-more"}) {
    const auto r = root.resolve(p);
    ASSERT_FALSE(r) << p;
    EXPECT_NE(r.error().find("outside the data root"), std::string::npos) << r.error();
  }
}

TEST(DataRoot, ADotDotComponentIsRefusedEvenWhereItWouldStayInside) {
  // REQ: SRS-SEC-010
  const Tree t;
  const DataRoot root = open_root(t);
  for (const std::string& p : {std::string{"../outside"}, std::string{"runs/../runs"},
                               (t.root() / "runs" / ".." / "runs").string()}) {
    const auto r = root.resolve(p);
    ASSERT_FALSE(r) << p;
    EXPECT_NE(r.error().find("\"..\""), std::string::npos) << r.error();
  }
}

TEST(DataRoot, ALinkThatLeavesTheRootIsRefusedWithoutSayingWhereItPoints) {
  // REQ: SRS-SEC-010
  const Tree t;
  fs::create_directory_symlink(t.outside(), t.root() / "escape");
  fs::create_directory_symlink(t.root() / "runs", t.root() / "alias");
  const DataRoot root = open_root(t);
  const auto r = root.resolve("escape/secret.txt");
  ASSERT_FALSE(r);
  EXPECT_NE(r.error().find("\"escape/secret.txt\" is outside the data root"), std::string::npos)
      << r.error();
  EXPECT_EQ(r.error().find(t.outside().string()), std::string::npos)
      << "the refusal names the link's target";
  EXPECT_EQ(root.resolve("alias").value(), t.root() / "runs")
      << "a link that stays inside is followed";
}

TEST(DataRoot, TheRootItselfMustBeADirectoryAndNotALink) {
  // REQ: SRS-SEC-010
  const Tree t;
  fs::create_directory_symlink(t.root(), t.base() / "root-link");
  EXPECT_FALSE(DataRoot::open(t.base() / "root-link"));
  EXPECT_FALSE(DataRoot::open(t.outside() / "secret.txt"));
  EXPECT_FALSE(DataRoot::open(t.base() / "missing"));
  EXPECT_TRUE(DataRoot::open(t.root()));
}

TEST(DataRoot, ConfigureRefusesEachClientPathOutsideTheRootAndAuditsIt) {
  // REQ: SRS-SEC-010
  const Tree t;
  Audit audit;
  ServiceOptions o = with_default_adapters();
  o.audit = audit.sink();
  o.data_root = open_root(t);
  AcquisitionService svc{std::move(o)};
  const std::string secret = (t.outside() / "secret.txt").string();
  struct Case {
    std::string_view member;
    void (*set)(config::AcquisitionConfig&, const std::string&);
  };
  const std::vector<Case> cases{
      {"/output/directory",
       [](config::AcquisitionConfig& c, const std::string& p) { c.output.directory = p; }},
      {"/calibration/file",
       [](config::AcquisitionConfig& c, const std::string& p) { c.calibration.file = p; }},
      {"/rt_profile_file",
       [](config::AcquisitionConfig& c, const std::string& p) { c.rt_profile_file = p; }}};
  for (const auto& k : cases) {
    auto c = small();
    k.set(c, secret);
    const auto r = svc.configure(c, "client-a");
    ASSERT_FALSE(r.ok) << k.member;
    EXPECT_EQ(r.code, "config_error");
    EXPECT_TRUE(r.message.starts_with(std::string{k.member} + ": ")) << r.message;
    EXPECT_NE(r.message.find("outside the data root"), std::string::npos) << r.message;
    EXPECT_EQ(svc.state(), AcqState::idle);
    EXPECT_TRUE(audit.refused("configure", k.member)) << k.member;
  }
  auto c = small();
  c.output.directory = "runs";
  EXPECT_TRUE(svc.configure(c, "client-a").ok) << "a relative directory is taken below the root";
}

TEST(DataRoot, ASignatureBesideATableInsideThatLinksOutsideIsRefused) {
  // REQ: SRS-SEC-010
  const Tree t;
  std::ofstream{t.root() / "cal.json"} << "{}\n";
  fs::create_symlink(t.outside() / "secret.txt", t.root() / "cal.json.sig");
  ServiceOptions o = with_default_adapters();
  o.data_root = open_root(t);
  bool verified = false;
  o.calibration_verifier = [&verified](std::string_view,
                                       std::string_view) -> std::optional<std::string> {
    verified = true;
    return std::nullopt;
  };
  AcquisitionService svc{std::move(o)};
  auto c = small();
  c.calibration.file = "cal.json";
  c.calibration.scanner_serial = "MDQ-REF-0001";
  const auto r = svc.configure(c, "client-a");
  EXPECT_FALSE(r.ok);
  EXPECT_EQ(r.code, "config_error");
  EXPECT_TRUE(r.message.starts_with("/calibration/file: signature: ")) << r.message;
  EXPECT_NE(r.message.find("outside the data root"), std::string::npos) << r.message;
  EXPECT_FALSE(verified) << "the file outside was read as a signature";
}

TEST(DataRoot, StartRefusesAnOutputDirectoryReplacedByALinkSinceConfigure) {
  // REQ: SRS-SEC-010
  const Tree t;
  ServiceOptions o = with_default_adapters();
  o.data_root = open_root(t);
  AcquisitionService svc{std::move(o)};
  auto c = small();
  c.output.directory = "later";  // not made yet: accepted, and checked again at start
  ASSERT_TRUE(svc.configure(c, "client-a").ok);
  fs::create_directory_symlink(t.outside(), t.root() / "later");
  const auto r = svc.start("client-a");
  EXPECT_FALSE(r.ok);
  EXPECT_EQ(r.code, "config_error");
  EXPECT_TRUE(r.message.starts_with("/output/directory: ")) << r.message;
  EXPECT_EQ(svc.state(), AcqState::configured);
}

TEST(DataRoot, StartRefusesAnOutputDirectoryReplacedByALinkThatStaysInside) {
  // REQ: SRS-SEC-010
  // The 3.0.0 coverage review: a link to another directory inside the root resolves, but to a
  // directory other than the one configured, and the start must see that too.
  const Tree t;
  ServiceOptions o = with_default_adapters();
  o.data_root = open_root(t);
  AcquisitionService svc{std::move(o)};
  auto c = small();
  c.output.directory = "later";
  ASSERT_TRUE(svc.configure(c, "client-a").ok);
  fs::create_directory_symlink(t.root() / "runs", t.root() / "later");
  const auto r = svc.start("client-a");
  EXPECT_FALSE(r.ok);
  EXPECT_EQ(r.code, "config_error");
  EXPECT_NE(r.message.find("is no longer the directory configured"), std::string::npos)
      << r.message;
  EXPECT_EQ(svc.state(), AcqState::configured);
}

TEST(DataRoot, EveryPathMemberOfTheConfigurationSchemaIsConfined) {
  // REQ: SRS-SEC-010
  // The invariant that CodeQL's path-injection filter rests on (CR-0048): a string member named
  // like a path is one of the members the service confines. A new one fails here until it is.
  std::ifstream in{MINIDAQ_SOURCE_DIR "/docs/architecture/acquisition-config.schema.json"};
  const auto schema = nlohmann::json::parse(in);
  std::vector<std::string> found;
  const auto path_like = [](std::string_view name) {
    return std::ranges::any_of(std::array<std::string_view, 4>{"directory", "dir", "file", "path"},
                               [&](std::string_view end) { return name.ends_with(end); });
  };
  const auto walk = [&](const auto& self, const nlohmann::json& node,
                        const std::string& pointer) -> void {
    if (!node.is_object()) {
      return;
    }
    if (const auto p = node.find("properties"); p != node.end() && p->is_object()) {
      for (const auto& [name, sub] : p->items()) {
        if (sub.is_object() && sub.value("type", "") == "string" && path_like(name)) {
          found.push_back(pointer + "/" + name);
        }
        self(self, sub, pointer + "/" + name);
      }
    }
    for (const char* key : {"items", "additionalProperties"}) {
      if (const auto it = node.find(key); it != node.end()) {
        self(self, *it, pointer + "/*");
      }
    }
    for (const char* key : {"$defs", "definitions"}) {
      if (const auto it = node.find(key); it != node.end() && it->is_object()) {
        for (const auto& [name, sub] : it->items()) {
          self(self, sub, "#" + name);
        }
      }
    }
  };
  walk(walk, schema, "");
  ASSERT_FALSE(found.empty()) << "the schema has no path member: the walk is wrong";
  for (const auto& member : found) {
    EXPECT_NE(std::ranges::find(confined_members, member), confined_members.end())
        << member << " is a path a client gives and is not confined by the data root";
  }
}
