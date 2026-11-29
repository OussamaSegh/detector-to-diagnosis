// SPDX-License-Identifier: MIT
#include "minidaq/control/listmode_sink.hpp"

#include <algorithm>
#include <cstdio>
#include <exception>
#include <fstream>
#include <iterator>

#include "minidaq/config/calibration_file.hpp"
#include "minidaq/control/audit.hpp"
#include "minidaq/core/geometry.hpp"

namespace minidaq::control {

namespace {

using Clock = std::chrono::steady_clock;

std::uint64_t ns_since(Clock::time_point t0) {
  return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - t0).count());
}

void store_max(std::atomic<std::uint64_t>& a, std::uint64_t v) noexcept {
  std::uint64_t cur = a.load(std::memory_order_relaxed);
  while (v > cur && !a.compare_exchange_weak(cur, v, std::memory_order_relaxed)) {
  }
}

std::string_view to_string(FsyncPolicy p) noexcept {
  switch (p) {
    case FsyncPolicy::none: return "none";
    case FsyncPolicy::close: return "close";
    case FsyncPolicy::interval: return "interval";
  }
  return "unknown";
}

}  // namespace

ListModeSink::ListModeSink(ListModeSinkConfig cfg, std::unique_ptr<FileOps> ops)
    : cfg_{std::move(cfg)},
      ops_{std::move(ops)},
      pool_(cfg_.buffers, std::vector<std::byte>(listmode::block_bytes(cfg_.records_per_block))),
      current_{0},
      writer_{pool_[0], cfg_.records_per_block},
      file_bytes_{header_bytes_for(0)},
      block_started_{Clock::now()} {
  for (int i = 1; i < static_cast<int>(pool_.size()); ++i) {
    free_.push_back(i);
  }
}

Expected<std::unique_ptr<ListModeSink>, std::string> ListModeSink::open(ListModeSinkConfig cfg,
                                                                         std::unique_ptr<FileOps> ops) {
  auto bad_name = [](const std::string& s) { return s.empty() || s.find('/') != std::string::npos; };
  if (bad_name(cfg.run_name) || bad_name(cfg.prefix)) {
    return Unexpected<std::string>{"prefix and run name must be non-empty and contain no '/'"};
  }
  if (cfg.records_per_block == 0 || cfg.records_per_block > listmode::max_block_records) {
    return Unexpected<std::string>{"records_per_block must be in 1 .. 65536"};
  }
  if (cfg.buffers < 2 || cfg.buffers > 65536) {
    return Unexpected<std::string>{"buffers must be in 2 .. 65536"};
  }
  if (cfg.fsync_every_blocks == 0) {
    return Unexpected<std::string>{"fsync_every_blocks must be at least 1"};
  }
  if (cfg.max_block_delay.count() <= 0) {
    return Unexpected<std::string>{"max_block_delay must be positive"};
  }
  if (!cfg.metadata.is_object()) {
    return Unexpected<std::string>{"metadata must be a JSON object"};
  }
  if (ops == nullptr) {
    return Unexpected<std::string>{"no file operations"};
  }
  // NOLINTNEXTLINE(cppcoreguidelines-owning-memory): the constructor is private, so no make_unique
  std::unique_ptr<ListModeSink> s{new ListModeSink{std::move(cfg), std::move(ops)}};
  // A file must hold its header, one full block and its closing block.
  const auto least = s->header_bytes_for(9999) + listmode::block_bytes(s->cfg_.records_per_block) +
                     listmode::block_header_bytes;
  if (s->cfg_.max_file_bytes < least) {
    s->closed_ = true;  // nothing to flush: the I/O thread never started
    return Unexpected<std::string>{"max_file_bytes must be at least " + std::to_string(least)};
  }
  if (auto e = s->open_file()) {
    s->closed_ = true;
    return Unexpected<std::string>{*e};
  }
  s->io_ = std::thread{&ListModeSink::io_loop, s.get()};
  return s;
}

ListModeSink::~ListModeSink() {
  if (!closed_) {
    try {
      (void)close("");
    } catch (...) {  // NOLINT(bugprone-empty-catch): a destructor must not throw; the files stay .part
    }
  }
  if (fd_ >= 0) {
    (void)ops_->close(fd_);  // after a fault, or if open() failed half way: the .part file stays
  }
}

