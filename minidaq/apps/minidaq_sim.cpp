// SPDX-License-Identifier: MIT
// minidaq_sim: run the detector simulator, print where the photons went and
// the coincidence counts by truth, optionally write the singles (Chapter 8).
// Then run the coincidence sorter on the same singles and classify what it
// found with the ground truth (Chapter 10). Optionally apply front-end dead
// time and pile-up first, use a NEMA-style line source, and print one line of
// count rates for scripts (Chapter 11). Optionally write the coincidences to
// MDQ-L1 list-mode files with the sink the DAQ uses (Chapter 12).
//
//   minidaq_sim --activity 5e6 --seconds 0.5 --phantom 90 --truth singles.csv
//   minidaq_sim --activity 20e6 --policy take_winner_of_goods --fov 120
//   minidaq_sim --nema 1 --activity 100e6 --deadtime paralyzable --tau 200 --pileup 1
//   minidaq_sim --source point --center 40,-25,0 --phantom 0 --fov 120 --listmode out/
//   minidaq_sim --gain-spread 0.1 --saturation 4000 --time-skew 300 --words raw.bin --crystal-truth
//   k.csv
//
// The last form simulates an uncalibrated detector (Chapter 26): each crystal its own gain and
// channel delay, and a saturating SiPM; --crystal-truth writes what a calibration should find.
//
//   minidaq_sim --efficiency-spread 0.05 --listmode out/ --truth-sino out/truth
//
// gives each crystal its own detection efficiency (Chapter 27), writes the run record with the
// singles of each crystal that the corrections need, and writes sinograms of the prompts that
// the truth says are trues, scatters and randoms (out/truth.trues.u32 and so on, in the layout of
// minidaq_listmode sino). --crystal-seed keeps the crystals of one scanner across runs with
// different seeds; --source-radius and --source-length make a cylinder that fills the field of
// view, the normalization source.
#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <exception>
#include <fstream>
#include <memory>
#include <print>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <nlohmann/json.hpp>

#include "minidaq/config/acquisition_config.hpp"
#include "minidaq/control/corrections_record.hpp"
#include "minidaq/control/listmode_sink.hpp"
#include "minidaq/core/parse_number.hpp"
#include "minidaq/format/packed_single.hpp"
#include "minidaq/processing/coincidence_sorter.hpp"
#include "minidaq/processing/count_rates.hpp"
#include "minidaq/processing/singles_counter.hpp"
#include "minidaq/processing/sinogram.hpp"
#include "minidaq/sim/dead_time.hpp"
#include "minidaq/sim/detector_simulator.hpp"
#include "minidaq/sim/readout_link.hpp"
#include "minidaq/sim/truth_counter.hpp"

namespace {

struct FileCloser {
  void operator()(std::FILE* f) const noexcept { (void)std::fclose(f); }  // NOLINT(cppcoreguidelines-owning-memory): owned by the unique_ptr
};
using File = std::unique_ptr<std::FILE, FileCloser>;

constexpr const char* usage =
    "usage: minidaq_sim [--activity BQ] [--seconds S] [--source point|cylinder] [--phantom "
    "RADIUS_MM]\n"
    "                   [--window PS] [--elow KEV] [--ehigh KEV] [--ctr PS] [--seed N]\n"
    "                   [--words FILE] [--truth FILE.csv]\n"
    "                   [--mode fixed|per_single] [--policy NAME] [--delay PS] [--sectors N] "
    "[--fov MM]\n"
    "                   [--deadtime none|non_paralyzable|paralyzable] [--tau NS] [--pileup 0|1]\n"
    "                   [--deadtime-unit block|crystal] [--nema 0|1]\n"
    "                   [--center X,Y,Z] [--listmode DIR] [--max-file-mib N] [--fsync "
    "none|close|interval]\n"
    "                   [--gain-spread F] [--saturation KEV] [--time-skew PS] [--crystal-truth "
    "FILE.csv]\n"
    "                   [--efficiency-spread F] [--truth-sino PREFIX]\n"
    "                   [--source-radius MM] [--source-length MM] [--crystal-seed N]\n";
// Chapter 33.
constexpr const char* usage_link =
    "                   [--link 0|1]\n"
    "  --link 1 passes the singles through the readout link's MDQ-P1 encoding before the sorter\n"
    "  (5 ps, 0.5 keV), as minidaq_send and minidaq_server do\n";

// What the truth says a coincidence is (Chapter 27's truth sinograms).
constexpr std::uint8_t kind_true = 0;
constexpr std::uint8_t kind_scatter = 1;
constexpr std::uint8_t kind_random = 2;
constexpr std::uint8_t kind_delayed = 3;

bool write_raw(const std::string& path, std::span<const std::byte> data) {
  std::ofstream out{path, std::ios::binary};
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): ostream writes chars
  out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
  return static_cast<bool>(out.flush());
}

