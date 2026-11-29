// SPDX-License-Identifier: MIT
// The event bus of control API 4.0 (CR-0044, ADR 0047): one order for the whole server, a
// bounded queue per subscription, never a wait for a reader.
#include <gtest/gtest.h>

#include <atomic>
#include <thread>
#include <vector>

#include <nlohmann/json.hpp>

#include "minidaq/control/events.hpp"

using namespace minidaq::control;
using nlohmann::json;

TEST(EventBus, NumbersEveryEventAndGivesEachSubscriptionItsKinds) {
  // REQ: SRS-CTL-024
  EventBus bus;
  bus.publish(EventKind::audit, json{{"n", 0}});
  int wakes = 0;
  auto states = bus.subscribe({EventKind::state}, [&] { ++wakes; });
  auto all = bus.subscribe({EventKind::state, EventKind::audit}, {});
  EXPECT_EQ(states.seq, 1U) << "the last event published before the subscription";
  for (int i = 1; i <= 4; ++i) {
    bus.publish(i % 2 == 0 ? EventKind::state : EventKind::audit, json{{"n", i}});
  }
  const auto s = states.subscription->take();
  ASSERT_EQ(s.size(), 2U);
  EXPECT_EQ(s[0].seq, 3U);
  EXPECT_EQ(s[1].seq, 5U) << "a gap only for the kinds it did not ask for";
  EXPECT_EQ(s[1].kind, "state");
  EXPECT_EQ(s[1].body["n"], 4);
  EXPECT_FALSE(s[0].time_utc.empty());
  EXPECT_EQ(wakes, 2) << "woken once per event of its kinds";
  const auto a = all.subscription->take();
  ASSERT_EQ(a.size(), 4U);
  for (std::size_t i = 0; i < a.size(); ++i) {
    EXPECT_EQ(a[i].seq, 2U + i) << "every kind: one more each time";
  }
  EXPECT_TRUE(states.subscription->take().empty()) << "taken once";
}

TEST(EventBus, AFullQueueBecomesOneEventsLostAndPublishingNeverWaits) {
  // REQ: SRS-CTL-026
  EventBus bus;
  auto slow = bus.subscribe({EventKind::audit}, {});
  auto fast = bus.subscribe({EventKind::audit}, {});
  const std::size_t n = subscription_capacity * 3 + 10;
  std::vector<std::uint64_t> fast_seen;
  for (std::size_t i = 0; i < n; ++i) {
    bus.publish(EventKind::audit, json{{"i", i}});
    if (i % 100 == 0) {
      for (const auto& e : fast.subscription->take()) {
        fast_seen.push_back(e.seq);
      }
    }
  }
  for (const auto& e : fast.subscription->take()) {
    fast_seen.push_back(e.seq);
  }
  EXPECT_EQ(fast_seen.size(), n) << "a reader that keeps up loses nothing";
  const auto got = slow.subscription->take();
  ASSERT_FALSE(got.empty());
  EXPECT_EQ(got.front().kind, "events_lost");
  const std::uint64_t lost = got.front().body["count"].get<std::uint64_t>();
  EXPECT_EQ(lost + (got.size() - 1), n) << "every event either arrived or was counted as lost";
  EXPECT_EQ(got.front().body["last_seq"].get<std::uint64_t>() + 1, got[1].seq)
      << "what arrives continues right after what was lost";
  EXPECT_LE(got.size() - 1, subscription_capacity);
  EXPECT_EQ(slow.subscription->lost(), lost);
  EXPECT_TRUE(slow.subscription->take().empty()) << "the loss is reported once";
}

TEST(EventBus, ADroppedSubscriptionIsForgottenAndPublishersRaceSafely) {
  // REQ: SRS-CTL-024
  EventBus bus;
  {
    auto gone = bus.subscribe({EventKind::state}, {});
    EXPECT_EQ(bus.subscriptions(), 1U);
  }
  bus.publish(EventKind::state, json::object());
  EXPECT_EQ(bus.subscriptions(), 0U);
  // Several publishers and a subscriber that comes in the middle: its events are exactly those
  // after its sequence number (run under ThreadSanitizer by the tsan preset).
  std::atomic<bool> go{false};
  std::vector<std::jthread> publishers;
  for (int t = 0; t < 4; ++t) {
    // threads: joined (by the jthreads' destructors, at the end of the test)
    publishers.emplace_back([&] {
      while (!go.load()) {
      }
      for (int i = 0; i < 2'000; ++i) {
        bus.publish(EventKind::node, json::object());
      }
    });
  }
  go = true;
  auto sub = bus.subscribe({EventKind::node}, {});
  std::uint64_t accounted = 0;  // events received, and events counted as lost
  std::uint64_t last = sub.seq;
  for (;;) {
    for (const auto& e : sub.subscription->take()) {
      if (e.kind == "events_lost") {
        accounted += e.body["count"].get<std::uint64_t>();
        ASSERT_GT(e.body["last_seq"].get<std::uint64_t>(), last);
        last = e.body["last_seq"].get<std::uint64_t>();
        continue;
      }
      ASSERT_EQ(e.seq, last + 1) << "none missing unless counted, none twice, in order";
      last = e.seq;
      ++accounted;
    }
    if (bus.seq() == 1U + 8'000U && accounted == 1U + 8'000U - sub.seq) {
      break;
    }
    std::this_thread::yield();
  }
  EXPECT_EQ(last, bus.seq());
}