std::string ListModeSink::part_path(std::uint32_t segment) const {
  char num[16];
  (void)std::snprintf(num, sizeof num, "%04u", static_cast<unsigned>(segment));
  return cfg_.directory + "/" + cfg_.prefix + "-" + cfg_.run_name + "-" + num + ".mdql.part";
}

std::size_t ListModeSink::header_bytes_for(std::uint32_t segment) const {
  nlohmann::json m = cfg_.metadata;
  m["file"] = {{"segment", segment}, {"run_name", cfg_.run_name}};
  return listmode::encode_file_header(m.dump()).size();
}

// ---------------------------------------------------------------------------
// Encoder side: the pipeline's writer thread.

// [snippet:write]
void ListModeSink::write(std::span<const Coincidence> batch) {
  if (closed_) {
    return;
  }
  using Append = listmode::BlockWriter::Append;
  std::uint64_t written = 0;
  for (const auto& c : batch) {
    while (true) {
      const Append r = writer_.append(c, node_of(c.first.crystal), node_of(c.second.crystal));
      if (r == Append::ok) {
        ++written;
        if (writer_.records() == 1) {
          block_started_ = Clock::now();
        }
        break;
      }
      if (r == Append::invalid) {
        n_.invalid.fetch_add(1, std::memory_order_relaxed);
        break;
      }
      if (r == Append::time_reset) {
        n_.time_resets.fetch_add(1, std::memory_order_relaxed);
      }
      submit(false);  // full, out of time range or a reset: the record starts the next block
    }
  }
  n_.coincidences.fetch_add(written, std::memory_order_relaxed);
  n_.energies_clamped.store(writer_.energies_clamped(), std::memory_order_relaxed);
  // At a low rate a block fills slowly: hand it off anyway, so that a crash
  // loses at most max_block_delay of data that never left this process.
  if (writer_.records() > 0 && Clock::now() - block_started_ >= cfg_.max_block_delay) {
    submit(false);
  }
}
// [/snippet:write]

// [snippet:submit]
void ListModeSink::submit(bool end_of_run) {
  Item it;
  if (writer_.records() > 0) {
    const auto bytes = listmode::block_bytes(writer_.records());
    // Rotate if this block and the closing block would not fit. A new file
    // always has room: open() checked max_file_bytes against one full block.
    if (file_bytes_ + bytes + listmode::block_header_bytes > cfg_.max_file_bytes) {
      it.new_file_before = true;
      it.rotate_sequence = sequence_;
      ++encoder_segment_;
      sequence_ = 0;
      file_bytes_ = header_bytes_for(encoder_segment_);
    }
    it.buffer = current_;
    it.bytes = writer_.finish(sequence_++, 0);
    file_bytes_ += bytes;
  }
  it.end_of_run = end_of_run;
  it.final_sequence = sequence_;
  const bool need_buffer = it.buffer >= 0 && !end_of_run;
  std::unique_lock lock{mu_};
  full_.push_back(it);
  full_cv_.notify_one();
  if (!need_buffer) {
    return;
  }
  if (free_.empty()) {
    // Backpressure: the disk is behind. Wait; never drop.
    const auto t0 = Clock::now();
    free_cv_.wait(lock, [&] { return !free_.empty(); });
    n_.buffer_waits.fetch_add(1, std::memory_order_relaxed);
    n_.buffer_wait_ns.fetch_add(ns_since(t0), std::memory_order_relaxed);
  }
  current_ = free_.front();
  free_.pop_front();
  lock.unlock();
  writer_.reset(pool_[static_cast<std::size_t>(current_)]);
}
// [/snippet:submit]

