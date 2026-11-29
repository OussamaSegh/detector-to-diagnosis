// SPDX-License-Identifier: MIT
// MiniDAQ - the event bus of control API 4.0 (CR-0044, ADR 0047, Chapter 43).
//
// The service publishes what happens (a change of state, a fault, a run's integrity verdict, a
// readout node's state, an entry of the audit trail) and every subscription that asked for that
// kind gets it, in one order for the whole server:
//
//  - Each published event gets the next sequence number, one more than the last, whatever its
//    kind; a subscriber of some kinds sees gaps in the numbers only for kinds it did not ask for.
//  - A subscription holds at most subscription_capacity events. Publishing never waits for a
//    reader: when the queue is full it is emptied and the events are counted as lost, and the
//    reader's next take() starts with an events_lost entry that says how many and up to which
//    sequence number. It must then read the status to resynchronize.
//  - subscribe() returns the sequence number of the last event published before it, atomically
//    with the registration: every later event reaches the subscription, no earlier one does.
//
// Lock order (ADR 0047): the service's mutex, then the state machine's, then the bus's mutex,
// which is a leaf. Nothing is called under it; a subscription's wake runs after it is released,
// and only signals (the server's eventfd): it calls nothing in the service.
#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

namespace minidaq::control {

inline constexpr std::size_t subscription_capacity = 256;

enum class EventKind : std::uint8_t { state, fault, integrity, node, audit };
inline constexpr std::size_t event_kinds = 5;

[[nodiscard]] std::string_view to_string(EventKind k) noexcept;
[[nodiscard]] std::optional<EventKind> event_kind(std::string_view name) noexcept;

struct Event {
  std::uint64_t seq = 0;
  std::string kind;      // "state", ..., or "events_lost"
  std::string time_utc;  // when it was published
  nlohmann::json body;   // the kind's own members (an object)
};

class Subscription {
 public:
  // The events published since the last take(), in order. If some were lost, the first entry is
  // an "events_lost" event whose body holds "count" and "last_seq" (the last one lost).
  [[nodiscard]] std::vector<Event> take();
  [[nodiscard]] bool wants(EventKind k) const noexcept { return (kinds_ & bit(k)) != 0; }
  [[nodiscard]] std::uint64_t lost() const;  // in total, since subscribe()

 private:
  friend class EventBus;
  static constexpr unsigned bit(EventKind k) noexcept { return 1U << static_cast<unsigned>(k); }
  unsigned kinds_ = 0;
  std::function<void()> wake_;
  mutable std::mutex mu_;  // under the bus's mutex, or alone; a leaf too
  std::deque<Event> queue_;
  std::uint64_t pending_lost_ = 0;  // since the last take()
  std::uint64_t last_lost_seq_ = 0;
  std::uint64_t lost_total_ = 0;
};

class EventBus {
 public:
  struct Subscribed {
    std::shared_ptr<Subscription> subscription;
    std::uint64_t seq = 0;  // the last event published before it
  };
  // `wake` is called, without any lock of the bus held, after an event was queued.
  [[nodiscard]] Subscribed subscribe(const std::vector<EventKind>& kinds,
                                     std::function<void()> wake);
  // Gives the event the next sequence number and queues it for every subscription of its kind.
  // Returns the number. A subscription whose owner has dropped it is forgotten here.
  std::uint64_t publish(EventKind kind, nlohmann::json body);
  [[nodiscard]] std::uint64_t seq() const;
  [[nodiscard]] std::size_t subscriptions() const;

 private:
  mutable std::mutex mu_;
  std::uint64_t seq_ = 0;
  std::vector<std::weak_ptr<Subscription>> subs_;
};

}  // namespace minidaq::control
