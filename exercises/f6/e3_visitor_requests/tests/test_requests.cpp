#include <gtest/gtest.h>

#include <string>
#include <variant>

#include "requests.hpp"

using ex::Acquisition;
using ex::handle;

TEST(Requests, AStartAndAStop) {
  Acquisition a;
  EXPECT_EQ(handle(ex::StartRun{"run-7"}, a), "started run-7");
  EXPECT_EQ(handle(ex::GetStatus{}, a), "running run-7");
  EXPECT_EQ(handle(ex::StartRun{"run-8"}, a), "refused: a run is in progress");
  EXPECT_EQ(handle(ex::StopRun{}, a), "stopped run-7");
  EXPECT_EQ(handle(ex::GetStatus{}, a), "idle");
}

TEST(Requests, AThresholdIsSetOnlyBetweenRuns) {
  Acquisition a;
  EXPECT_EQ(handle(ex::SetThreshold{2, 400.0}, a), "threshold set");
  EXPECT_DOUBLE_EQ(a.thresholds_kev[2], 400.0);
  EXPECT_EQ(handle(ex::SetThreshold{9, 400.0}, a), "refused: no channel 9");
  handle(ex::StartRun{"run-9"}, a);
  EXPECT_EQ(handle(ex::SetThreshold{1, 300.0}, a), "refused: a run is in progress");
  EXPECT_DOUBLE_EQ(a.thresholds_kev[1], 350.0);
}

TEST(Requests, EveryRequestIsDescribedForTheAuditTrail) {
  EXPECT_EQ(ex::describe(ex::StartRun{"run-7"}), "start run-7");
  EXPECT_EQ(ex::describe(ex::StopRun{}), "stop");
  EXPECT_EQ(ex::describe(ex::GetStatus{}), "status");
  EXPECT_EQ(ex::describe(ex::SetThreshold{3, 500.0}), "threshold 3");
}

TEST(Requests, EveryAlternativeIsAType) {
  // Four request types, and the variant holds exactly one of them at a time.
  EXPECT_EQ(std::variant_size_v<ex::Request>, 4U);
  const ex::Request r = ex::StopRun{};
  EXPECT_EQ(r.index(), 1U);
}
