// SPDX-License-Identifier: MIT
// minidaq_listmode: look into, check and histogram MDQ-L2 (and MDQ-L1) list-mode files
// (Chapter 12).
//
//   minidaq_listmode info run-0000.mdql           what is in the file, and is it complete
//   minidaq_listmode verify run-*.mdql            exit 0 only if every block is intact and the run
//   ends minidaq_listmode sino --out s run-*.mdql      SSRB sinograms and a Michelogram
//   minidaq_listmode sino --out s --tof-bins 13 --tof-bin-ps 100 --mrd 10 run-*.mdql
//   minidaq_listmode info run-0000.mdql.part      after a crash: what can be recovered
//   minidaq_listmode verify-run --keys DIR minidaq-RUN.run.json
//                                                 exit 0 only if the run's signed record verifies
//                                                 and every file it lists is unchanged (1.3.0)
//
// Files are read whole into memory; a 1 GiB file needs 1 GiB of RAM (a
// production tool would map it instead).
#include <algorithm>
#include <cstdio>
#include <exception>
#include <fstream>
#include <iterator>
#include <print>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include "minidaq/control/listmode_sink.hpp"
#include "minidaq/core/parse_number.hpp"
#include "minidaq/format/list_mode.hpp"
#include "minidaq/processing/sinogram.hpp"

