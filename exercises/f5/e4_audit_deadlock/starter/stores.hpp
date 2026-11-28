// Exercise F5.4: the change as it was recorded (see CHANGE.md). Review it, then fix it.
#pragma once

#include <cstddef>
#include <mutex>
#include <string>

#include "checked_mutex.hpp"

namespace ex {

// The coincidences of one detector ring waiting to be written, as a count.
class Store {
 public:
  Store(std::string name, std::size_t events) : name_{std::move(name)}, events_{events} {}
  [[nodiscard]] std::size_t events() const {
    const std::lock_guard lock{mu_};
    return events_;
  }

 private:
  friend std::size_t move_events(Store& from, Store& to, std::size_t n);
  std::string name_;
  mutable CheckedMutex mu_;
  std::size_t events_;
};

// [snippet:change]
// Moves up to `n` events from `from` to `to`, so that two writer threads stay balanced.
// Returns how many were moved. Any thread may call it, for any two stores.
inline std::size_t move_events(Store& from, Store& to, std::size_t n) {
  const std::lock_guard a{from.mu_};
  const std::lock_guard b{to.mu_};
  const std::size_t k = n < from.events_ ? n : from.events_;
  from.events_ -= k;
  to.events_ += k;
  return k;
}
// [/snippet:change]

}  // namespace ex
