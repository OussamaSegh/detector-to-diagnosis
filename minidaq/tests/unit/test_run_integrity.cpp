// SPDX-License-Identifier: MIT
#include <gtest/gtest.h>

#include <nlohmann/json.hpp>

#include "minidaq/control/run_integrity.hpp"

using namespace minidaq::control;
using nlohmann::json;

namespace {

// A status as AcquisitionService::status() reports it after a clean run.
json clean_status() {
  return json::parse(R"({
    "state": "configured", "fault": null,
    "detector_counters": {"packets_received": 10, "packets_lost": 0, "packets_stale": 3,
                          "sequence_resyncs": 0, "socket_drops": 0, "rejected_bad_magic": 0, "rejected_too_short": 0},
    "sink_counters": {"coincidences": 5, "invalid": 0, "time_resets": 0, "energies_clamped": 0,
                      "blocks_dropped": 0},
    "stages": [{"name": "source", "dropped": 0, "filtered": 0}, {"name": "decode", "dropped": 0, "filtered": 0},
               {"name": "sort", "dropped": 0, "filtered": 4}],
    "late_singles": 0,
    "sorter_counters": {"singles_in": 20, "energy_rejected": 4, "out_of_order": 0}
  })");
}

}  // namespace

TEST(RunIntegrity, ACleanRunIsComplete) {
  // REQ: SRS-CTL-030
  const json v = assess_integrity(clean_status());
  EXPECT_EQ(v["complete"], true);
  EXPECT_TRUE(v["losses"].empty());
}

TEST(RunIntegrity, EveryLossCounterMakesTheRunIncomplete) {
  // REQ: SRS-CTL-030, SRS-RDO-015
  for (const char* ptr :
       {"/detector_counters/packets_lost", "/detector_counters/sequence_resyncs",
        "/detector_counters/socket_drops", "/detector_counters/rejected_bad_magic",
        "/stages/0/dropped", "/stages/1/dropped", "/stages/1/filtered", "/stages/2/dropped",
        "/late_singles", "/sorter_counters/out_of_order", "/sink_counters/invalid",
        "/sink_counters/energies_clamped", "/sink_counters/blocks_dropped"}) {
    json s = clean_status();
    s[json::json_pointer{ptr}] = 2U;
    const json v = assess_integrity(s);
    EXPECT_EQ(v["complete"], false) << ptr;
    ASSERT_EQ(v["losses"].size(), 1U) << ptr;
    EXPECT_EQ(v["losses"][0]["counter"], ptr);
    EXPECT_EQ(v["losses"][0]["count"], 2);
  }
}

TEST(RunIntegrity, CountersThatAreNotLossesDoNotCount) {
  // REQ: SRS-CTL-030
  // Stale packets are duplicates, or packets already counted as lost; energy
  // rejection is selection and time resets are ordering, not loss. The sort
  // stage filters by energy and order, which the sorter's own counters split.
  json s = clean_status();
  s["stages"][2]["filtered"] = 100U;
  s["detector_counters"]["packets_stale"] = 100U;
  s["sorter_counters"]["energy_rejected"] = 100U;
  s["sink_counters"]["time_resets"] = 100U;
  EXPECT_EQ(assess_integrity(s)["complete"], true);
}

TEST(RunIntegrity, AFaultMakesTheRunIncompleteWithoutALossCounter) {
  // REQ: SRS-CTL-030
  json s = clean_status();
  s["fault"] = "sink: write: No space left on device";
  const json v = assess_integrity(s);
  EXPECT_EQ(v["complete"], false);
  EXPECT_TRUE(v["losses"].empty());
}

TEST(RunIntegrity, ALossCounterOfAnotherTypeCountsAsALoss) {
  // REQ: SRS-CTL-030
  json s = clean_status();
  s["late_singles"] = "unknown";
  EXPECT_EQ(assess_integrity(s)["complete"], false);
  s["late_singles"] = -1;
  EXPECT_EQ(assess_integrity(s)["complete"], false);
}

TEST(RunIntegrity, MissingPortsCountAsNoLoss) {
  // REQ: SRS-CTL-030
  EXPECT_EQ(assess_integrity(json::parse(R"({"state": "idle", "fault": null})"))["complete"], true);
}

TEST(RunIntegrity, TheBoardsLossesCount) {
  // REQ: SRS-HW-015
  json s = clean_status();
  s["hardware"] = {{"drain_timeouts", 0U},
                   {"boards", json::array({{{"fifo_overflows", 0U}}, {{"fifo_overflows", 0U}}})}};
  EXPECT_EQ(assess_integrity(s)["complete"], true) << "boards without losses";
  s["hardware"]["boards"][1]["fifo_overflows"] = 3U;
  json v = assess_integrity(s);
  EXPECT_EQ(v["complete"], false);
  ASSERT_EQ(v["losses"].size(), 1U);
  EXPECT_EQ(v["losses"][0]["counter"], "/hardware/boards/1/fifo_overflows");
  s["hardware"]["boards"][1]["fifo_overflows"] = 0U;
  s["hardware"]["drain_timeouts"] = 1U;
  v = assess_integrity(s);
  ASSERT_EQ(v["losses"].size(), 1U);
  EXPECT_EQ(v["losses"][0]["counter"], "/hardware/drain_timeouts");
  s["hardware"] = nullptr;
  EXPECT_EQ(assess_integrity(s)["complete"], true) << "no hardware port";
}

