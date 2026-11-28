#include <gtest/gtest.h>

#include <cstddef>
#include <string>
#include <vector>

#include "event_bus.hpp"

using ex::EventBus;

TEST(EventBus, DeliversToEverySubscriberInOrder) {
  EventBus bus;
  std::vector<std::string> got;
  bus.subscribe([&](const std::string& e) { got.push_back("a:" + e); });
  bus.subscribe([&](const std::string& e) { got.push_back("b:" + e); });
  bus.publish("running");
  EXPECT_EQ(got, (std::vector<std::string>{"a:running", "b:running"}));
}

TEST(EventBus, ASubscriberMayUnsubscribeItselfFromItsCallback) {
  EventBus bus;
  int calls = 0;
  std::size_t id = 0;
  id = bus.subscribe([&](const std::string&) {  // a client that wants one event only
    ++calls;
    bus.unsubscribe(id);
  });
  bus.publish("running");
  bus.publish("stopping");
  EXPECT_EQ(calls, 1);
  EXPECT_EQ(bus.size(), 0U);
}

TEST(EventBus, ACallbackMaySubscribeAnother) {
  EventBus bus;
  std::vector<std::string> got;
  bus.subscribe([&](const std::string& e) {
    got.push_back("first:" + e);
    if (e == "running") bus.subscribe([&](const std::string& f) { got.push_back("late:" + f); });
  });
  bus.publish("running");
  bus.publish("stopping");
  EXPECT_EQ(got, (std::vector<std::string>{"first:running", "first:stopping", "late:stopping"}));
}

TEST(EventBus, ACallbackMayPublishAFollowUpEvent) {
  EventBus bus;
  std::vector<std::string> got;
  bus.subscribe([&](const std::string& e) {
    got.push_back(e);
    if (e == "fault") bus.publish("stopping");  // the service reacts to a fault
  });
  bus.publish("fault");
  EXPECT_EQ(got, (std::vector<std::string>{"fault", "stopping"}));
}

TEST(EventBus, AnUnsubscribedCallbackIsNotCalledLaterInTheSameEvent) {
  EventBus bus;
  std::vector<std::string> got;
  std::size_t second = 0;
  bus.subscribe([&](const std::string& e) {
    got.push_back("first:" + e);
    bus.unsubscribe(second);  // e.g. the first client closes the second's session
  });
  second = bus.subscribe([&](const std::string& e) { got.push_back("second:" + e); });
  bus.publish("running");
  EXPECT_EQ(got, (std::vector<std::string>{"first:running"}));
}