namespace {

using namespace minidaq;
namespace lm = minidaq::listmode;

constexpr const char* usage =
    "usage: minidaq_listmode info FILE...\n"
    "       minidaq_listmode verify FILE...\n"
    "       minidaq_listmode sino --out PREFIX [--fov MM] [--mrd N] [--tof-bins N --tof-bin-ps PS] "
    "FILE...\n"
    "       minidaq_listmode verify-run --keys DIR RECORD.run.json\n";

std::vector<std::byte> read_file(const std::string& path) {
  std::ifstream in{path, std::ios::binary};
  if (!in) {
    throw std::runtime_error{"cannot open " + path};
  }
  const std::vector<char> raw{std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{}};
  std::vector<std::byte> out(raw.size());
  std::transform(raw.begin(), raw.end(), out.begin(), [](char c) { return static_cast<std::byte>(c); });
  return out;
}

struct Summary {
  lm::ReaderStats stats;
  std::vector<lm::ReadIssue> issues;
  std::uint64_t prompts = 0;
  std::uint64_t delayeds = 0;
  std::uint64_t tags = 0;
  std::int64_t first_ps = 0;
  std::int64_t last_ps = 0;
  std::uint64_t time_resets = 0;  // a block that starts before the previous block's last record
  std::uint64_t node_mismatches = 0;  // MDQ-L2: records whose nodes do not read their crystals
  bool topology = false;              // the metadata holds a topology to check the nodes against
};

bool walk_topology(std::string_view metadata) {
  return minidaq::control::metadata_node_of_block(metadata).has_value();
}

// Walks every block; calls on_event for each coincidence.
template <typename F>
Summary walk(lm::Reader& r, const F& on_event) {
  Summary s;
  // MDQ-L2 (CR-0046): each record's nodes against the topology the file was written with.
  const auto node_of_block =
      r.header() ? minidaq::control::metadata_node_of_block(r.header()->metadata) : std::nullopt;
  s.topology = node_of_block.has_value();
  bool any = false;
  lm::BlockView b;
  while (r.next(b)) {
    for (std::size_t i = 0; i < b.record_count(); ++i) {
      const auto rec = lm::decode_record(b, i);
      const std::int64_t t = rec.is_tag ? rec.tag.time.count() : rec.event.first.time.count();
      if (!any) {
        s.first_ps = t;
        any = true;
      } else if (i == 0 && t < s.last_ps) {
        ++s.time_resets;
      }
      s.last_ps = std::max(s.last_ps, t);
      if (node_of_block && !lm::nodes_consistent(rec, *node_of_block)) {
        ++s.node_mismatches;
      }
      if (rec.is_tag) {
        ++s.tags;
        continue;
      }
      ++(rec.event.kind == CoincidenceKind::delayed ? s.delayeds : s.prompts);
      on_event(rec.event);
    }
  }
  s.stats = r.stats();
  s.issues = r.issues();
  return s;
}

void print_issues(const std::vector<lm::ReadIssue>& issues) {
  for (const auto& i : issues) {
    std::println("  issue at byte {}: {}", i.offset, std::string{lm::to_string(i.error)});
  }
}

int info(const std::vector<std::string>& files) {
  int status = 0;
  for (const auto& f : files) {
    const auto bytes = read_file(f);
    lm::Reader r{bytes};
    std::println("{}: {} bytes", f, bytes.size());
    if (!r.header()) {
      std::println("  not readable: file header {}",
                   std::string{lm::to_string(r.header().error())});
      status = 1;
      continue;
    }
    std::println("  MDQ-L{} version {}.{}, header {} bytes", r.header()->major, r.header()->major,
                 r.header()->minor, r.header()->header_bytes);
    const auto meta = nlohmann::json::parse(r.header()->metadata, nullptr, /*allow_exceptions=*/false);
    std::println("  metadata: {}", meta.is_discarded() ? "(not valid JSON)" : meta.dump(2).c_str());
    const auto s = walk(r, [](const Coincidence&) {});
    const double span_s = static_cast<double>(s.last_ps - s.first_ps) * 1e-12;
    std::println("  blocks {}, records {}: prompts {}, delayeds {}, tags {}",
                 static_cast<unsigned long long>(s.stats.blocks),
                 static_cast<unsigned long long>(s.stats.records),
                 static_cast<unsigned long long>(s.prompts),
                 static_cast<unsigned long long>(s.delayeds),
                 static_cast<unsigned long long>(s.tags));
    std::println("  time {:.6f} s to {:.6f} s ({:.6f} s, {:.0f} prompts/s), time resets {}",
                 static_cast<double>(s.first_ps) * 1e-12, static_cast<double>(s.last_ps) * 1e-12,
                 span_s, span_s > 0 ? static_cast<double>(s.prompts) / span_s : 0.0,
                 static_cast<unsigned long long>(s.time_resets));
    std::println("  lost: {} blocks, {} records; {} bytes skipped",
                 static_cast<unsigned long long>(s.stats.blocks_lost),
                 static_cast<unsigned long long>(s.stats.records_lost),
                 static_cast<unsigned long long>(s.stats.bytes_skipped));
    std::println("  ends: {}", s.stats.end_of_run ? "end of run"
                               : s.stats.end_of_file
                                   ? "end of file, the run continues in the next file"
                                   : "no closing block (the writer did not finish this file)");
    if (r.header()->major >= lm::version_major) {
      std::println("  readout nodes: {}, {} records whose nodes do not read their crystals",
                   s.topology ? "checked against the metadata's topology"
                              : "no topology in the metadata",
                   static_cast<unsigned long long>(s.node_mismatches));
    }
    print_issues(s.issues);
    if (!s.issues.empty() || !s.stats.end_of_file || s.node_mismatches > 0) {
      status = 1;
    }
  }
  return status;
}

// Every file intact and closed; the last one ends the run, the others continue it.
int verify(const std::vector<std::string>& files) {
  int bad = 0;
  for (std::size_t k = 0; k < files.size(); ++k) {
    const auto bytes = read_file(files[k]);
    lm::Reader r{bytes};
    std::string problem;
    if (!r.header()) {
      problem = std::string{"file header "} + std::string{lm::to_string(r.header().error())};
    } else {
      const auto s = walk(r, [](const Coincidence&) {});
      const bool last = k + 1 == files.size();
      if (!s.issues.empty()) {
        problem = std::to_string(s.issues.size()) + " damaged or missing block(s), " +
                  std::to_string(s.stats.records_lost) + " records lost";
      } else if (!s.stats.end_of_file) {
        problem = "no closing block";
      } else if (s.node_mismatches > 0) {
        problem =
            std::to_string(s.node_mismatches) + " record(s) whose nodes do not read their crystals";

      } else if (last != s.stats.end_of_run) {
        problem = last ? "the run continues after the last file given" : "the run ends before the last file";
      }
    }
    const bool unchecked = problem.empty() && r.header() &&
                           r.header()->major >= lm::version_major &&
                           !walk_topology(r.header()->metadata);
    std::println("{}: {}", files[k],
                 !problem.empty() ? problem.c_str()
                 : unchecked      ? "ok (readout nodes not checked: no topology)"
                                  : "ok");
    bad += problem.empty() ? 0 : 1;
  }
  return bad == 0 ? 0 : 1;
}

bool write_raw(const std::string& path, std::span<const std::byte> data) {
  std::ofstream out{path, std::ios::binary};
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): ostream writes chars
  out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
  return static_cast<bool>(out.flush());
}