std::vector<std::byte> little_endian(const std::vector<std::uint32_t>& v) {
  std::vector<std::byte> out(v.size() * 4);
  for (std::size_t i = 0; i < v.size(); ++i) {
    for (std::size_t b = 0; b < 4; ++b) {
      out[i * 4 + b] = static_cast<std::byte>((v[i] >> (8 * b)) & 0xFFU);
    }
  }
  return out;
}

// Sinograms of the sorted coincidences, the prompts split by what the truth says they are: in the
// layout of minidaq_listmode sino (SSRB, no TOF), so that a correction can be checked bin by bin.
bool write_truth_sinograms(const std::string& prefix, const minidaq::SorterConfig& sorter,
                           const std::vector<minidaq::Coincidence>& found, const std::vector<std::uint8_t>& kinds) {
  using namespace minidaq;
  sino::SinogramConfig sc;
  if (sorter.fov_radius_mm > 0.0) {  // else the default, as minidaq_listmode sino uses
    sc.fov_radius_mm = sorter.fov_radius_mm;
  }
  sc.delayed_window_ps = sorter.delay.count();
  if (!sino::validate(sc)) {
    return false;
  }
  // One histogrammer per class; a prompt goes to its class's, a delayed to the first's delayeds.
  std::vector<sino::Histogrammer> h(3, sino::Histogrammer{sc});
  for (std::size_t i = 0; i < found.size(); ++i) {
    h[kinds[i] == kind_delayed ? 0 : kinds[i]].add(found[i]);
  }
  sino::Histogrammer all{sc};
  for (const auto& c : found) {
    all.add(c);
  }
  const auto name = [](const std::string& p) { return p.substr(p.find_last_of('/') + 1); };
  const std::string hdr =
      sino::interfile_header(all, name(prefix + ".prompts.u32"), name(prefix + ".delayeds.u32"), "minidaq_sim truth");
  return write_raw(prefix + ".hdr", std::as_bytes(std::span{hdr})) &&
         write_raw(prefix + ".prompts.u32", little_endian(all.prompts())) &&
         write_raw(prefix + ".delayeds.u32", little_endian(all.delayeds())) &&
         write_raw(prefix + ".trues.u32", little_endian(h[0].prompts())) &&
         write_raw(prefix + ".scatters.u32", little_endian(h[1].prompts())) &&
         write_raw(prefix + ".randoms.u32", little_endian(h[2].prompts()));
}

double percent(std::uint64_t part, std::uint64_t whole) {
  return whole == 0 ? 0.0 : 100.0 * static_cast<double>(part) / static_cast<double>(whole);
}