TEST(RunIntegrity, DatagramsTheBoardsSentButTheLinkNeverSawAreALoss) {
  // REQ: SRS-HW-017
  // Register map 1.2: 100 datagrams sent, 97 delivered and 1 found missing in the sequence: the
  // last 2 were lost after the last one that arrived, which no sequence gap shows.
  json s = clean_status();
  s["detector_counters"]["packets_delivered"] = 97U;
  s["detector_counters"]["packets_lost"] = 1U;
  s["hardware"] = {{"drain_timeouts", 0U},
                   {"boards", json::array({{{"fifo_overflows", 0U}, {"datagrams_sent", 60U}},
                                           {{"fifo_overflows", 0U}, {"datagrams_sent", 40U}}})}};
  json v = assess_integrity(s);
  EXPECT_EQ(v["complete"], false);
  bool found = false;
  for (const auto& l : v["losses"]) {
    if (l["counter"] == "/hardware/datagrams_unaccounted") {
      found = true;
      EXPECT_EQ(l["count"], 2U);
    }
  }
  EXPECT_TRUE(found);
  s["detector_counters"]["packets_lost"] = 0U;
  s["detector_counters"]["packets_delivered"] = 100U;
  EXPECT_EQ(assess_integrity(s)["complete"], true) << "every datagram accounted for";
  s["detector_counters"]["packets_delivered"] = 98U;
  s["hardware"]["boards"][1]["datagrams_sent"] = nullptr;  // a board with map 1.1
  EXPECT_EQ(assess_integrity(s)["complete"], true) << "nothing to compare with an older board";
  s["hardware"]["boards"][1]["datagrams_sent"] = 40U;
  s["detector_counters"].erase("packets_delivered");  // a simulated detector: no link
  EXPECT_EQ(assess_integrity(s)["complete"], true);
}

TEST(RunIntegrity, IntervalsWithABlockClockAtAlarmMakeTheRunIncomplete) {
  // REQ: SRS-TIM-004
  json s = clean_status();
  s["timing"] = {{"alarm_intervals", 0U}, {"level", "normal"}};
  EXPECT_EQ(assess_integrity(s)["complete"], true);
  s["timing"]["alarm_intervals"] = 3U;
  const json v = assess_integrity(s);
  EXPECT_EQ(v["complete"], false);
  ASSERT_EQ(v["losses"].size(), 1U);
  EXPECT_EQ(v["losses"][0]["counter"], "/timing/alarm_intervals");
  EXPECT_EQ(v["losses"][0]["count"], 3U);
  s["timing"] = nullptr;
  EXPECT_EQ(assess_integrity(s)["complete"], true) << "not configured: nothing to count";
}

TEST(RunIntegrity, ABoardClockThatLostLockMakesTheRunIncomplete) {
  // REQ: SRS-TIM-006
  json s = clean_status();
  s["hardware"] = {{"drain_timeouts", 0U},
                   {"boards", json::array({{{"fifo_overflows", 0U}, {"clock_lock_losses", 0U}},
                                           {{"fifo_overflows", 0U}, {"clock_lock_losses", 0U}}})}};
  EXPECT_EQ(assess_integrity(s)["complete"], true);
  s["hardware"]["boards"][0]["clock_lock_losses"] = 2U;
  const json v = assess_integrity(s);
  EXPECT_EQ(v["complete"], false);
  ASSERT_EQ(v["losses"].size(), 1U);
  EXPECT_EQ(v["losses"][0]["counter"], "/hardware/boards/0/clock_lock_losses");
  EXPECT_EQ(v["losses"][0]["count"], 2U);
  s["hardware"]["boards"][0]["clock_lock_losses"] = nullptr;  // a board with map 1.2
  EXPECT_EQ(assess_integrity(s)["complete"], true);
}

TEST(RunIntegrity, ALostNodeAndForeignSinglesMakeTheRunIncompleteAndTheVerdictNamesTheNode) {
  // REQ: SRS-CTL-030, SRS-MRG-010
  // CR-0047: status.nodes as the service reports it for a topology of two nodes.
  json s = clean_status();
  s["nodes"] = json::parse(R"([
    {"name": "east", "state": "delivering", "singles": 100, "foreign_singles": 0},
    {"name": "west", "state": "delivering", "singles": 90, "foreign_singles": 0}])");
  EXPECT_EQ(assess_integrity(s)["complete"], true);
  EXPECT_FALSE(assess_integrity(s).contains("lost_nodes"));

  s["nodes"][1]["state"] = "lost";
  s["nodes"][1]["t_last_ps"] = 5'000'000;
  s["nodes"][1]["complete_until_ps"] = 4'990'000;
  json v = assess_integrity(s);
  EXPECT_EQ(v["complete"], false);
  ASSERT_EQ(v["losses"].size(), 1U);
  EXPECT_EQ(v["losses"][0]["counter"], "/nodes/1/lost");
  ASSERT_EQ(v["lost_nodes"].size(), 1U);
  EXPECT_EQ(v["lost_nodes"][0]["name"], "west");
  EXPECT_EQ(v["lost_nodes"][0]["t_last_ps"], 5'000'000);
  EXPECT_EQ(v["lost_nodes"][0]["complete_until_ps"], 4'990'000);

  s["nodes"][1]["state"] = "ended";
  s["nodes"][0]["foreign_singles"] = 3U;
  v = assess_integrity(s);
  EXPECT_EQ(v["complete"], false) << "a single its node does not read was dropped";
  ASSERT_EQ(v["losses"].size(), 1U);
  EXPECT_EQ(v["losses"][0]["counter"], "/nodes/0/foreign_singles");
  EXPECT_EQ(v["losses"][0]["count"], 3U);
}
