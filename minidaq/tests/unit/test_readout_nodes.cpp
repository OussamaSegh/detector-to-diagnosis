// SPDX-License-Identifier: MIT
// Several readout nodes (CR-0037): the simulator divides the scanner's blocks
// among nodes with their own clocks, and the node merge gives back one stream
// whose coincidences are those of the same singles sorted as one stream (the
// single-node oracle).
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

#include "minidaq/config/acquisition_config.hpp"
#include "minidaq/control/adapters.hpp"
#include "minidaq/core/geometry.hpp"
#include "minidaq/format/packed_single.hpp"
#include "minidaq/pipeline/acquisition_pipeline.hpp"
#include "minidaq/processing/coincidence_sorter.hpp"
#include "minidaq/processing/node_merge.hpp"
#include "minidaq/sim/node_source.hpp"
#include "minidaq/sim/paced_source.hpp"
#include "minidaq/sim/readout_nodes.hpp"
#include "minidaq/sim/synthetic_source.hpp"

using namespace minidaq;
using sim::NodeLayout;

namespace {

constexpr std::size_t blocks = ScannerGeometry::num_blocks;

Single at(std::int64_t t, std::uint32_t crystal) {
  return Single{Picoseconds{t}, CrystalId{crystal}, KeV{511.0F}};
}

std::vector<Single> singles(std::size_t n, std::uint64_t seed, double rate_hz = 20e6) {
  sim::SyntheticSource gen{{.rate_hz = rate_hz, .seed = seed}};
  std::vector<Single> v(n);
  gen.generate(std::span<Single>{v});
  return v;
}

// Every coincidence the sorter finds in `in`, prompts and delayed.
std::vector<Coincidence> coincidences(const std::vector<Single>& in) {
  CoincidenceSorter sorter{SorterConfig{}};
  std::vector<Coincidence> out;
  for (std::size_t i = 0; i < in.size(); i += 4096) {
    std::vector<Single> batch(
        in.begin() + static_cast<std::ptrdiff_t>(i),
        in.begin() + static_cast<std::ptrdiff_t>(std::min(in.size(), i + 4096)));
    std::sort(batch.begin(), batch.end(), TimeOrder{});  // as the pipeline's sort stage does
    sorter.push(batch, out);
  }
  sorter.flush(out);
  return out;
}

// A random layout: random node of each block, random offsets within the bound.
NodeLayout random_layout(std::mt19937_64& rng) {
  const std::size_t n = 1 + rng() % sim::max_readout_nodes;
  std::vector<std::uint32_t> node_of_block(blocks);
  for (auto& b : node_of_block) {
    b = static_cast<std::uint32_t>(rng() % n);
  }
  std::uniform_int_distribution<std::int64_t> offset{-sim::max_node_clock_offset.count(),
                                                     sim::max_node_clock_offset.count()};
  std::vector<Picoseconds> offsets(n);
  for (auto& o : offsets) {
    o = Picoseconds{offset(rng)};
  }
  return NodeLayout::of_blocks(std::move(node_of_block), std::move(offsets));
}

// The nodes deliver their streams in chunks of random sizes, in a random
// interleaving, each followed now and then by a time marker, as separate
// acquisition PCs would; the merge releases what it can after each delivery.
std::vector<Single> merged(const std::vector<Single>& all, const NodeLayout& layout,
                           std::mt19937_64& rng, MergerStats* stats = nullptr) {
  const sim::NodeSplitter split{layout};
  std::vector<std::vector<Single>> per_node;
  split.split(all, per_node);
  NodeMerge merge{layout.clock_offset};
  std::vector<std::size_t> pos(per_node.size(), 0);
  std::vector<Single> out;
  std::size_t open = per_node.size();
  std::vector<bool> ended(per_node.size(), false);
  while (open > 0) {
    const std::size_t n = rng() % per_node.size();
    if (ended[n]) {
      continue;
    }
    const std::size_t k = std::min<std::size_t>(per_node[n].size() - pos[n], rng() % 300);
    merge.push(n, std::span{per_node[n]}.subspan(pos[n], k));
    pos[n] += k;
    if (pos[n] == per_node[n].size()) {
      merge.end(n);
      ended[n] = true;
      --open;
    } else if (rng() % 4 == 0) {
      merge.advance(n,
                    per_node[n][pos[n]].time);  // its next single's time: nothing earlier follows
    }
    merge.drain(out);
  }
  merge.flush(out);
  if (stats != nullptr) {
    *stats = merge.stats();
  }
  return out;
}

}  // namespace