std::optional<std::string> ListModeSink::close(std::string_view run_record) {
  if (closed_) {
    return close_result_;
  }
  closed_ = true;
  // CR-0047: the evidence of a partial scan, in the data itself. The writer thread has returned
  // from its last write(), so this thread owns the encoder. The tag's time is earlier than the
  // records after it, so it starts a block of its own (a time reset, MDQ-L2 section 5).
  std::vector<listmode::Tag> tags;
  {
    const std::lock_guard lock{lost_mu_};
    tags.swap(lost_tags_);
  }
  for (const listmode::Tag& t : tags) {
    for (;;) {
      const auto r = writer_.append(t);
      if (r == listmode::BlockWriter::Append::ok || r == listmode::BlockWriter::Append::invalid) {
        break;
      }
      // A time_reset here is the tag's own block, not a clock that went back: it is not counted
      // in time_resets, a loss counter of the integrity verdict; the lost node already is one.
      submit(false);
    }
  }
  submit(true);
  io_.join();
  if (!faulted()) {
    try {
      write_run_record(run_record);  // the I/O thread has ended: this thread owns ops_ now
    } catch (const std::exception& e) {  // std::bad_alloc; the data files are complete regardless
      set_fault(std::string{"run record: "} + e.what());
    }
  }
  close_result_ = fault();
  return close_result_;
}

void ListModeSink::note_node_lost(std::uint8_t node, Picoseconds t_last, std::int32_t value) {
  const std::lock_guard lock{lost_mu_};
  lost_tags_.push_back(
      listmode::Tag{static_cast<std::uint16_t>(listmode::TagKind::node_lost), t_last, value, node});
}

// [snippet:run_record]
void ListModeSink::write_run_record(std::string_view run_record) {
  nlohmann::json j;
  j["format"] = "MDQ-L2 run record";
  j["run_name"] = cfg_.run_name;
  j["files"] = nlohmann::json::array();
  for (const auto& f : files()) {
    j["files"].push_back(f.substr(f.find_last_of('/') + 1));
  }
  for (const auto& c : counters()) {
    j["sink_counters"][c.name] = c.value;
  }
  auto parsed = nlohmann::json::parse(run_record, nullptr, /*allow_exceptions=*/false);
  j["run"] = parsed.is_discarded() ? (run_record.empty() ? nlohmann::json(nullptr) : nlohmann::json(run_record))
                                   : std::move(parsed);
  // [/snippet:run_record]
  // Release 1.3.0 (ADR 0034): with a signing key, every file's size and SHA-256, hashed while it
  // was written, and the key that signs this record. The signature then vouches for the data.
  if (cfg_.signing_key) {
    const std::lock_guard lock{mu_};
    j["file_digests"] = digests_;
    j["signature"] = {{"algorithm", "Ed25519"}, {"key_id", cfg_.signing_key->key_id()}};
  }
  // Invalid UTF-8 in the caller's text is replaced, not an exception.
  const std::string text = j.dump(2, ' ', false, nlohmann::json::error_handler_t::replace) + "\n";
  const std::string path = cfg_.directory + "/" + cfg_.prefix + "-" + cfg_.run_name + ".run.json";
  if (!write_durably(path, text) || !cfg_.signing_key) {
    return;
  }
  // [snippet:sign_record]
  auto sig = cfg_.signing_key->sign(text);
  if (!sig) {
    return set_fault("sign " + path + ": " + sig.error());
  }
  (void)write_durably(path + ".sig", *sig);
  // [/snippet:sign_record]
}

// Writes `text` to <path>.part, makes it durable as the policy says and renames it to path.
bool ListModeSink::write_durably(const std::string& path, std::string_view text) {
  const std::string part = path + ".part";
  const auto fd = ops_->create(part);
  if (!fd) {
    set_fault("create " + part + ": " + errno_message(fd.error()));
    return false;
  }
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): the text's bytes
  std::span<const std::byte> data{reinterpret_cast<const std::byte*>(text.data()), text.size()};
  while (!data.empty()) {
    const auto r = ops_->write(*fd, data);
    if (!r || *r == 0) {
      (void)ops_->close(*fd);
      set_fault("write " + part + ": " +
                (r ? std::string{"wrote nothing"} : errno_message(r.error())));
      return false;
    }
    data = data.subspan(*r);
  }
  int sync_error = 0;
  if (cfg_.fsync != FsyncPolicy::none) {
    sync_error = ops_->sync(*fd);
    n_.fsyncs.fetch_add(1, std::memory_order_relaxed);
  }
  if (const int e = ops_->close(*fd); sync_error != 0 || e != 0) {
    set_fault((sync_error != 0 ? "fsync " : "close ") + part + ": " +
              errno_message(sync_error != 0 ? sync_error : e));
    return false;
  }
  if (const int e = ops_->rename_no_replace(part, path); e != 0) {
    set_fault("rename " + part + ": " + errno_message(e));
    return false;
  }
  if (cfg_.fsync != FsyncPolicy::none) {
    if (const int e = ops_->sync_directory(cfg_.directory); e != 0) {
      set_fault("fsync " + cfg_.directory + ": " + errno_message(e));
      return false;
    }
  }
  return true;
}

