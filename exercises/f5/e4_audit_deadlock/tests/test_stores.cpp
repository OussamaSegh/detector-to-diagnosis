#include <gtest/gtest.h>

#include <cstddef>
#include <thread>
#include <vector>

#include "checked_mutex.hpp"
#include "stores.hpp"

using ex::CheckedMutex;
using ex::Store;

TEST(Stores, MovesWhatThereIs) {
  CheckedMutex::reset();
  Store a{"ring 1", 10};
  Store b{"ring 2", 0};
  EXPECT_EQ(ex::move_events(a, b, 4), 4U);
  EXPECT_EQ(ex::move_events(a, b, 100), 6U);
  EXPECT_EQ(a.events(), 0U);
  EXPECT_EQ(b.events(), 10U);
}

TEST(Stores, MovingToItselfChangesNothing) {
  Store a{"ring 1", 10};
  EXPECT_EQ(ex::move_events(a, a, 4), 0U);
  EXPECT_EQ(a.events(), 10U);
}

// One thread, both directions: nothing can hang, and the order of the locks is recorded.
TEST(Stores, BothDirectionsTakeTheLocksInOneOrder) {
  CheckedMutex::reset();
  Store a{"ring 1", 10};
  Store b{"ring 2", 10};
  ex::move_events(a, b, 1);
  ex::move_events(b, a, 1);
  EXPECT_EQ(CheckedMutex::inversions(), 0)
      << "a -> b takes a then b, b -> a takes b then a: two threads can deadlock";
}

// Only once the order is known to be safe: two threads balancing in opposite directions.
TEST(Stores, TwoThreadsInOppositeDirectionsKeepEveryEvent) {
  CheckedMutex::reset();
  Store a{"ring 1", 1000};
  Store b{"ring 2", 1000};
  ex::move_events(a, b, 0);
  ex::move_events(b, a, 0);
  ASSERT_EQ(CheckedMutex::inversions(), 0) << "not run: these threads could deadlock";
  {
    std::jthread one{[&] {  // threads: joined
      for (int i = 0; i < 20'000; ++i) ex::move_events(a, b, 3);
    }};
    std::jthread two{[&] {  // threads: joined
      for (int i = 0; i < 20'000; ++i) ex::move_events(b, a, 3);
    }};
  }
  EXPECT_EQ(a.events() + b.events(), 2000U);
}