TEST(ReadoutNodes, ContiguousRangesCoverEveryBlockAndCheckTheirBounds) {
  // REQ: SRS-SIM-025
  for (std::size_t n = 1; n <= sim::max_readout_nodes; ++n) {
    const auto l = NodeLayout::contiguous(n);
    ASSERT_EQ(l.node_of_block.size(), blocks);
    EXPECT_TRUE(std::is_sorted(l.node_of_block.begin(), l.node_of_block.end())) << n;
    for (std::uint32_t k = 0; k < n; ++k) {
      EXPECT_NE(std::find(l.node_of_block.begin(), l.node_of_block.end(), k), l.node_of_block.end())
          << "node " << k << " of " << n << " reads no block";
    }
  }
  EXPECT_THROW((void)NodeLayout::contiguous(0), std::invalid_argument);
  EXPECT_THROW((void)NodeLayout::contiguous(9), std::invalid_argument);
  EXPECT_NO_THROW(
      (void)NodeLayout::contiguous(2, {Picoseconds{1'000'000}, Picoseconds{-1'000'000}}));
  EXPECT_THROW((void)NodeLayout::contiguous(2, {Picoseconds{1'000'001}, Picoseconds{0}}),
               std::invalid_argument);
  EXPECT_THROW((void)NodeLayout::contiguous(2, {Picoseconds{0}}), std::invalid_argument);
  std::vector<std::uint32_t> bad(blocks, 0);
  bad[5] = 2;
  EXPECT_THROW((void)NodeLayout::of_blocks(bad, {Picoseconds{0}, Picoseconds{0}}),
               std::invalid_argument);
}