// ---------------------------------------------------------------------------
// I/O side: the sink's own thread.

void ListModeSink::set_fault(std::string message) {
  bool first = false;
  {
    const std::lock_guard lock{mu_};
    if (fault_.empty()) {
      fault_ = std::move(message);
      first = true;
    }
    faulted_.store(true, std::memory_order_release);
  }
  if (first) {
    bell_.ring();  // CR-0044: the service stops the run now, not at its next poll
  }
}

void ListModeSink::write_bytes(std::span<const std::byte> data) {
  while (!data.empty()) {
    const auto r = ops_->write(fd_, data);
    if (!r || *r == 0) {
      set_fault("write " + part_path(segment_) + ": " + (r ? std::string{"wrote nothing"} : errno_message(r.error())));
      return;
    }
    if (cfg_.signing_key) {
      file_hash_.update(data.first(*r));  // the bytes as written (ADR 0034)
      file_size_ += *r;
    }
    data = data.subspan(*r);  // a short write: write the rest
    n_.bytes.fetch_add(*r, std::memory_order_relaxed);
  }
}

std::optional<std::string> ListModeSink::open_file() {
  const auto path = part_path(segment_);
  const auto fd = ops_->create(path);
  if (!fd) {
    set_fault("create " + path + ": " + errno_message(fd.error()));
    return fault();
  }
  fd_ = *fd;
  nlohmann::json m = cfg_.metadata;
  m["file"] = {{"segment", segment_}, {"run_name", cfg_.run_name}};
  write_bytes(listmode::encode_file_header(m.dump()));
  blocks_since_sync_ = 0;
  return faulted() ? fault() : std::nullopt;
}

// [snippet:finish_file]
void ListModeSink::finish_file(std::uint32_t sequence, std::uint32_t flags) {
  listmode::BlockWriter closing{closing_, 1};
  write_bytes(std::span{closing_}.first(closing.finish(sequence, flags)));
  const auto part = part_path(segment_);
  const auto final_path = part.substr(0, part.size() - 5);  // without ".part"
  if (!faulted() && cfg_.fsync != FsyncPolicy::none) {
    const auto t0 = Clock::now();
    if (const int e = ops_->sync(fd_); e != 0) {
      set_fault("fsync " + part + ": " + errno_message(e));
    }
    n_.fsyncs.fetch_add(1, std::memory_order_relaxed);
    store_max(n_.max_fsync_ns, ns_since(t0));
  }
  if (const int e = ops_->close(fd_); e != 0) {
    set_fault("close " + part + ": " + errno_message(e));  // NFS reports write errors here
  }
  fd_ = -1;
  if (faulted()) {
    return;  // the .part name stays: the file is not known to be complete
  }
  if (const int e = ops_->rename_no_replace(part, final_path); e != 0) {
    set_fault("rename " + part + ": " + errno_message(e));
    return;
  }
  if (cfg_.fsync != FsyncPolicy::none) {
    if (const int e = ops_->sync_directory(cfg_.directory); e != 0) {
      set_fault("fsync " + cfg_.directory + ": " + errno_message(e));
      return;
    }
  }
  const std::lock_guard lock{mu_};
  files_.push_back(final_path);
  if (cfg_.signing_key) {
    digests_.push_back({{"file", final_path.substr(final_path.find_last_of('/') + 1)},
                        {"bytes", file_size_},
                        {"sha256", file_hash_.hex_digest()}});
    file_size_ = 0;
  }
  n_.files.fetch_add(1, std::memory_order_relaxed);
}
// [/snippet:finish_file]