template <typename T>
std::vector<std::byte> little_endian(const std::vector<T>& v) {
  std::vector<std::byte> out(v.size() * sizeof(T));
  for (std::size_t i = 0; i < v.size(); ++i) {
    for (std::size_t b = 0; b < sizeof(T); ++b) {
      out[i * sizeof(T) + b] = static_cast<std::byte>((static_cast<std::uint64_t>(v[i]) >> (8 * b)) & 0xFFU);
    }
  }
  return out;
}

int sino(const std::vector<std::string>& files, const std::string& prefix, sino::SinogramConfig cfg) {
  // The delayed window's offset is in the metadata of the first file.
  {
    const auto bytes = read_file(files.front());
    const auto h = lm::parse_file_header(bytes);
    if (!h) {
      std::println(stderr, "minidaq_listmode: {}: file header {}", files.front(),
                   std::string{lm::to_string(h.error())});
      return 1;
    }
    // The metadata comes from a file: read as untrusted input (MDQ-PR-075, CAPA-0005).
    if (const auto delay = minidaq::control::metadata_delayed_window_ps(h->metadata)) {
      cfg.delayed_window_ps = *delay;
    } else {
      std::println(
          stderr,
          "minidaq_listmode: no integer records.delayed_window_ps in the metadata; using {} ps",
          static_cast<long long>(cfg.delayed_window_ps));
    }
  }
  if (auto v = sino::validate(cfg); !v) {
    std::println(stderr, "minidaq_listmode: {}", v.error());
    return 2;
  }
  sino::Histogrammer h{cfg};
  int status = 0;
  for (const auto& f : files) {
    const auto bytes = read_file(f);
    lm::Reader r{bytes};
    const auto s = walk(r, [&](const Coincidence& c) { h.add(c); });
    if (!s.issues.empty()) {
      std::println(stderr, "{}: {} issue(s), {} records lost; histogrammed what was intact", f,
                   s.issues.size(), static_cast<unsigned long long>(s.stats.records_lost));
      status = 1;
    }
  }
  const auto& st = h.stats();
  const std::string pf = prefix + ".prompts.u32";
  const std::string df = prefix + ".delayeds.u32";
  const std::string mf = prefix + ".michelogram.u64";
  const auto name = [](const std::string& p) { return p.substr(p.find_last_of('/') + 1); };
  std::string comment = "from";
  for (const auto& f : files) {
    comment += " " + name(f);
  }
  const std::string hdr = sino::interfile_header(h, name(pf), name(df), comment);
  std::vector<std::uint32_t> plane;
  for (const auto v : h.collapsed()) {
    plane.push_back(static_cast<std::uint32_t>(v));
  }
  if (!write_raw(prefix + ".hdr", std::as_bytes(std::span{hdr})) || !write_raw(pf, little_endian(h.prompts())) ||
      !write_raw(df, little_endian(h.delayeds())) || !write_raw(mf, little_endian(h.michelogram())) ||
      !write_raw(prefix + ".prompts2d.u32", little_endian(plane))) {
    std::println(stderr, "minidaq_listmode: cannot write {}.*", prefix);
    return 1;
  }
  std::println(
      "binned {} prompts, {} delayeds; outside the FOV {}, above the ring difference {}, outside "
      "the TOF range {}, no angle {}, invalid {}",
      static_cast<unsigned long long>(st.prompts), static_cast<unsigned long long>(st.delayeds),
      static_cast<unsigned long long>(st.outside_fov),
      static_cast<unsigned long long>(st.ring_difference),
      static_cast<unsigned long long>(st.tof_outside), static_cast<unsigned long long>(st.no_angle),
      static_cast<unsigned long long>(st.invalid_crystal));
  std::println(
      "wrote {}.hdr: {} TOF x {} slices x {} views x {} radial bins ({} bytes per sinogram)",
      prefix, cfg.tof_bins, sino::num_ssrb_slices, sino::num_views, h.radial_bins(),
      h.prompts().size() * 4);
  return status;
}

