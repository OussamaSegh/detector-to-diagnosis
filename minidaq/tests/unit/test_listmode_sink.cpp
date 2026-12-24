// SPDX-License-Identifier: MIT
// The list-mode sink with file operations that can be made to fail: a full
// disk, short writes, a slow disk. And once with the real file system.
#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <random>
#include <string>
#include <thread>

#include <unistd.h>
#include <vector>

#include <nlohmann/json.hpp>

#include "minidaq/control/acquisition_service.hpp"
#include "minidaq/control/adapters.hpp"
#include "minidaq/control/listmode_sink.hpp"
#include "minidaq/format/list_mode.hpp"
#include "minidaq/core/geometry.hpp"
#include "calibration_fixture.hpp"
#include "eventually.hpp"

using namespace minidaq;
using namespace minidaq::control;
using namespace std::chrono_literals;

namespace {

// An in-memory file system that records every call, for the ordering checks,
// and fails on demand.
struct Disk {
  std::mutex mu;
  std::map<std::string, std::vector<std::byte>> files;
  std::map<int, std::string> open;
  std::vector<std::string> log;  // "create a", "sync a", "close a", "rename a b", "syncdir d"
  int next_fd = 3;
  std::size_t capacity = SIZE_MAX;   // bytes, all files together: ENOSPC beyond
  std::size_t max_write = SIZE_MAX;  // a short write returns at most this many bytes
  std::chrono::microseconds write_delay{0};
  std::size_t used = 0;
};

class FakeOps final : public FileOps {
 public:
  explicit FakeOps(Disk& d) : d_{d} {}
  Expected<int, int> create(const std::string& path) override {
    const std::lock_guard lock{d_.mu};
    if (d_.files.count(path) != 0) {
      return Unexpected{EEXIST};
    }
    d_.files[path];
    d_.open[d_.next_fd] = path;
    d_.log.push_back("create " + path);
    return d_.next_fd++;
  }
  Expected<std::size_t, int> write(int fd, std::span<const std::byte> data) override {
    if (d_.write_delay.count() > 0) {
      std::this_thread::sleep_for(d_.write_delay);  // sleep: device (a slow disk)
    }
    const std::lock_guard lock{d_.mu};
    if (d_.used >= d_.capacity) {
      return Unexpected{ENOSPC};
    }
    const std::size_t n = std::min({data.size(), d_.max_write, d_.capacity - d_.used});
    auto& f = d_.files[d_.open.at(fd)];
    f.insert(f.end(), data.begin(), data.begin() + static_cast<std::ptrdiff_t>(n));
    d_.used += n;
    return n;
  }
  int sync(int fd) override { return note("sync " + d_.open.at(fd)); }
  int close(int fd) override {
    const std::lock_guard lock{d_.mu};
    d_.log.push_back("close " + d_.open.at(fd));
    d_.open.erase(fd);
    return 0;
  }
  int rename_no_replace(const std::string& from, const std::string& to) override {
    const std::lock_guard lock{d_.mu};
    if (d_.files.count(to) != 0) {
      return EEXIST;
    }
    d_.files[to] = std::move(d_.files.at(from));
    d_.files.erase(from);
    d_.log.push_back("rename " + from + " " + to);
    return 0;
  }
  int sync_directory(const std::string& dir) override { return note("syncdir " + dir); }