// [snippet:io_loop]
void ListModeSink::io_loop() {
  while (true) {
    Item it;
    {
      std::unique_lock lock{mu_};
      full_cv_.wait(lock, [&] { return !full_.empty(); });
      it = full_.front();
      full_.pop_front();
    }
    if (it.new_file_before && !faulted()) {
      finish_file(it.rotate_sequence, listmode::block_flag_end_of_file);
      ++segment_;
      if (!faulted()) {
        (void)open_file();
      }
    }
    if (it.buffer >= 0) {
      if (!faulted()) {
        const auto t0 = Clock::now();
        write_bytes(std::span{pool_[static_cast<std::size_t>(it.buffer)]}.first(it.bytes));
        store_max(n_.max_write_ns, ns_since(t0));
        n_.blocks.fetch_add(1, std::memory_order_relaxed);
        if (cfg_.fsync == FsyncPolicy::interval && ++blocks_since_sync_ >= cfg_.fsync_every_blocks && !faulted()) {
          const auto t1 = Clock::now();
          if (const int e = ops_->sync(fd_); e != 0) {
            set_fault("fsync " + part_path(segment_) + ": " + errno_message(e));
          }
          n_.fsyncs.fetch_add(1, std::memory_order_relaxed);
          store_max(n_.max_fsync_ns, ns_since(t1));
          blocks_since_sync_ = 0;
        }
      } else {
        n_.blocks_dropped.fetch_add(1, std::memory_order_relaxed);
      }
      {
        const std::lock_guard lock{mu_};
        free_.push_back(it.buffer);
      }
      free_cv_.notify_one();
    }
    if (it.end_of_run) {
      if (!faulted()) {
        finish_file(it.final_sequence, listmode::block_flag_end_of_run);
      }
      return;
    }
  }
}
// [/snippet:io_loop]

// ---------------------------------------------------------------------------

std::optional<std::string> ListModeSink::fault() const {
  const std::lock_guard lock{mu_};
  return fault_.empty() ? std::nullopt : std::optional<std::string>{fault_};
}

std::string ListModeSink::describe() const {
  return "list-mode files " + cfg_.directory + "/" + cfg_.prefix + "-" + cfg_.run_name + "-NNNN.mdql (fsync " +
         std::string{to_string(cfg_.fsync)} + ", " + std::to_string(cfg_.buffers) + " blocks of " +
         std::to_string(cfg_.records_per_block) + " records)";
}

ListModeSinkStats ListModeSink::stats() const {
  auto g = [](const std::atomic<std::uint64_t>& a) { return a.load(std::memory_order_relaxed); };
  return ListModeSinkStats{g(n_.coincidences), g(n_.invalid),        g(n_.time_resets), g(n_.energies_clamped),
                           g(n_.blocks),       g(n_.bytes),          g(n_.files),       g(n_.buffer_waits),
                           g(n_.buffer_wait_ns), g(n_.fsyncs),       g(n_.max_fsync_ns), g(n_.max_write_ns),
                           g(n_.blocks_dropped)};
}

std::vector<DetectorCounter> ListModeSink::counters() const {
  const auto s = stats();
  return {{"coincidences", s.coincidences},     {"invalid", s.invalid},
          {"time_resets", s.time_resets},       {"energies_clamped", s.energies_clamped},
          {"blocks", s.blocks},                 {"bytes", s.bytes},
          {"files", s.files},                   {"buffer_waits", s.buffer_waits},
          {"buffer_wait_ns", s.buffer_wait_ns}, {"fsyncs", s.fsyncs},
          {"max_fsync_ns", s.max_fsync_ns},     {"max_write_ns", s.max_write_ns},
          {"blocks_dropped", s.blocks_dropped}};
}

std::vector<std::string> ListModeSink::files() const {
  const std::lock_guard lock{mu_};
  return files_;
}