int run(int argc, char** argv) {
  if (argc < 3) {
    std::fputs(usage, stderr);
    return 2;
  }
  const std::string_view cmd{argv[1]};
  std::vector<std::string> files;
  std::string out;
  sino::SinogramConfig cfg;
  bool ok = true;
  for (int i = 2; i < argc && ok; ++i) {
    const std::string_view a{argv[i]};
    const bool has_value = i + 1 < argc;
    const std::string_view v = has_value ? argv[i + 1] : "";
    // sino: the output prefix; verify-run: the directory of public keys.
    if ((cmd == "sino" && a == "--out" && has_value) ||
        (cmd == "verify-run" && a == "--keys" && has_value)) {
      out = v;
    } else if (cmd == "sino" && a == "--fov" && has_value) {
      ok = parse_into(v, cfg.fov_radius_mm, 1.0, 149.0);
    } else if (cmd == "sino" && a == "--mrd" && has_value) {
      ok = parse_into(v, cfg.max_ring_difference, std::uint32_t{0}, std::uint32_t{47});
    } else if (cmd == "sino" && a == "--tof-bins" && has_value) {
      ok = parse_into(v, cfg.tof_bins, std::uint32_t{1}, std::uint32_t{255});
    } else if (cmd == "sino" && a == "--tof-bin-ps" && has_value) {
      ok = parse_into(v, cfg.tof_bin_ps, std::int64_t{1}, std::int64_t{100'000});
    } else if (a.starts_with("--")) {
      ok = false;
    } else {
      files.emplace_back(a);
      continue;
    }
    ++i;  // the option's value
  }
  if (!ok || files.empty() || ((cmd == "sino" || cmd == "verify-run") && out.empty())) {
    std::fputs(usage, stderr);
    return 2;
  }
  if (cmd == "info") {
    return info(files);
  }
  if (cmd == "verify") {
    return verify(files);
  }
  if (cmd == "sino") {
    return sino(files, out, cfg);
  }
  if (cmd == "verify-run") {
    int status = 0;
    for (const auto& f : files) {
      const auto key = control::verify_signed_run(f, out);
      if (key) {
        std::println("{}: signed by {}, every file unchanged", f, *key);
      } else {
        std::println("{}: NOT VERIFIED: {}", f, key.error());
        status = 1;
      }
    }
    return status;
  }
  std::fputs(usage, stderr);
  return 2;
}

}  // namespace

int main(int argc, char** argv) {
  try {
    return run(argc, argv);
  } catch (const std::exception& e) {
    // Not std::print: it throws when it cannot write, and nothing would catch it here.
    // NOLINTNEXTLINE(modernize-use-std-print)
    std::fprintf(stderr, "minidaq_listmode: %s\n", e.what());
    return 2;
  }
}