// [snippet:classify]
// Runs the sorter on the simulated singles and classifies each coincidence it
// found by looking its two singles up in the ground truth.
minidaq::CountRates print_sorter_report(const minidaq::SorterConfig& cfg,
                                        const std::vector<minidaq::sim::TruthSingle>& truth, double seconds,
                                        std::vector<minidaq::Coincidence>& found,
                                        std::vector<std::uint8_t>& kinds, minidaq::SorterStats& stats_out) {
  using namespace minidaq;
  std::vector<Single> singles;
  singles.reserve(truth.size());
  // (time, crystal) identifies a single; the simulator does not repeat one.
  std::unordered_map<std::uint64_t, std::size_t> index;
  index.reserve(truth.size());
  const auto key = [](const Single& s) {
    return (static_cast<std::uint64_t>(s.time.count()) << 15U) ^ s.crystal.value();
  };
  std::uint64_t ambiguous = 0;
  for (std::size_t i = 0; i < truth.size(); ++i) {
    singles.push_back(truth[i].single);
    if (!index.emplace(key(truth[i].single), i).second) {
      ++ambiguous;
    }
  }
  CoincidenceSorter sorter{cfg};
  sorter.push(singles, found);
  sorter.flush(found);
  std::uint64_t trues = 0;
  std::uint64_t scatters = 0;
  std::uint64_t randoms = 0;
  kinds.assign(found.size(), kind_delayed);
  for (std::size_t i = 0; i < found.size(); ++i) {
    const Coincidence& c = found[i];
    if (c.kind != CoincidenceKind::prompt) {
      continue;
    }
    const auto& a = truth[index.at(key(c.first))];
    const auto& b = truth[index.at(key(c.second))];
    if (a.decay != b.decay) {
      ++randoms;
      kinds[i] = kind_random;
    } else if (a.scattered || b.scattered) {
      ++scatters;
      kinds[i] = kind_scatter;
    } else {
      ++trues;
      kinds[i] = kind_true;
    }
  }
  // [/snippet:classify]
  const SorterStats& st = sorter.stats();
  stats_out = st;
  const auto rate = [&](std::uint64_t n) { return static_cast<double>(n) / seconds; };
  std::println("sorter: {} window, {}, delay {} ps, sectors >= {} apart, fov {:.0f} mm",
               std::string{to_string(cfg.mode)}, std::string{to_string(cfg.multiples)},
               static_cast<long long>(cfg.delay.count()), cfg.min_sector_difference,
               cfg.fov_radius_mm);
  std::println("  prompts   {:10}  {:8.0f} /s", static_cast<unsigned long long>(st.prompts),
               rate(st.prompts));
  std::println("    trues   {:10}  {:8.0f} /s", static_cast<unsigned long long>(trues),
               rate(trues));
  std::println("    scatter {:10}  {:8.0f} /s", static_cast<unsigned long long>(scatters),
               rate(scatters));
  std::println("    randoms {:10}  {:8.0f} /s  {:5.1f}% of prompts",
               static_cast<unsigned long long>(randoms), rate(randoms),
               percent(randoms, st.prompts));
  std::println("    from multiples {:5}",
               static_cast<unsigned long long>(st.prompts_from_multiples));
  if (cfg.delay.count() > 0) {
    const double err = randoms == 0 ? 0.0
                                    : 100.0 * (static_cast<double>(st.delayed) - static_cast<double>(randoms)) /
                                          static_cast<double>(randoms);
    std::println("  delayed   {:10}  {:8.0f} /s  randoms estimate {:+.1f}% from truth",
                 static_cast<unsigned long long>(st.delayed), rate(st.delayed), err);
  }
  std::println("  multiple windows {} ({} singles), geometry rejected {}, ambiguous singles {}",
               static_cast<unsigned long long>(st.multiple_windows),
               static_cast<unsigned long long>(st.singles_in_multiples),
               static_cast<unsigned long long>(st.geometry_rejected),
               static_cast<unsigned long long>(ambiguous));
  return CountRates{.trues = rate(trues), .scatters = rate(scatters), .randoms = rate(randoms)};
}