// [snippet:verify_run]
Expected<std::string, std::string> verify_signed_run(const std::filesystem::path& record,
                                                     const std::filesystem::path& keys_dir) {
  const auto slurp = [](const std::filesystem::path& p, std::string& out) {
    std::ifstream in{p, std::ios::binary};
    out.assign(std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{});
    return static_cast<bool>(in) || in.eof();
  };
  std::string text;
  std::string sig;
  if (!slurp(record, text)) {
    return Unexpected{"cannot read " + record.string()};
  }
  if (!slurp(record.string() + ".sig", sig)) {
    return Unexpected{"no signature " + record.string() + ".sig"};
  }
  auto key = signing::verify(text, sig, keys_dir);  // before the record is believed
  if (!key) {
    return Unexpected{record.filename().string() + ": " + key.error()};
  }
  const auto j = nlohmann::json::parse(text, nullptr, /*allow_exceptions=*/false);
  if (!j.is_object() || !j.contains("files") || !j["files"].is_array() ||
      !j.contains("file_digests") || !j["file_digests"].is_array() ||
      j["files"].size() != j["file_digests"].size()) {
    return Unexpected{record.filename().string() +
                      ": signed, but its files and their digests do not match"};
  }
  // A signed record is not necessarily a well-formed one: every field is checked for its type
  // before it is read, so a malformed record is a refusal, not an exception (MDQ-PR-071).
  for (std::size_t i = 0; i < j["files"].size(); ++i) {
    const auto& d = j["file_digests"][i];
    if (!j["files"][i].is_string() || !d.is_object() || !d.contains("file") ||
        !d["file"].is_string() || d["file"] != j["files"][i]) {
      return Unexpected{record.filename().string() + ": file " + std::to_string(i) +
                        " has no digest"};
    }
    const std::string name = j["files"][i];
    if (name.empty() || name == "." || name == ".." || name.find('/') != std::string::npos) {
      return Unexpected{name + ": a file name, not a path, is expected"};
    }
    if (!d.contains("bytes") || !d["bytes"].is_number_unsigned() || !d.contains("sha256") ||
        !d["sha256"].is_string()) {
      return Unexpected{name + ": its digest has no size or no SHA-256"};
    }
    std::error_code ec;
    if (!std::filesystem::is_regular_file(record.parent_path() / name, ec)) {
      return Unexpected{"cannot read " + name};  // not there, or a directory
    }
    std::ifstream in{record.parent_path() / name, std::ios::binary};
    if (!in) {
      return Unexpected{"cannot read " + name};
    }
    signing::Sha256 h;
    std::uint64_t bytes = 0;
    std::vector<char> buf(std::size_t{1} << 16U);
    while (in.read(buf.data(), static_cast<std::streamsize>(buf.size())) || in.gcount() > 0) {
      const auto n = static_cast<std::size_t>(in.gcount());
      // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): the file's bytes
      h.update(std::span{reinterpret_cast<const std::byte*>(buf.data()), n});
      bytes += n;
    }
    if (bytes != d["bytes"].get<std::uint64_t>() ||
        h.hex_digest() != d["sha256"].get<std::string>()) {
      return Unexpected{name + ": its size or SHA-256 differs from the signed record"};
    }
  }
  return *key;
}
// [/snippet:verify_run]

// [snippet:factory]
std::unique_ptr<CoincidenceSinkPort> make_listmode_sink(
    const config::AcquisitionConfig& c, std::string& error,
    std::shared_ptr<const signing::SigningKey> signing_key) {
  const auto& o = c.output;
  ListModeSinkConfig s;
  s.signing_key = std::move(signing_key);
  s.directory = o.directory;
  s.prefix = o.prefix;
  // The run's UTC start time, to the millisecond, makes the name unique on one machine.
  const std::string now = utc_now_iso8601();
  for (const char ch : now) {
    if (ch != '-' && ch != ':' && ch != '.') {
      s.run_name += ch;
    }
  }
  s.max_file_bytes = o.max_file_mib << 20U;
  s.records_per_block = o.records_per_block;
  s.buffers = o.buffers;
  s.fsync = o.fsync == "none" ? FsyncPolicy::none : o.fsync == "interval" ? FsyncPolicy::interval : FsyncPolicy::close;
  s.fsync_every_blocks = o.fsync_every_blocks;
  s.max_block_delay = std::chrono::milliseconds{o.max_block_delay_ms};
  s.node_of_block.assign(ScannerGeometry::num_blocks, listmode::no_node);
  for (std::size_t n = 0; n < c.topology.nodes.size(); ++n) {
    for (const std::uint32_t b : c.topology.nodes[n].blocks) {
      if (b < s.node_of_block.size()) {
        s.node_of_block[b] = static_cast<std::uint8_t>(n);
      }
    }
  }
  // What a reader needs to interpret the records without asking anyone: the
  // format, the software, the scanner, and the whole effective configuration.
  s.metadata = {
      {"format", "MDQ-L2"},
      {"software", std::string{"MiniDAQ "} + MINIDAQ_VERSION_STRING},
      {"created_utc", now},
      // Simulated data must never pass for measured data (Chapter 8). The
      // synthetic source is a simulation; a UDP source is taken to be a
      // detector, so a bench that feeds the link from a simulator says so in
      // the configuration's description (assumption: confirm with team how
      // your scanner marks test and phantom data).
      {"simulated", c.source.type != "udp"},
      {"scanner",
       {{"model", "MiniDAQ reference geometry (assumption: confirm with team)"},
        {"crystals_per_ring", ScannerGeometry::crystals_per_ring},
        {"crystal_rings", ScannerGeometry::crystal_rings},
        {"inner_radius_mm", ScannerGeometry::inner_radius_mm},
        {"axial_pitch_mm", ScannerGeometry::axial_pitch_mm},
        {"crystal_id", "ring * crystals_per_ring + transaxial"},
        {"crystal_angle", "(transaxial + 0.5) * 2 pi / crystals_per_ring"}}},
      {"records",
       {{"time_unit", "ps"},
        {"energy_lsb_kev", 1.0 / 32.0},
        {"delayed_window_ps", c.sorter.delay_ps},
        {"coincidence_window_ps", c.sorter.window_ps}}},
      {"configuration", config::to_json(c)},
      // MDQ-L2 (CR-0046): the nodes, their blocks and clocks, so that a reader can check each
      // record's nodes against the topology the data was taken with.
      {"topology", config::to_json(c)["topology"]},
      // Chapter 26: which calibration made these energies and times (SRS-CAL-005).
      {"calibration", c.calibration.loaded ? config::to_json(*c.calibration.loaded)
                                           : nlohmann::json{{"id", "identity"}}},
  };
  auto sink = ListModeSink::open(std::move(s), make_posix_file_ops());
  if (!sink) {
    error = sink.error();
    return nullptr;
  }
  return std::move(*sink);
}
// [/snippet:factory]

