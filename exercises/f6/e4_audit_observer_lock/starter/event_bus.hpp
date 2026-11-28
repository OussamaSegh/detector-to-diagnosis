// Exercise F6.4: the change as it was recorded (see CHANGE.md). Review it, then fix it.
#pragma once

#include <cstddef>
#include <functional>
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
    subscribers_.emplace_back(next_id_, std::move(cb));
    return next_id_++;
  }

  void unsubscribe(std::size_t id) {
    const std::lock_guard lock{mu_};
    std::erase_if(subscribers_, [id](const auto& s) { return s.first == id; });
  }

  // [snippet:change]
  // Calls every subscriber with the event, in the order they subscribed.
  void publish(const std::string& event) {
    const std::lock_guard lock{mu_};  // so that nobody subscribes or unsubscribes meanwhile
    for (const auto& [id, cb] : subscribers_) cb(event);
  }
  // [/snippet:change]

  [[nodiscard]] std::size_t size() const {
    const std::lock_guard lock{mu_};
    return subscribers_.size();
  }

 private:
  mutable CheckedMutex mu_;
  std::size_t next_id_ = 1;
  std::vector<std::pair<std::size_t, Callback>> subscribers_;
};

}  // namespace ex