TEST(ReadoutNodes, EachNodeGetsItsBlocksInTimeOrderInItsOwnClock) {
  // REQ: SRS-SIM-025
  const auto all = singles(50'000, 3);
  const auto layout = NodeLayout::contiguous(
      4, {Picoseconds{700}, Picoseconds{-1'000'000}, Picoseconds{0}, Picoseconds{999'999}});
  const sim::NodeSplitter split{layout};
  std::vector<std::vector<Single>> per_node;
  split.split(all, per_node);
  ASSERT_EQ(per_node.size(), 4U);
  std::size_t total = 0;
  for (std::size_t n = 0; n < per_node.size(); ++n) {
    total += per_node[n].size();
    EXPECT_TRUE(std::is_sorted(per_node[n].begin(), per_node[n].end(),
                               [](const Single& a, const Single& b) { return a.time < b.time; }));
    for (const Single& s : per_node[n]) {
      ASSERT_EQ(layout.node_of(s.crystal), n);
    }
  }
  EXPECT_EQ(total, all.size());
  // Node 1 reads the first single's block only if the layout says so; its time is shifted by the
  // offset.
  const std::size_t first = layout.node_of(all.front().crystal);
  EXPECT_EQ(per_node[first].front().time, all.front().time + layout.clock_offset[first]);
}

TEST(ReadoutNodes, OneNodeIsTheStreamWithoutNodes) {
  // REQ: SRS-SIM-025
  const auto all = singles(20'000, 9);
  std::vector<std::vector<Single>> per_node;
  sim::NodeSplitter{NodeLayout::contiguous(1)}.split(all, per_node);
  ASSERT_EQ(per_node.size(), 1U);
  EXPECT_EQ(per_node[0], all);
  // The paced source with one node bypasses the merge: the same words as without nodes.
  sim::PacedSource plain{{.seed = 9}, 1e12};
  sim::PacedSource one{{.seed = 9}, 1e12, NodeLayout::contiguous(1)};
  std::vector<std::uint64_t> a(4096), b(4096);
  std::size_t got_a = 0;
  std::size_t got_b = 0;
  while (got_a == 0) {
    got_a = plain(a);
  }
  while (got_b < got_a) {
    got_b += one(std::span{b}.subspan(got_b, got_a - got_b));
  }
  a.resize(got_a);
  b.resize(got_b);
  EXPECT_EQ(a, b);
}

TEST(NodeMerge, SubtractsEachOffsetAndMergesInTimeOrder) {
  // REQ: SRS-MRG-006
  NodeMerge m{{Picoseconds{1'000}, Picoseconds{-500}}};
  const std::vector<Single> a{at(1'100, 1), at(1'300, 2)};  // true 100, 300
  const std::vector<Single> b{at(-300, 3), at(-250, 4)};    // true 200, 250
  m.push(0, a);
  std::vector<Single> out;
  m.drain(out);
  EXPECT_TRUE(out.empty()) << "node 1 has not reported";
  m.push(1, b);
  m.drain(out);
  // Node 0 has reported 300, node 1 250: everything before 250 is released.
  ASSERT_EQ(out.size(), 2U);
  EXPECT_EQ(out[0].time, Picoseconds{100});
  EXPECT_EQ(out[1].time, Picoseconds{200});
  m.advance(1, Picoseconds{-100});  // node 1 is past true time 400; node 0 is still at 300
  m.drain(out);
  ASSERT_EQ(out.size(), 3U);
  EXPECT_EQ(out[2].time, Picoseconds{250});
  m.advance(0, Picoseconds{1'350});  // node 0 is past true time 350
  m.drain(out);
  ASSERT_EQ(out.size(), 4U);
  EXPECT_EQ(out[3].time, Picoseconds{300});
  EXPECT_EQ(m.held(), 0U);
}

TEST(NodeMerge, HoldsEverythingForASlowNodeUntilItReportsOrEnds) {
  // REQ: SRS-MRG-006
  NodeMerge m{{Picoseconds{0}, Picoseconds{0}, Picoseconds{0}}};
  std::vector<Single> out;
  m.push(0, std::vector<Single>{at(10, 1), at(1'000'000'000, 1)});
  m.push(1, std::vector<Single>{at(20, 2), at(2'000'000'000, 2)});
  m.drain(out);
  EXPECT_TRUE(out.empty()) << "node 2 is silent: no max_skew lets the others run ahead";
  m.advance(2, Picoseconds{15});
  m.drain(out);
  ASSERT_EQ(out.size(), 1U);
  m.end(2);
  m.drain(out);
  EXPECT_EQ(out.size(), 2U)
      << "node 2 ended: what is earlier than both other nodes' times is released";
  m.flush(out);
  EXPECT_EQ(out.size(), 4U);
  EXPECT_EQ(m.stats().late, 0U);
}

TEST(NodeMerge, CountsALateSingleNeverDropsItSilently) {
  // REQ: SRS-MRG-006
  NodeMerge m{{Picoseconds{0}, Picoseconds{100}}};
  std::vector<Single> out;
  m.push(0, std::vector<Single>{at(1'000, 1)});
  m.advance(1, Picoseconds{2'100});  // node 1 promises nothing before true 2000 ...
  m.drain(out);
  m.push(1, std::vector<Single>{at(600, 2)});  // ... then sends true 500, broken promise
  m.flush(out);
  EXPECT_EQ(m.stats().singles_in, m.stats().singles_out + m.stats().late + m.stats().out_of_order);
  EXPECT_EQ(m.stats().late + m.stats().out_of_order, 1U);
  EXPECT_THROW(NodeMerge{std::vector<Picoseconds>{}}, std::invalid_argument);
  EXPECT_THROW(m.end(2), std::out_of_range);  // no such node (coverage review of 2.2.0)
}

// [snippet:oracle]
TEST(NodeMerge, MergedCoincidencesEqualTheSingleNodeOracle) {
  // REQ: SRS-MRG-007
  std::mt19937_64 rng{2026};
  for (int c = 0; c < 60; ++c) {
    const std::uint64_t seed = rng();
    const auto layout = random_layout(rng);
    SCOPED_TRACE("case " + std::to_string(c) + ", seed " + std::to_string(seed) + ", " +
                 std::to_string(layout.nodes()) + " nodes");
    const auto all = singles(30'000, seed, 5e6 + static_cast<double>(rng() % 40) * 1e6);
    MergerStats stats;
    const auto out = merged(all, layout, rng, &stats);
    ASSERT_EQ(out.size(), all.size());
    EXPECT_EQ(stats.late, 0U);
    EXPECT_EQ(stats.out_of_order, 0U);
    // In time order; equal times from one node keep that node's order (SRS-MRG-005).
    EXPECT_TRUE(std::is_sorted(out.begin(), out.end(),
                               [](const Single& a, const Single& b) { return a.time < b.time; }));
    const auto want = coincidences(all);
    ASSERT_FALSE(want.empty());
    EXPECT_EQ(coincidences(out), want);
  }
}
// [/snippet:oracle]

TEST(NodeMerge, TheMultiNodeSourceGivesTheOraclesCoincidences) {
  // REQ: SRS-MRG-007, SRS-SIM-025
  for (std::size_t n : {2U, 4U, 8U}) {
    SCOPED_TRACE(std::to_string(n) + " nodes");
    std::vector<Picoseconds> offsets(n);
    for (std::size_t k = 0; k < n; ++k) {
      offsets[k] =
          Picoseconds{static_cast<std::int64_t>(k % 2 == 0 ? k * 125'000 : -(k * 125'000))};
    }
    sim::MultiNodeSource src{{.seed = 11}, NodeLayout::contiguous(n, offsets)};
    std::vector<Single> out(40'000);
    for (std::size_t i = 0; i < out.size(); i += 1'000) {
      src.generate(std::span{out}.subspan(i, 1'000));
    }
    const auto all = singles(out.size(), 11, 10e6);
    EXPECT_EQ(src.merge().stats().late, 0U);
    // The same singles in the same time order; ties may differ in order.
    auto a = all;
    auto b = out;
    std::stable_sort(a.begin(), a.end(), TimeOrder{});
    std::stable_sort(b.begin(), b.end(), TimeOrder{});
    // `out` stops 40 000 singles into the merged stream, `all` 40 000 into the generated one: the
    // same singles.
    EXPECT_EQ(a, b);
    EXPECT_EQ(coincidences(out), coincidences(all));
  }
}

// The source stage of a run configured with several nodes delivers the merged
// stream: the same words, decoded, as the oracle's singles in time order.
TEST(NodeMerge, AConfigurationWithNodesFeedsTheSourceStageTheMergedStream) {
  // REQ: SRS-CFG-018, SRS-MRG-006
  // The configured offsets reach the layout in node order (adapters.cpp): each list below gives a
  // node an offset the others do not have.
  for (const auto& [oa, ob, oc] : {std::array<const char*, 3>{"250000", "-400000", "0"},
                                   std::array<const char*, 3>{"0", "999999", "-999999"}}) {
    SCOPED_TRACE(std::string{oa} + ", " + ob + ", " + oc);
    const auto cfg = config::parse_config(
        std::string{R"({"schema_version": "3.0", "source": {"type": "synthetic",
      "rate_hz": 1e9, "seed": 4}, "topology": {"nodes": [
        {"name": "a", "blocks": [[0, 23]], "clock_offset_ps": )"} +
        oa + R"(}, {"name": "b", "blocks": [[24, 47]], "clock_offset_ps": )" + ob +
        R"(}, {"name": "c", "blocks": [[48, 71]], "clock_offset_ps": )" + oc + "}]}}");
    ASSERT_TRUE(cfg.has_value()) << config::format_errors(cfg.error());
    std::string error;
    const auto detector = control::make_default_detector(*cfg, error);
    ASSERT_NE(detector, nullptr) << error;
    EXPECT_NE(detector->describe().find("3 readout nodes"), std::string::npos)
        << detector->describe();
    std::vector<std::uint64_t> words(20'000);
    std::size_t got = 0;
    while (got < words.size()) {
      got += detector->read(std::span{words}.subspan(got));
    }
    std::vector<Single> decoded(words.size());
    packed::StreamDecoder dec{ScannerGeometry::num_crystals};
    decoded.resize(dec.decode(words, decoded));
    ASSERT_EQ(decoded.size(), words.size());
    EXPECT_TRUE(std::is_sorted(decoded.begin(), decoded.end(),
                               [](const Single& a, const Single& b) { return a.time < b.time; }));
    // Without the offsets' correction a node 400 ns early would put singles out of order.
    sim::SyntheticSource plain{{.rate_hz = 1e9, .pair_fraction = 0.3, .seed = 4}};
    std::vector<std::uint64_t> expected(words.size());
    plain.generate(expected);
    std::vector<Single> want(expected.size());
    packed::StreamDecoder dec2{ScannerGeometry::num_crystals};
    want.resize(dec2.decode(expected, want));
    EXPECT_EQ(coincidences(decoded), coincidences(want));
  }
}

// CR-0047: the loss of a node. Times of arrival are the caller's monotonic clock, here in ms.
namespace {
std::chrono::nanoseconds ms(std::int64_t v) { return std::chrono::milliseconds{v}; }
}  // namespace

TEST(NodeMerge, ANodeSilentWhileAnotherDeliversIsLostAfterTheTimeoutAndNotBefore) {
  // REQ: SRS-MRG-008
  NodeMerge m{NodeMergeOptions{.clock_offsets = {Picoseconds{0}, Picoseconds{0}},
                               .node_of_block = {},
                               .loss_timeout = ms(200)}};
  std::vector<Single> out;
  const std::vector<Single> a{at(1'000, 0), at(3'000, 0)};
  const std::vector<Single> b{at(2'000, 300)};
  m.push(0, a, ms(0));
  m.push(1, b, ms(0));
  m.drain(out);
  EXPECT_EQ(out.size(), 1U) << "node 1 has reached 2000 ps: what is earlier is released";
  for (std::int64_t t = 10; t < 200; t += 10) {  // node 0 delivers, node 1 says nothing
    const std::vector<Single> more{at(3'000 + t * 1'000, 0)};
    m.push(0, more, ms(t));
    EXPECT_TRUE(m.check(ms(t)).empty()) << t << " ms: not yet";
    EXPECT_EQ(m.node(1).state, NodeState::delivering);
  }
  const std::vector<Single> last{at(300'000, 0)};
  m.push(0, last, ms(200));
  EXPECT_EQ(m.check(ms(200)), std::vector<std::size_t>{1})
      << "200 ms of silence while node 0 delivers";
  EXPECT_EQ(m.node(1).state, NodeState::lost);
  EXPECT_EQ(m.node(1).last, Picoseconds{2'000}) << "its last delivered time is kept";
  EXPECT_TRUE(m.check(ms(210)).empty()) << "declared once";
  m.drain(out);
  EXPECT_EQ(out.size(), 22U) << "it holds nothing back any more: all but node 0's latest single";
  const std::vector<Single> late{at(2'500, 301)};
  m.push(1, late, ms(220));
  EXPECT_EQ(m.node(1).after_loss, 1U) << "it stays lost: what it sends is dropped and counted";
  EXPECT_EQ(m.node(1).state, NodeState::lost);
  EXPECT_EQ(m.stats().late, 0U);
}

TEST(NodeMerge, ALostNodeStaysLostThroughItsMarkersAndItsEnd) {
  // REQ: SRS-MRG-008
  // The release coverage review of 3.0.0: a marker or the end of a node already lost, and a
  // check before anything arrived, had no test.
  NodeMerge m{NodeMergeOptions{.clock_offsets = {Picoseconds{0}, Picoseconds{0}},
                               .node_of_block = {},
                               .loss_timeout = ms(200)}};
  EXPECT_TRUE(m.check(ms(0)).empty()) << "a check before anything arrived starts the clocks";
  const std::vector<Single> b{at(2'000, 300)};
  m.push(1, b, ms(0));
  for (std::int64_t t = 0; t <= 200; t += 50) {
    const std::vector<Single> more{at(3'000 + t * 1'000, 0)};
    m.push(0, more, ms(t));
  }
  ASSERT_EQ(m.check(ms(200)), std::vector<std::size_t>{1});
  m.advance(1, Picoseconds{900'000}, ms(210));
  EXPECT_EQ(m.node(1).state, NodeState::lost) << "a marker does not bring it back";
  EXPECT_EQ(m.node(1).last, Picoseconds{2'000}) << "nor move its last delivered time";
  m.end(1);
  EXPECT_EQ(m.node(1).state, NodeState::lost) << "a lost node that ends is still lost, not ended";
  m.end(0);
  EXPECT_EQ(m.node(0).state, NodeState::ended);
}

TEST(NodeMerge, NoNodeIsLostWhileEveryNodeIsSilent) {
  // REQ: SRS-MRG-008
  NodeMerge m{NodeMergeOptions{.clock_offsets = {Picoseconds{0}, Picoseconds{0}, Picoseconds{0}},
                               .node_of_block = {},
                               .loss_timeout = ms(200)}};
  const std::vector<Single> one{at(1'000, 0)};
  m.push(0, one, ms(0));
  m.advance(1, Picoseconds{1'000}, ms(0));
  m.advance(2, Picoseconds{1'000}, ms(0));
  EXPECT_TRUE(m.check(ms(5'000)).empty()) << "five seconds without a single from anyone: idle";
  for (std::size_t n = 0; n < 3; ++n) {
    EXPECT_EQ(m.node(n).state, NodeState::silent);
  }
  m.end(2);
  m.advance(0, Picoseconds{9'000}, ms(5'010));
  EXPECT_EQ(m.check(ms(5'020)), std::vector<std::size_t>{})
      << "node 1's silence is 5 s old, but node 0 resumed only 10 ms ago: silence counts from then";
  m.advance(0, Picoseconds{10'000}, ms(5'100));
  EXPECT_EQ(m.check(ms(5'210)), std::vector<std::size_t>{1})
      << "200 ms after node 0 resumed, while it delivers";
  EXPECT_EQ(m.node(2).state, NodeState::ended) << "an ended node is never lost";
  NodeMerge never{std::vector<Picoseconds>{Picoseconds{0}, Picoseconds{0}}};
  never.push(0, one, ms(0));
  EXPECT_TRUE(never.check(ms(1'000'000)).empty()) << "no loss timeout: no node is ever lost";
}

TEST(NodeMerge, ASingleOfACrystalItsNodeDoesNotReadIsCountedAndDropped) {
  // REQ: SRS-MRG-010
  std::vector<std::uint8_t> node_of_block(blocks, 0);
  node_of_block[1] = 1;  // crystals 16 to 31 of every ring are node 1's
  NodeMerge m{NodeMergeOptions{.clock_offsets = {Picoseconds{0}, Picoseconds{0}},
                               .node_of_block = node_of_block,
                               .loss_timeout = {}}};
  const std::vector<Single> zero{at(1'000, 3), at(2'000, 20), at(3'000, 4)};  // 20 is node 1's
  const std::vector<Single> one{at(1'500, 17), at(2'500, 5)};                 // 5 is node 0's
  m.push(0, zero);
  m.push(1, one);
  m.end(0);
  m.end(1);
  std::vector<Single> out;
  m.drain(out);
  EXPECT_EQ(m.node(0).foreign_singles, 1U);
  EXPECT_EQ(m.node(1).foreign_singles, 1U);
  EXPECT_EQ(m.node(0).singles, 2U);
  ASSERT_EQ(out.size(), 3U);
  EXPECT_EQ(out[0], at(1'000, 3));
  EXPECT_EQ(out[1], at(1'500, 17));
  EXPECT_EQ(out[2], at(3'000, 4));
}

// [snippet:loss-oracle]
// CR-0047: for any division of the blocks, any offsets and a node lost at any time, the merged
// run equals the single-node oracle up to complete_until = t_last - (window + delay), and after
// it no coincidence involves the lost node's blocks after its last delivered time.
TEST(NodeMerge, UpToCompleteUntilARunThatLostANodeEqualsTheOracle) {
  // REQ: SRS-MRG-009
  std::mt19937_64 rng{4242};
  const SorterConfig sorter{};
  int cases = 0;
  while (cases < 40) {
    auto layout = random_layout(rng);
    if (layout.nodes() < 2) {
      continue;
    }
    ++cases;
    const std::uint64_t seed = rng();
    const std::size_t lost = rng() % layout.nodes();
    const Picoseconds stop{
        static_cast<std::int64_t>(200'000'000 + rng() % 400'000'000)};  // 0.2 to 0.6 ms
    SCOPED_TRACE("case " + std::to_string(cases) + ", seed " + std::to_string(seed) + ", " +
                 std::to_string(layout.nodes()) + " nodes, node " + std::to_string(lost) +
                 " stops at " + std::to_string(stop.count()) + " ps");
    const auto layout_copy = layout;
    sim::MultiNodeSource src{
        {.rate_hz = 20e6, .seed = seed},
        std::move(layout),
        {.loss_timeout = std::chrono::microseconds{50}, .stop = sim::NodeStop{lost, stop}}};
    std::vector<Single> out(30'000);  // about 1.5 ms of the run
    for (std::size_t i = 0; i < out.size(); i += 1'000) {
      src.generate(std::span{out}.subspan(i, 1'000));
    }
    ASSERT_EQ(src.merge().node(lost).state, NodeState::lost);
    const Picoseconds t_last = src.merge().node(lost).last;
    EXPECT_LE(t_last, stop);
    const Picoseconds complete_until = t_last - (sorter.window + sorter.delay);
    const auto all = singles(60'000, seed, 20e6);  // the oracle: every single, as one stream
    auto upto = [&](std::vector<Coincidence> v) {
      std::erase_if(v, [&](const Coincidence& c) { return c.first.time > complete_until; });
      return v;
    };
    const auto mine = coincidences(out);
    const auto want = upto(coincidences(all));
    ASSERT_FALSE(want.empty());
    EXPECT_EQ(upto(mine), want);
    for (const Coincidence& c : mine) {
      for (const Single& s : {c.first, c.second}) {
        ASSERT_FALSE(layout_copy.node_of(s.crystal) == lost && s.time > t_last)
            << "a single of the lost node after its last delivered time";
      }
    }
    EXPECT_EQ(src.merge().stats().late, 0U);
  }
}
// [/snippet:loss-oracle]