std::optional<std::int64_t> metadata_delayed_window_ps(std::string_view metadata) {
  const auto meta = nlohmann::json::parse(metadata, nullptr, /*allow_exceptions=*/false);
  // Each type is checked before the value is read (coding standard rule 3.5, MDQ-PR-075).
  if (!meta.is_object() || !meta.contains("records") || !meta["records"].is_object()) {
    return std::nullopt;
  }
  const auto& records = meta["records"];
  if (!records.contains("delayed_window_ps") || !records["delayed_window_ps"].is_number_integer()) {
    return std::nullopt;
  }
  return records["delayed_window_ps"].get<std::int64_t>();
}

std::optional<std::vector<std::uint8_t>> metadata_node_of_block(std::string_view metadata) {
  const auto meta = nlohmann::json::parse(metadata, nullptr, /*allow_exceptions=*/false);
  if (!meta.is_object() || !meta.contains("topology") || !meta["topology"].is_object()) {
    return std::nullopt;
  }
  const auto& topology = meta["topology"];
  if (!topology.contains("nodes") || !topology["nodes"].is_array() || topology["nodes"].empty() ||
      topology["nodes"].size() > config::max_readout_nodes) {
    return std::nullopt;
  }
  std::vector<std::uint8_t> out(ScannerGeometry::num_blocks, listmode::no_node);
  for (std::size_t n = 0; n < topology["nodes"].size(); ++n) {
    const auto& node = topology["nodes"][n];
    if (!node.is_object() || !node.contains("blocks") || !node["blocks"].is_array()) {
      return std::nullopt;
    }
    // Schema 3.0 writes a block as its number or a run of blocks as [first, last].
    for (const auto& b : node["blocks"]) {
      const bool one = b.is_number_unsigned();
      const bool run =
          b.is_array() && b.size() == 2 && b[0].is_number_unsigned() && b[1].is_number_unsigned();
      if (!one && !run) {
        return std::nullopt;
      }
      const std::uint64_t first = one ? b.get<std::uint64_t>() : b[0].get<std::uint64_t>();
      const std::uint64_t last = one ? first : b[1].get<std::uint64_t>();
      if (first > last || last >= out.size()) {
        return std::nullopt;
      }
      for (std::uint64_t k = first; k <= last; ++k) {
        if (out[k] != listmode::no_node) {
          return std::nullopt;
        }
        out[k] = static_cast<std::uint8_t>(n);
      }
    }
  }
  return out;
}

}  // namespace minidaq::control