int run(int argc, char** argv) {
  using namespace minidaq::sim;
  SimulatorConfig cfg;
  double seconds = 0.1;
  double phantom_mm = 90.0;
  bool cylinder = true;
  CountingWindow window{minidaq::Picoseconds{4'000}, 435.0, 650.0};
  std::string words_path;
  std::string truth_path;
  std::string crystal_truth_path;  // Chapter 26: each crystal's gain and delay, CSV
  std::string truth_sino_prefix;   // Chapter 27: sinograms of trues, scatters and randoms
  double source_radius_mm = 0.0;   // Chapter 27: a cylinder's radius other than the default
  double source_length_mm = 0.0;   // and its length
  minidaq::SorterConfig sorter;
  DeadTimeConfig dead;
  bool nema = false;
  bool link = false;  // Chapter 33: quantize the singles as the readout link does
  bool center_given = false;
  physics::Vec3 center{0.0, 0.0, 0.0};
  minidaq::config::AcquisitionConfig listmode;  // its output section, and the metadata of the files
  for (int i = 1; i < argc; i += 2) {  // every option takes a value
    const std::string_view a{argv[i]};
    const std::string_view v = i + 1 < argc ? argv[i + 1] : "";
    bool ok = true;
    if (a == "--activity") {
      ok = minidaq::parse_into(v, cfg.activity_bq, 1.0, 1e10);
    } else if (a == "--seconds") {
      ok = minidaq::parse_into(v, seconds, 1e-6, 10.0);  // all singles are kept in memory
    } else if (a == "--source") {
      ok = v == "point" || v == "cylinder";
      cylinder = v == "cylinder";
    } else if (a == "--phantom") {
      ok = minidaq::parse_into(v, phantom_mm, 0.0, 140.0);
    } else if (a == "--window") {
      std::int64_t ps = 0;
      ok = minidaq::parse_into(v, ps, std::int64_t{1}, std::int64_t{1'000'000});
      window.width = minidaq::Picoseconds{ps};
    } else if (a == "--elow") {
      ok = minidaq::parse_into(v, window.energy_low_kev, 0.0, 2000.0);
    } else if (a == "--ehigh") {
      ok = minidaq::parse_into(v, window.energy_high_kev, 0.0, 2000.0);
    } else if (a == "--ctr") {
      ok = minidaq::parse_into(v, cfg.detector.ctr_fwhm_ps, 0.0, 10'000.0);
    } else if (a == "--seed") {
      ok = minidaq::parse_into(v, cfg.seed, std::uint64_t{0}, ~std::uint64_t{0});
    } else if (a == "--mode") {
      const auto m = minidaq::parse_window_mode(v);
      ok = m.has_value();
      sorter.mode = ok ? *m : sorter.mode;
    } else if (a == "--policy") {
      const auto p = minidaq::parse_multiples_policy(v);
      ok = p.has_value();
      sorter.multiples = ok ? *p : sorter.multiples;
    } else if (a == "--delay") {
      std::int64_t ps = 0;
      ok = minidaq::parse_into(v, ps, std::int64_t{0}, std::int64_t{1'000'000'000});
      sorter.delay = minidaq::Picoseconds{ps};
    } else if (a == "--sectors") {
      ok = minidaq::parse_into(v, sorter.min_sector_difference, std::uint32_t{0}, std::uint32_t{12});
    } else if (a == "--fov") {
      ok = minidaq::parse_into(v, sorter.fov_radius_mm, 0.0, 149.0);
    } else if (a == "--deadtime") {
      const auto m = parse_dead_time_model(v);
      ok = m.has_value();
      dead.model = ok ? *m : dead.model;
    } else if (a == "--tau") {
      double tau_ns = 0.0;
      ok = minidaq::parse_into(v, tau_ns, 0.0, 100'000.0);
      dead.tau = minidaq::Picoseconds{static_cast<std::int64_t>(tau_ns * 1e3)};
    } else if (a == "--pileup") {
      ok = v == "0" || v == "1";
      dead.pileup = v == "1";
    } else if (a == "--deadtime-unit") {
      ok = v == "block" || v == "crystal";
      dead.unit = v == "crystal" ? DeadTimeUnit::crystal : DeadTimeUnit::block;
    } else if (a == "--nema") {
      ok = v == "0" || v == "1";
      nema = v == "1";
    } else if (a == "--center") {
      // x,y,z in mm
      const auto c1 = v.find(',');
      const auto c2 = c1 == std::string_view::npos ? c1 : v.find(',', c1 + 1);
      ok = c2 != std::string_view::npos &&
           minidaq::parse_into(v.substr(0, c1), center.x, -140.0, 140.0) &&
           minidaq::parse_into(v.substr(c1 + 1, c2 - c1 - 1), center.y, -140.0, 140.0) &&
           minidaq::parse_into(v.substr(c2 + 1), center.z, -100.0, 100.0);
      center_given = true;
    } else if (a == "--listmode" && !v.empty()) {
      listmode.output.type = "listmode";
      listmode.output.directory = v;
    } else if (a == "--max-file-mib") {
      ok = minidaq::parse_into(v, listmode.output.max_file_mib, std::uint64_t{1},
                               std::uint64_t{1} << 20);
    } else if (a == "--fsync") {
      ok = v == "none" || v == "close" || v == "interval";
      listmode.output.fsync = v;
    } else if (a == "--words" && !v.empty()) {
      words_path = v;
    } else if (a == "--truth" && !v.empty()) {
      truth_path = v;
    } else if (a == "--gain-spread") {
      ok = minidaq::parse_into(v, cfg.detector.gain_spread, 0.0, 0.5);
    } else if (a == "--saturation") {
      ok = minidaq::parse_into(v, cfg.detector.saturation_kev, 0.0, 1.0e6);
    } else if (a == "--time-skew") {
      ok = minidaq::parse_into(v, cfg.detector.time_skew_ps, 0.0, 4'000.0);
    } else if (a == "--crystal-truth" && !v.empty()) {
      crystal_truth_path = v;
    } else if (a == "--efficiency-spread") {
      ok = minidaq::parse_into(v, cfg.detector.efficiency_spread, 0.0, 0.3);
    } else if (a == "--source-radius") {
      ok = minidaq::parse_into(v, source_radius_mm, 1.0, 140.0);
    } else if (a == "--crystal-seed") {
      ok = minidaq::parse_into(v, cfg.detector.crystal_seed, std::uint64_t{0}, ~std::uint64_t{0});
    } else if (a == "--source-length") {
      ok = minidaq::parse_into(v, source_length_mm, 1.0, 1'000.0);
    } else if (a == "--truth-sino" && !v.empty()) {
      truth_sino_prefix = v;
    } else if (a == "--link") {
      ok = v == "0" || v == "1";
      link = v == "1";
    } else {
      ok = false;
    }
    if (!ok) {
      std::fputs(usage, stderr);
      std::fputs(usage_link, stderr);
      return 2;
    }
  }
  if (cylinder) {
    // A brain-sized uniform cylinder inside the water phantom.
    cfg.source = {SourceShape::Kind::cylinder, {0.0, 0.0, 0.0}, std::min(80.0, phantom_mm > 0 ? phantom_mm - 10.0 : 80.0),
                  100.0};
    // Chapter 27's normalization source: a cylinder that fills the field of view.
    if (source_radius_mm > 0.0) {
      cfg.source.radius_mm = source_radius_mm;
    }
    if (source_length_mm > 0.0) {
      cfg.source.length_mm = source_length_mm;
    }
  }
  if (phantom_mm > 0.0) {
    cfg.phantom = {phantom_mm, 180.0};
  }
  if (center_given) {
    cfg.source.center_mm = center;
  }
  if (nema) {
    // NEMA NU 2-style count-rate phantom: a 203 mm diameter, 700 mm long
    // cylinder with a line source 45 mm off the axis (verify: the dimensions
    // against the NU 2 edition in use). Our water stands in for polyethylene,
    // and most of the 700 mm lie outside this short scanner's axial field of
    // view, as they would in a brain scanner.
    cfg.phantom = {101.5, 700.0};
    cfg.source = {SourceShape::Kind::cylinder, {0.0, -45.0, 0.0}, 1.6, 700.0};
  }
  if (auto v = validate(dead); !v) {
    std::println(stderr, "minidaq_sim: {}", v.error());
    return 2;
  }
  if (auto v = validate(cfg); !v) {
    std::println(stderr, "minidaq_sim: {}", v.error());
    return 2;
  }
  sorter.window = window.width;
  sorter.energy_low_kev = window.energy_low_kev;
  sorter.energy_high_kev = window.energy_high_kev;
  if (auto v = minidaq::validate(sorter); !v) {
    std::println(stderr, "minidaq_sim: sorter: {}", v.error());
    return 2;
  }

  DetectorSimulator sim{cfg};
  const auto generated = sim.generate_until(minidaq::Picoseconds{static_cast<std::int64_t>(seconds * 1e12)});
  DeadTime front_end{dead};
  std::vector<TruthSingle> singles;
  singles.reserve(generated.size());
  front_end.push(generated, singles);
  front_end.flush(singles);
  if (link) {
    quantize_as_on_link(singles);
  }
  const auto& st = sim.stats();
  const auto counts = count_coincidences(singles, window);

  std::println("decays                {:12}  ({:.3g} Bq for {:.3g} s)",
               static_cast<unsigned long long>(st.decays), cfg.activity_bq, seconds);
  std::println("photons               {:12}", static_cast<unsigned long long>(st.photons));
  std::println("  scattered in phantom {:11}  {:5.1f}%",
               static_cast<unsigned long long>(st.scattered_in_phantom),
               percent(st.scattered_in_phantom, st.photons));
  std::println("  left the ring ends   {:11}  {:5.1f}%",
               static_cast<unsigned long long>(st.missed_ring),
               percent(st.missed_ring, st.photons));
  std::println("  passed the crystal   {:11}  {:5.1f}%",
               static_cast<unsigned long long>(st.passed_through),
               percent(st.passed_through, st.photons));
  std::println("  below threshold      {:11}  {:5.1f}%",
               static_cast<unsigned long long>(st.below_threshold),
               percent(st.below_threshold, st.photons));
  if (cfg.detector.efficiency_spread > 0.0) {
    std::println("  not detected         {:11}  {:5.1f}%",
                 static_cast<unsigned long long>(st.not_detected),
                 percent(st.not_detected, st.photons));
  }
  // The simulator stops at the first single at or after the end; the singles of the decays it had
  // simulated past the end are counted in its statistics but not used (MDQ-PR-055).
  std::println("  recorded singles     {:11}  {:5.1f}%", generated.size(),
               percent(generated.size(), st.photons));
  if (st.singles > generated.size()) {
    std::println("  past the end         {:11}  (simulated, not used)",
                 static_cast<unsigned long long>(st.singles - generated.size()));
  }
  if (dead.model != DeadTimeModel::none) {
    const auto& d = front_end.stats();
    std::println("dead time {} per {}, {:.0f} ns{}: {} lost ({:.1f}%), {} piled up",
                 std::string{to_string(dead.model)},
                 dead.unit == DeadTimeUnit::block ? "block" : "crystal",
                 static_cast<double>(dead.tau.count()) / 1e3, dead.pileup ? ", pile-up" : "",
                 static_cast<unsigned long long>(d.lost), percent(d.lost, d.singles_in),
                 static_cast<unsigned long long>(d.piled_up));
  }
  std::println("window {} ps, energy {:.0f} to {:.0f} keV: {} singles",
               static_cast<long long>(window.width.count()), window.energy_low_kev,
               window.energy_high_kev, static_cast<unsigned long long>(counts.singles));
  std::println("  trues     {:10}  {:8.0f} /s", static_cast<unsigned long long>(counts.trues),
               static_cast<double>(counts.trues) / seconds);
  std::println("  scatters  {:10}  {:8.0f} /s  scatter fraction {:.3f}",
               static_cast<unsigned long long>(counts.scatters),
               static_cast<double>(counts.scatters) / seconds,
               counts.trues + counts.scatters == 0
                   ? 0.0
                   : static_cast<double>(counts.scatters) /
                         static_cast<double>(counts.trues + counts.scatters));
  std::println("  randoms   {:10}  {:8.0f} /s", static_cast<unsigned long long>(counts.randoms),
               static_cast<double>(counts.randoms) / seconds);
  std::println("  multiples {:10}  {:8.0f} /s", static_cast<unsigned long long>(counts.multiples),
               static_cast<double>(counts.multiples) / seconds);

  std::vector<minidaq::Coincidence> found;
  std::vector<std::uint8_t> kinds;
  minidaq::SorterStats sorter_stats;
  const minidaq::CountRates r = print_sorter_report(sorter, singles, seconds, found, kinds, sorter_stats);
  // One line for scripts (measurements/ch11/countrate.py): rates per second.
  std::println(
      "countrate activity={:.6g} singles={:.6g} trues={:.6g} scatters={:.6g} randoms={:.6g} "
      "sf={:.4f} necr1={:.6g} necr2={:.6g}",
      cfg.activity_bq, static_cast<double>(singles.size()) / seconds, r.trues, r.scatters,
      r.randoms, r.scatter_fraction(), r.necr(1.0), r.necr(2.0));

  if (listmode.output.type == "listmode") {
    // The metadata records the sorter that made these coincidences.
    listmode.description = "minidaq_sim";
    listmode.sorter.window_ps = sorter.window.count();
    listmode.sorter.delay_ps = sorter.delay.count();
    listmode.sorter.energy_low_kev = sorter.energy_low_kev;
    listmode.sorter.energy_high_kev = sorter.energy_high_kev;
    listmode.sorter.fov_radius_mm = sorter.fov_radius_mm;
    listmode.sorter.min_sector_difference = sorter.min_sector_difference;
    std::string error;
    auto sink = minidaq::control::make_listmode_sink(listmode, error);
    if (!sink) {
      std::println(stderr, "minidaq_sim: {}", error);
      return 1;
    }
    for (std::size_t i = 0; i < found.size(); i += 4096) {
      sink->write(std::span{found}.subspan(i, std::min<std::size_t>(4096, found.size() - i)));
    }
    // The run record: what was simulated and the truth behind the records,
    // which no measured run has.
    nlohmann::json record = {
        {"simulation",
         {{"program", "minidaq_sim"},
          {"activity_bq", cfg.activity_bq},
          {"seconds", seconds},
          {"seed", cfg.seed},
          {"link", link},
          {"truth",
           {{"trues", counts.trues},
            {"scatters", counts.scatters},
            {"randoms", counts.randoms},
            {"multiples", counts.multiples}}},
          {"sorter_rates_per_s",
           {{"trues", r.trues}, {"scatters", r.scatters}, {"randoms", r.randoms}}}}}};
    // What the corrections need besides the coincidences, as the server records it (Chapter 27).
    minidaq::SinglesCounter counter{sorter.energy_low_kev, sorter.energy_high_kev};
    for (const auto& s : singles) {
      counter.record(std::span{&s.single, 1});
    }
    record["corrections"] = minidaq::control::corrections_record(counter.snapshot(), sorter, sorter_stats);
    if (auto e = sink->close(record.dump())) {
      std::println(stderr, "minidaq_sim: {}", *e);
      return 1;
    }
    std::println("list mode: {}", sink->describe());
    for (const auto& c : sink->counters()) {
      if (c.name == "coincidences" || c.name == "files" || c.name == "bytes") {
        std::println("  {} {}", c.name, static_cast<unsigned long long>(c.value));
      }
    }
  }
  if (!crystal_truth_path.empty()) {
    // The answer a calibration should find (Chapter 26): crystal, gain, delay in ps.
    const File f{std::fopen(crystal_truth_path.c_str(), "w")};  // NOLINT(cppcoreguidelines-owning-memory): owned by File
    bool ok = f != nullptr && std::fprintf(f.get(), "crystal,gain,delay_ps,saturation_kev,efficiency\n") > 0;
    for (std::size_t c = 0; ok && c < sim.crystal_gains().size(); ++c) {
      ok = std::fprintf(f.get(), "%zu,%.6f,%.0f,%.1f,%.6f\n", c, sim.crystal_gains()[c], sim.crystal_skews_ps()[c],
                        cfg.detector.saturation_kev, sim.crystal_efficiencies()[c]) > 0;
    }
    if (!ok) {
      std::println(stderr, "minidaq_sim: cannot write {}", crystal_truth_path);
      return 1;
    }
  }
  if (!truth_sino_prefix.empty()) {
    if (!write_truth_sinograms(truth_sino_prefix, sorter, found, kinds)) {
      std::println(stderr, "minidaq_sim: cannot write {}.*", truth_sino_prefix);
      return 1;
    }
    std::println("truth sinograms: {}.{{trues,scatters,randoms,prompts,delayeds}}.u32",
                 truth_sino_prefix);
  }
  if (!words_path.empty()) {
    const File f{std::fopen(words_path.c_str(), "wb")};  // NOLINT(cppcoreguidelines-owning-memory): owned by File
    bool ok = f != nullptr;
    for (const auto& s : singles) {
      if (!ok) {
        break;
      }
      const std::uint64_t w = minidaq::packed::encode(s.single);
      unsigned char bytes[8];  // NOLINT(cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays): fwrite buffer
      for (int b = 0; b < 8; ++b) {
        bytes[b] = static_cast<unsigned char>(w >> (8 * b));  // little-endian, as on the wire
      }
      ok = std::fwrite(bytes, 1, sizeof bytes, f.get()) == sizeof bytes;
    }
    if (!ok || std::fflush(f.get()) != 0) {
      std::println(stderr, "minidaq_sim: cannot write {}", words_path);
      return 1;
    }
  }
  if (!truth_path.empty()) {
    const File f{std::fopen(truth_path.c_str(), "w")};  // NOLINT(cppcoreguidelines-owning-memory): owned by File
    bool ok = f != nullptr && std::fputs("time_ps,crystal,energy_kev,decay,photon,scattered\n", f.get()) >= 0;
    for (const auto& s : singles) {
      if (!ok) {
        break;
      }
      ok = std::fprintf(f.get(), "%lld,%u,%.2f,%llu,%u,%d\n", static_cast<long long>(s.single.time.count()),
                        s.single.crystal.value(), static_cast<double>(s.single.energy.count()),
                        static_cast<unsigned long long>(s.decay), static_cast<unsigned>(s.photon),
                        s.scattered ? 1 : 0) > 0;
    }
    if (!ok || std::fflush(f.get()) != 0) {
      std::println(stderr, "minidaq_sim: cannot write {}", truth_path);
      return 1;
    }
  }
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  try {
    return run(argc, argv);
  } catch (const std::exception& e) {  // e.g. std::bad_alloc, or JSON with invalid UTF-8
    // Not std::print: it throws when it cannot write, and nothing would catch it here.
    // NOLINTNEXTLINE(modernize-use-std-print)
    std::fprintf(stderr, "minidaq_sim: %s\n", e.what());
    return 2;
  }
}