 private:
  int note(std::string s) {
    const std::lock_guard lock{d_.mu};
    d_.log.push_back(std::move(s));
    return 0;
  }
  Disk& d_;
};

ListModeSinkConfig small_config() {
  ListModeSinkConfig c;
  c.directory = "/d";
  c.prefix = "t";
  c.run_name = "run1";
  c.metadata = {{"format", "MDQ-L2"}};
  c.records_per_block = 64;
  c.buffers = 4;
  return c;
}

std::vector<Coincidence> stream(std::size_t n, std::uint64_t seed = 1) {
  std::mt19937_64 rng{seed};
  std::uniform_int_distribution<std::uint32_t> crystal(0, 18431);
  std::uniform_int_distribution<std::int64_t> gap(0, 200'000);
  std::vector<Coincidence> v;
  std::int64_t t = 0;
  for (std::size_t i = 0; i < n; ++i) {
    t += gap(rng);
    v.push_back(Coincidence{Single{Picoseconds{t}, CrystalId{crystal(rng)}, KeV{511.0F}},
                            Single{Picoseconds{t + 1000}, CrystalId{crystal(rng)}, KeV{450.0F}},
                            i % 5 == 0 ? CoincidenceKind::delayed : CoincidenceKind::prompt});
  }
  return v;
}

void write_in_batches(ListModeSink& s, const std::vector<Coincidence>& v, std::size_t batch = 100) {
  for (std::size_t i = 0; i < v.size(); i += batch) {
    s.write(std::span{v}.subspan(i, std::min(batch, v.size() - i)));
  }
}

struct ReadBack {
  std::vector<Coincidence> events;
  listmode::ReaderStats stats;
  std::size_t issues = 0;
  std::string metadata;
  std::vector<std::pair<std::uint8_t, std::uint8_t>> nodes;  // of each event, MDQ-L2
  std::vector<listmode::Tag> tags;                           // also in events, as written
};

ReadBack read_file(std::span<const std::byte> bytes) {
  listmode::Reader r{bytes};
  ReadBack out;
  if (!r.header()) {
    out.issues = 1;
    return out;
  }
  out.metadata = std::string{r.header()->metadata};
  listmode::BlockView b;
  while (r.next(b)) {
    for (std::size_t i = 0; i < b.record_count(); ++i) {
      const auto rec = listmode::decode_record(b, i);
      if (rec.is_tag) {
        out.tags.push_back(rec.tag);
      }
      out.events.push_back(rec.event);
      out.nodes.emplace_back(rec.node_a, rec.node_b);
    }
  }
  out.stats = r.stats();
  out.issues = r.issues().size();
  return out;
}

std::size_t index_of(const std::vector<std::string>& log, const std::string& entry) {
  return static_cast<std::size_t>(std::find(log.begin(), log.end(), entry) - log.begin());
}

}  // namespace

TEST(ListModeSink, WritesEveryCoincidenceAndClosesTheRun) {
  // REQ: SRS-OUT-001
  Disk disk;
  auto s = ListModeSink::open(small_config(), std::make_unique<FakeOps>(disk));
  ASSERT_TRUE(s) << s.error();
  const auto in = stream(10'000);
  write_in_batches(**s, in);
  EXPECT_EQ((*s)->close(""), std::nullopt);
  ASSERT_EQ((*s)->files(), std::vector<std::string>{"/d/t-run1-0000.mdql"});
  EXPECT_EQ(disk.files.count("/d/t-run1-0000.mdql.part"), 0U);
  const auto back = read_file(disk.files.at("/d/t-run1-0000.mdql"));
  EXPECT_EQ(back.issues, 0U);
  EXPECT_TRUE(back.stats.end_of_run);
  ASSERT_EQ(back.events, in) << "times, crystals, kinds and these energies survive exactly";
  const auto st = (*s)->stats();
  EXPECT_EQ(st.coincidences, in.size());
  EXPECT_EQ(st.blocks, (in.size() + 63) / 64);
  EXPECT_EQ(st.files, 1U);
  EXPECT_EQ(st.bytes, disk.files.at("/d/t-run1-0000.mdql").size());
  const auto meta = nlohmann::json::parse(back.metadata);
  EXPECT_EQ(meta["format"], "MDQ-L2");
  EXPECT_EQ(meta["file"]["segment"], 0);
  EXPECT_EQ((*s)->close(""), std::nullopt) << "a second close changes nothing";
}

TEST(ListModeSink, RotatesFilesAndEndsEachWithAClosingBlock) {
  // REQ: SRS-OUT-002
  Disk disk;
  auto cfg = small_config();
  cfg.max_file_bytes = 20'000;
  auto s = ListModeSink::open(cfg, std::make_unique<FakeOps>(disk));
  ASSERT_TRUE(s) << s.error();
  const auto in = stream(10'000);
  write_in_batches(**s, in, 333);
  ASSERT_EQ((*s)->close(""), std::nullopt);
  const auto files = (*s)->files();
  ASSERT_GT(files.size(), 5U);
  std::vector<Coincidence> all;
  for (std::size_t k = 0; k < files.size(); ++k) {
    const auto& bytes = disk.files.at(files[k]);
    EXPECT_LE(bytes.size(), cfg.max_file_bytes) << files[k];
    const auto back = read_file(bytes);
    EXPECT_EQ(back.issues, 0U) << files[k] << ": every file's sequence numbers start at 0";
    EXPECT_TRUE(back.stats.end_of_file) << files[k];
    EXPECT_EQ(back.stats.end_of_run, k + 1 == files.size()) << files[k];
    EXPECT_EQ(nlohmann::json::parse(back.metadata)["file"]["segment"], k);
    all.insert(all.end(), back.events.begin(), back.events.end());
  }
  EXPECT_EQ(all, in) << "nothing lost or repeated at the file boundaries";
}

TEST(ListModeSink, MakesEachFileDurableBeforeItsFinalName) {
  // REQ: SRS-OUT-003
  for (const auto policy : {FsyncPolicy::close, FsyncPolicy::interval}) {
    Disk disk;
    auto cfg = small_config();
    cfg.fsync = policy;
    cfg.fsync_every_blocks = 10;
    cfg.max_file_bytes = 40'000;
    auto s = ListModeSink::open(cfg, std::make_unique<FakeOps>(disk));
    ASSERT_TRUE(s) << s.error();
    write_in_batches(**s, stream(5'000));
    ASSERT_EQ((*s)->close(""), std::nullopt);
    const auto& log = disk.log;
    for (const auto& f : (*s)->files()) {
      const auto part = f + ".part";
      SCOPED_TRACE(f);
      const auto renamed = index_of(log, "rename " + part + " " + f);
      ASSERT_LT(renamed, log.size());
      EXPECT_LT(index_of(log, "close " + part), renamed);
      // Data on disk, then the name, then the name on disk.
      EXPECT_LT(index_of(log, "sync " + part), index_of(log, "close " + part));
      EXPECT_LT(renamed, static_cast<std::size_t>(std::find(log.begin() + static_cast<std::ptrdiff_t>(renamed),
                                                            log.end(), "syncdir /d") -
                                                  log.begin()));
    }
    const auto syncs = static_cast<std::uint64_t>(std::count_if(log.begin(), log.end(), [](const std::string& e) {
      return e.rfind("sync /", 0) == 0 && e.ends_with(".mdql.part");
    }));
    EXPECT_EQ((*s)->stats().fsyncs, syncs + 1) << "and one for the run record";
    const auto blocks = (*s)->stats().blocks;
    const auto files = (*s)->files().size();
    if (policy == FsyncPolicy::close) {
      EXPECT_EQ(syncs, files);
    } else {
      // One per file, plus one per 10 blocks within each file (the count restarts in a new file).
      EXPECT_GT(syncs, files);
      EXPECT_LE(syncs, files + blocks / 10);
      EXPECT_GE(syncs, files + (blocks - 9 * files) / 10);
    }
  }
}

TEST(ListModeSink, CallsNoFsyncWithThePolicyNone) {
  // REQ: SRS-OUT-003
  // Only a development build accepts this policy (SRS-PLT-013); the rename still comes last.
  Disk disk;
  auto cfg = small_config();
  cfg.fsync = FsyncPolicy::none;
  cfg.max_file_bytes = 40'000;
  auto s = ListModeSink::open(cfg, std::make_unique<FakeOps>(disk));
  ASSERT_TRUE(s) << s.error();
  write_in_batches(**s, stream(5'000));
  ASSERT_EQ((*s)->close(""), std::nullopt);
  const auto& log = disk.log;
  ASSERT_FALSE((*s)->files().empty());
  for (const auto& f : (*s)->files()) {
    const auto part = f + ".part";
    SCOPED_TRACE(f);
    const auto renamed = index_of(log, "rename " + part + " " + f);
    ASSERT_LT(renamed, log.size());
    EXPECT_LT(index_of(log, "close " + part), renamed);
    EXPECT_EQ(index_of(log, "sync " + part), log.size());
  }
  EXPECT_EQ((*s)->stats().fsyncs, 0U);
}

TEST(ListModeSink, ShortWritesAreCompleted) {
  // REQ: SRS-OUT-004
  Disk disk;
  disk.max_write = 7;
  auto s = ListModeSink::open(small_config(), std::make_unique<FakeOps>(disk));
  ASSERT_TRUE(s) << s.error();
  const auto in = stream(2'000);
  write_in_batches(**s, in);
  ASSERT_EQ((*s)->close(""), std::nullopt);
  EXPECT_EQ(read_file(disk.files.at("/d/t-run1-0000.mdql")).events, in);
}

TEST(ListModeSink, AFullDiskIsAFaultAndTheFileStaysPart) {
  // REQ: SRS-OUT-005
  Disk disk;
  disk.capacity = 30'000;
  auto s = ListModeSink::open(small_config(), std::make_unique<FakeOps>(disk));
  ASSERT_TRUE(s) << s.error();
  std::atomic<int> rung{0};  // CR-0044: the service's listener (REQ: SRS-CTL-014)
  EXPECT_TRUE((*s)->set_fault_listener([&] {
    rung.fetch_add(1);
    EXPECT_TRUE((*s)->fault()) << "rung once the fault can be read";
  }));
  const auto in = stream(10'000);
  write_in_batches(**s, in);  // must not hang: after the fault, buffers still come back
  const auto r = (*s)->close("");
  ASSERT_TRUE(r);
  EXPECT_NE(r->find("No space left on device"), std::string::npos) << *r;
  EXPECT_EQ((*s)->fault(), r);
  EXPECT_EQ(rung.load(), 1) << "the first fault rings, the blocks dropped after it do not";
  EXPECT_TRUE((*s)->files().empty());
  ASSERT_EQ(disk.files.count("/d/t-run1-0000.mdql.part"), 1U) << "not renamed: not known to be complete";
  // What did reach the disk is readable up to the last complete block.
  const auto back = read_file(disk.files.at("/d/t-run1-0000.mdql.part"));
  EXPECT_GT(back.events.size(), 1'000U);
  EXPECT_FALSE(back.stats.end_of_file);
  EXPECT_TRUE(std::equal(back.events.begin(), back.events.end(), in.begin())) << "a prefix of the input";
  const auto st = (*s)->stats();
  EXPECT_GT(st.blocks_dropped, 0U);
  EXPECT_EQ(st.blocks + st.blocks_dropped, (in.size() + 63) / 64);
}

TEST(ListModeSink, ASlowDiskSlowsTheWriterDownInsteadOfLosingData) {
  // REQ: SRS-OUT-006
  Disk disk;
  disk.write_delay = 2ms;
  auto cfg = small_config();
  cfg.buffers = 2;
  auto s = ListModeSink::open(cfg, std::make_unique<FakeOps>(disk));
  ASSERT_TRUE(s) << s.error();
  const auto in = stream(3'000);
  write_in_batches(**s, in, 500);
  ASSERT_EQ((*s)->close(""), std::nullopt);
  const auto st = (*s)->stats();
  EXPECT_GT(st.buffer_waits, 0U);
  EXPECT_GT(st.buffer_wait_ns, 10'000'000U) << "about 2 ms per block, 47 blocks";
  EXPECT_EQ(read_file(disk.files.at("/d/t-run1-0000.mdql")).events, in);
}

TEST(ListModeSink, ABlockIsWrittenAtTheLatestAfterTheMaximumDelay) {
  // REQ: SRS-OUT-007
  Disk disk;
  auto cfg = small_config();
  cfg.max_block_delay = 20ms;
  auto s = ListModeSink::open(cfg, std::make_unique<FakeOps>(disk));
  ASSERT_TRUE(s) << s.error();
  const auto in = stream(10);  // far fewer than a block
  (*s)->write(in);
  EXPECT_EQ((*s)->stats().blocks, 0U);
  std::this_thread::sleep_for(30ms);  // sleep: minimum (more than max_block_delay)
  (*s)->write({});  // the pipeline's writer calls write() at least every max_batch_delay
  // clock: deadline
  const auto deadline = std::chrono::steady_clock::now() + 2s;
  while ((*s)->stats().blocks == 0 && std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(1ms);  // sleep: poll
  }
  EXPECT_EQ((*s)->stats().blocks, 1U);
  std::vector<std::byte> on_disk;
  {
    const std::lock_guard lock{disk.mu};
    on_disk = disk.files.at("/d/t-run1-0000.mdql.part");
  }
  EXPECT_EQ(read_file(on_disk).events, in) << "before close, the records are in the file";
  ASSERT_EQ((*s)->close(""), std::nullopt);
}

TEST(ListModeSink, RejectsBadConfigurationsAndExistingFiles) {
  // REQ: SRS-OUT-008
  Disk disk;
  auto bad = small_config();
  bad.run_name = "";
  EXPECT_FALSE(ListModeSink::open(bad, std::make_unique<FakeOps>(disk)));
  bad = small_config();
  bad.max_file_bytes = 1000;  // smaller than one 64-record block
  const auto r = ListModeSink::open(bad, std::make_unique<FakeOps>(disk));
  ASSERT_FALSE(r);
  EXPECT_NE(r.error().find("max_file_bytes"), std::string::npos);
  disk.files["/d/t-run1-0000.mdql.part"] = {};
  const auto exists = ListModeSink::open(small_config(), std::make_unique<FakeOps>(disk));
  ASSERT_FALSE(exists);
  EXPECT_NE(exists.error().find("File exists"), std::string::npos) << exists.error();
}

TEST(ListModeSink, WritesRealFilesThroughTheService) {
  // REQ: SRS-OUT-009, SRS-OUT-011, SRS-OUT-012, SRS-COR-002
  const auto dir = std::filesystem::temp_directory_path() / ("minidaq-lm-" + std::to_string(::getpid()));
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir);
  AcquisitionService svc{with_default_adapters()};
  config::AcquisitionConfig c;
  c.source.rate_hz = 2e6;
  c.source.stop_after_s = 0.1;
  c.output.type = "listmode";
  c.output.directory = dir.string();
  c.output.max_file_mib = 1;
  ASSERT_TRUE(svc.configure(c, "test").ok);
  ASSERT_TRUE(svc.start("test").ok);
  ASSERT_TRUE(svc.wait_for(AcqState::configured, test_support::patience)) << svc.status().dump();
  const auto st = svc.status();
  EXPECT_TRUE(st["fault"].is_null()) << st["fault"];
  const auto written = st["sink_counters"]["coincidences"].get<std::uint64_t>();
  EXPECT_EQ(written, st["stages"][4]["in"].get<std::uint64_t>()) << "the sink got everything the writer did";
  std::uint64_t read = 0;
  int files = 0;
  nlohmann::json record;
  for (const auto& e : std::filesystem::directory_iterator{dir}) {
    if (e.path().string().ends_with(".run.json")) {
      std::ifstream in{e.path()};
      record = nlohmann::json::parse(in);
      continue;
    }
    ASSERT_EQ(e.path().extension(), ".mdql") << e.path() << ": no .part file after a clean run";
    std::ifstream in{e.path(), std::ios::binary};
    const std::vector<char> raw{std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{}};
    const auto back = read_file(std::as_bytes(std::span{raw}));
    EXPECT_EQ(back.issues, 0U);
    read += back.events.size();
    ++files;
    const auto meta = nlohmann::json::parse(back.metadata);
    EXPECT_EQ(meta["configuration"]["output"]["type"], "listmode");
    EXPECT_EQ(meta["simulated"], true) << "the synthetic source is a simulation";
    EXPECT_TRUE(meta["configuration"]["sorter"].contains("multiples")) << "defaults are stored too";
    EXPECT_EQ(meta["calibration"]["id"], "identity") << "no table configured";
    EXPECT_EQ(meta["topology"], meta["configuration"]["topology"])
        << "MDQ-L2: the readout topology";
    EXPECT_EQ(meta["topology"]["nodes"].size(), 1U);
  }
  // The run record: the service's counters, next to the data (SRS-OUT-010).
  ASSERT_TRUE(record.is_object()) << "no run record";
  EXPECT_EQ(record["files"].size(), static_cast<std::size_t>(files));
  EXPECT_EQ(record["sink_counters"]["coincidences"].get<std::uint64_t>(), written);
  EXPECT_TRUE(record["run"]["detector_counters"].is_object()) << record.dump();
  EXPECT_EQ(record["run"]["stages"][4]["in"], st["stages"][4]["in"]);
  EXPECT_EQ(record["run"]["integrity"]["complete"], true) << record["run"]["integrity"];
  // What the corrections need (SRS-COR-002): the sorter's windows and every crystal's singles, the
  // same singles the sorter kept after its energy window.
  const auto& cor = record["run"]["corrections"];
  ASSERT_TRUE(cor.is_object()) << "no corrections in the run record";
  EXPECT_FALSE(st.contains("corrections")) << "only in the record, not in every status report";
  EXPECT_EQ(cor["energy_window_kev"][0], c.sorter.energy_low_kev);
  EXPECT_EQ(cor["coincidence_window_ps"], c.sorter.window_ps);
  ASSERT_EQ(cor["singles_per_crystal"].size(), ScannerGeometry::num_crystals);
  std::uint64_t sum = 0;
  for (const auto& n : cor["singles_per_crystal"]) {
    sum += n.get<std::uint64_t>();
  }
  EXPECT_EQ(sum, cor["singles_in_window"].get<std::uint64_t>());
  EXPECT_EQ(sum, st["sorter_counters"]["singles_in"].get<std::uint64_t>() -
                     st["sorter_counters"]["energy_rejected"].get<std::uint64_t>());
  EXPECT_EQ(cor["prompts"], st["sorter_counters"]["prompts"]);
  EXPECT_LT(cor["singles_first_ps"].get<std::int64_t>(), cor["singles_last_ps"].get<std::int64_t>());
  EXPECT_GT(written, 0U);
  EXPECT_EQ(read, written);
  EXPECT_EQ(static_cast<std::uint64_t>(files), st["sink_counters"]["files"].get<std::uint64_t>());
  std::filesystem::remove_all(dir);
}

TEST(ListModeSink, WritesTheReadoutNodeOfEachSingleFromTheTopology) {
  // REQ: SRS-LMF-010, SRS-OUT-012
  const auto dir =
      std::filesystem::temp_directory_path() / ("minidaq-lm-nodes-" + std::to_string(::getpid()));
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir);
  config::AcquisitionConfig c;
  c.output.type = "listmode";
  c.output.directory = dir.string();
  // Two nodes: the even blocks and the odd ones, so that most coincidences span both.
  c.topology.nodes.assign(2, config::ReadoutNode{});
  c.topology.nodes[0].name = "even";
  c.topology.nodes[1].name = "odd";
  for (std::uint32_t b = 0; b < ScannerGeometry::num_blocks; ++b) {
    c.topology.nodes[b % 2].blocks.push_back(b);
  }
  std::string error;
  auto sink = make_listmode_sink(c, error);
  ASSERT_TRUE(sink) << error;
  const auto in = stream(2000, 7);
  sink->write(in);
  ASSERT_EQ(sink->close("{}"), std::nullopt);
  sink.reset();
  int files = 0;
  for (const auto& e : std::filesystem::directory_iterator{dir}) {
    if (e.path().extension() != ".mdql") {
      continue;
    }
    ++files;
    std::ifstream f{e.path(), std::ios::binary};
    const std::vector<char> raw{std::istreambuf_iterator<char>{f},
                                std::istreambuf_iterator<char>{}};
    const auto back = read_file(std::as_bytes(std::span{raw}));
    ASSERT_EQ(back.events, in);
    std::size_t mixed = 0;
    for (std::size_t i = 0; i < in.size(); ++i) {
      const auto want_a = ScannerGeometry::block_of(in[i].first.crystal) % 2;
      const auto want_b = ScannerGeometry::block_of(in[i].second.crystal) % 2;
      ASSERT_EQ(back.nodes[i].first, want_a) << i;
      ASSERT_EQ(back.nodes[i].second, want_b) << i;
      mixed += want_a != want_b ? 1U : 0U;
    }
    EXPECT_GT(mixed, in.size() / 4) << "the test has coincidences across the two nodes";
    const auto meta = nlohmann::json::parse(back.metadata);
    EXPECT_EQ(meta["format"], "MDQ-L2");
    ASSERT_EQ(meta["topology"]["nodes"].size(), 2U) << "the metadata states the topology";
    EXPECT_EQ(meta["topology"]["nodes"][1]["name"], "odd");
  }
  EXPECT_EQ(files, 1);
  std::filesystem::remove_all(dir);
}

TEST(ListModeSink, RecordsALostNodeAsATagAfterItsLastCoincidenceAndBeforeTheClosingBlock) {
  // REQ: SRS-CTL-045, SRS-LMF-010
  // CR-0047: the service notes the loss before close(); the tag follows the run's last record.
  Disk disk;
  auto s = ListModeSink::open(small_config(), std::make_unique<FakeOps>(disk));
  ASSERT_TRUE(s) << s.error();
  const auto in = stream(500);
  write_in_batches(**s, in);
  (*s)->note_node_lost(1, Picoseconds{123'456'789}, 200'000);
  // A node lost earlier than the last coincidence: its tag starts a block of its own, which is
  // not a clock that went back.
  (*s)->note_node_lost(2, Picoseconds{1'000}, 200'000);
  EXPECT_EQ((*s)->close(""), std::nullopt);
  EXPECT_EQ((*s)->stats().time_resets, 0U);
  const auto back = read_file(disk.files.at("/d/t-run1-0000.mdql"));
  EXPECT_EQ(back.issues, 0U);
  EXPECT_TRUE(back.stats.end_of_run);
  ASSERT_EQ(back.tags.size(), 2U);
  EXPECT_EQ(back.tags[1].node, 2U);
  EXPECT_EQ(back.tags[1].time, Picoseconds{1'000});
  EXPECT_EQ(back.tags[0].kind, static_cast<std::uint16_t>(listmode::TagKind::node_lost));
  EXPECT_EQ(back.tags[0].node, 1U);
  EXPECT_EQ(back.tags[0].time, Picoseconds{123'456'789});
  EXPECT_EQ(back.tags[0].value, 200'000) << "the loss timeout in microseconds";
  ASSERT_EQ(back.events.size(), in.size() + 2) << "every coincidence, then the tags";
  EXPECT_TRUE(std::equal(in.begin(), in.end(), back.events.begin()));
}

TEST(ListModeSink, StoresTheRunRecordNextToTheFiles) {
  // REQ: SRS-OUT-010
  Disk disk;
  auto cfg = small_config();
  cfg.max_file_bytes = 20'000;
  auto s = ListModeSink::open(cfg, std::make_unique<FakeOps>(disk));
  ASSERT_TRUE(s) << s.error();
  write_in_batches(**s, stream(3'000));
  ASSERT_EQ((*s)->close(R"({"detector_counters": {"packets_lost": 3}})"), std::nullopt);
  const std::string path = "/d/t-run1.run.json";
  ASSERT_EQ(disk.files.count(path), 1U);
  const auto& raw = disk.files.at(path);
  const auto j = nlohmann::json::parse(std::string{reinterpret_cast<const char*>(raw.data()), raw.size()});
  EXPECT_EQ(j["format"], "MDQ-L2 run record");
  EXPECT_EQ(j["run_name"], "run1");
  EXPECT_EQ(j["run"]["detector_counters"]["packets_lost"], 3) << "the caller's record, as JSON";
  EXPECT_EQ(j["sink_counters"]["coincidences"], 3000);
  ASSERT_EQ(j["files"].size(), (*s)->files().size());
  EXPECT_EQ(j["files"][0], "t-run1-0000.mdql") << "names relative to the directory";
  // Written after the last segment is complete, and durable like one.
  const auto& log = disk.log;
  const auto renamed = index_of(log, "rename " + path + ".part " + path);
  ASSERT_LT(renamed, log.size());
  EXPECT_LT(index_of(log, "rename " + (*s)->files().back() + ".part " + (*s)->files().back()),
            index_of(log, "create " + path + ".part"));
  EXPECT_LT(index_of(log, "sync " + path + ".part"), renamed);
  EXPECT_EQ(log.back(), "syncdir /d");

  Disk disk2;
  auto s2 = ListModeSink::open(small_config(), std::make_unique<FakeOps>(disk2));
  ASSERT_TRUE(s2) << s2.error();
  ASSERT_EQ((*s2)->close("not json"), std::nullopt);
  const auto& raw2 = disk2.files.at(path);
  const auto j2 = nlohmann::json::parse(std::string{reinterpret_cast<const char*>(raw2.data()), raw2.size()});
  EXPECT_EQ(j2["run"], "not json") << "kept as text, not dropped";
}

TEST(ListModeSink, NamesTheCalibrationTableInTheFilesAndTheRunRecord) {
  // REQ: SRS-CAL-005
  const auto dir = std::filesystem::temp_directory_path() / ("minidaq-lm-cal-" + std::to_string(::getpid()));
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir);
  const auto table = dir / "table.json";
  std::ofstream{table} << calibration_fixture::good_table().dump();
  AcquisitionService svc{with_default_adapters()};
  config::AcquisitionConfig c;
  c.source.rate_hz = 2e6;
  c.source.stop_after_s = 0.05;
  c.output.type = "listmode";
  c.output.directory = dir.string();
  c.calibration.file = table.string();
  c.calibration.scanner_serial = "MDQ-REF-0001";
  ASSERT_TRUE(svc.configure(c, "test").ok);
  ASSERT_TRUE(svc.start("test").ok);
  ASSERT_TRUE(svc.wait_for(AcqState::configured, test_support::patience)) << svc.status().dump();
  int files = 0;
  nlohmann::json record;
  for (const auto& e : std::filesystem::directory_iterator{dir}) {
    if (e.path().string().ends_with(".run.json")) {
      std::ifstream in{e.path()};
      record = nlohmann::json::parse(in);
    } else if (e.path().extension() == ".mdql") {
      std::ifstream in{e.path(), std::ios::binary};
      const std::vector<char> raw{std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{}};
      const auto meta = nlohmann::json::parse(read_file(std::as_bytes(std::span{raw})).metadata);
      EXPECT_EQ(meta["calibration"]["id"], "CAL-0001");
      EXPECT_EQ(meta["calibration"]["version"], 3);
      EXPECT_EQ(meta["calibration"]["scanner_serial"], "MDQ-REF-0001");
      EXPECT_EQ(meta["calibration"]["created_utc"], "2026-11-03T08:00:00Z");
      EXPECT_EQ(meta["calibration"]["crc32"], calibration_fixture::good_table()["crc32"]);
      ++files;
    }
  }
  EXPECT_GE(files, 1);
  ASSERT_TRUE(record.is_object());
  EXPECT_EQ(record["run"]["calibration"]["id"], "CAL-0001") << record.dump().substr(0, 400);
  EXPECT_EQ(record["run"]["calibration"]["crc32"], calibration_fixture::good_table()["crc32"]);
  std::filesystem::remove_all(dir);
}

TEST(ListModeSink, ReadsTheTopologyFromMetadataAsUntrustedInput) {
  // REQ: SRS-LMF-011
  using minidaq::control::metadata_node_of_block;
  const auto two =
      metadata_node_of_block(R"({"topology":{"nodes":[{"blocks":[0,2]},{"blocks":[1]}]}})");
  ASSERT_TRUE(two);
  ASSERT_EQ(two->size(), ScannerGeometry::num_blocks);
  EXPECT_EQ((*two)[0], 0);
  EXPECT_EQ((*two)[1], 1);
  EXPECT_EQ((*two)[2], 0);
  EXPECT_EQ((*two)[3], listmode::no_node);
  const auto runs = metadata_node_of_block(
      R"({"topology":{"nodes":[{"blocks":[[0,35]]},{"blocks":[[36,70],71]}]}})");
  ASSERT_TRUE(runs) << "schema 3.0 writes runs of blocks as [first, last]";
  EXPECT_EQ((*runs)[35], 0);
  EXPECT_EQ((*runs)[36], 1);
  EXPECT_EQ((*runs)[71], 1);
  std::string nine = R"({"topology":{"nodes":[)";
  for (int i = 0; i < 9; ++i) {
    nine += (i == 0 ? "" : ",") + std::string{R"({"blocks":[)"} + std::to_string(i) + "]}";
  }
  nine += "]}}";
  for (const std::string& bad :
       std::vector<std::string>{"",
                                "not json",
                                "[]",
                                "{}",
                                R"({"topology":[]})",
                                R"({"topology":{}})",
                                R"({"topology":{"nodes":[]}})",
                                R"({"topology":{"nodes":{}}})",
                                R"({"topology":{"nodes":[7]}})",
                                R"({"topology":{"nodes":[{}]}})",
                                R"({"topology":{"nodes":[{"blocks":{}}]}})",
                                R"({"topology":{"nodes":[{"blocks":[-1]}]}})",
                                R"({"topology":{"nodes":[{"blocks":[1.5]}]}})",
                                R"({"topology":{"nodes":[{"blocks":["1"]}]}})",
                                R"({"topology":{"nodes":[{"blocks":[72]}]}})",
                                R"({"topology":{"nodes":[{"blocks":[1]},{"blocks":[1]}]}})",
                                R"({"topology":{"nodes":[{"blocks":[[3,2]]}]}})",
                                R"({"topology":{"nodes":[{"blocks":[[0,72]]}]}})",
                                R"({"topology":{"nodes":[{"blocks":[[0]]}]}})",
                                R"({"topology":{"nodes":[{"blocks":[[0,1,2]]}]}})",
                                R"({"topology":{"nodes":[{"blocks":[[0,5]]},{"blocks":[5]}]}})",
                                nine}) {
    EXPECT_EQ(metadata_node_of_block(bad), std::nullopt) << bad;
  }
}

TEST(ListModeSink, ReadsTheDelayedWindowFromMetadataAsUntrustedInput) {
  // MDQ-PR-075, CAPA-0005: the metadata comes from a file, so any type may be in any field.
  using minidaq::control::metadata_delayed_window_ps;
  EXPECT_EQ(metadata_delayed_window_ps(R"({"records":{"delayed_window_ps":100000}})"), 100000);
  for (const char* bad :
       {"", "not json", "[]", "7", "{}", R"({"run":{"delayed_window_ps":1}})", R"({"records":[]})",
        R"({"records":{}})", R"({"records":{"delayed_window_ps":[100000]}})",
        R"({"records":{"delayed_window_ps":"100000"}})", R"({"records":{"delayed_window_ps":1e5}})",
        R"({"records":null})"}) {
    EXPECT_EQ(metadata_delayed_window_ps(bad), std::nullopt) << bad;
  }
}
