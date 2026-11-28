// Exercise F6.4, solution: an observer that never calls back under its own lock.
#pragma once

#include <cstddef>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "checked_mutex.hpp"

namespace ex {

// Pushes the acquisition's events (state changes, faults) to the clients that subscribed.
class EventBus {
 public:
  using Callback = std::function<void(const std::string& event)>;

  // Returns an id that unsubscribe() takes.
  std::size_t subscribe(Callback cb) {
    const std::lock_guard lock{mu_};
    subscribers_.emplace_back(next_id_, std::make_shared<const Callback>(std::move(cb)));
    return next_id_++;
  }

  void unsubscribe(std::size_t id) {
    const std::lock_guard lock{mu_};
    std::erase_if(subscribers_, [id](const auto& s) { return s.first == id; });
  }

  // [snippet:fixed]
  // Calls every subscriber with the event, in the order they subscribed. The list is copied
  // under the lock and the callbacks run without it, so a callback may subscribe, unsubscribe
  // or publish, and a slow one does not block the others' subscriptions.
  void publish(const std::string& event) {
    std::vector<std::pair<std::size_t, std::shared_ptr<const Callback>>> snapshot;
    {
      const std::lock_guard lock{mu_};
      snapshot = subscribers_;  // copies shared pointers, not the callbacks
    }
    for (const auto& [id, cb] : snapshot) {
      if (still_subscribed(id)) (*cb)(event);  // not one that an earlier callback removed
    }
  }
  // [/snippet:fixed]

  [[nodiscard]] std::size_t size() const {
    const std::lock_guard lock{mu_};
    return subscribers_.size();
  }

 private:
  bool still_subscribed(std::size_t id) const {
    const std::lock_guard lock{mu_};
    for (const auto& s : subscribers_) {
      if (s.first == id) return true;
    }
    return false;
  }

  mutable CheckedMutex mu_;
  std::size_t next_id_ = 1;
  std::vector<std::pair<std::size_t, std::shared_ptr<const Callback>>> subscribers_;
};

}  // namespace ex
