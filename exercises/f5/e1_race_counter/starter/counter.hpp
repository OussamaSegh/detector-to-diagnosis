// Exercise F5.1, starter: a hit counter shared by threads. It loses increments.
//
// TODO: run the tests under the tsan preset and read the report, then fix LockedCounter with a
// mutex and AtomicCounter with std::atomic (see README.md).
#pragma once

#include <cstdint>
#include <thread>

namespace ex {

// [snippet:race]
class LockedCounter {
 public:
  void add() {
    const std::int64_t v = value_;  // read
    std::this_thread::yield();      // another thread may run here (the decoder, the logger...)
    value_ = v + 1;                 // write: whatever the other thread wrote is lost
  }
  [[nodiscard]] std::int64_t value() const { return value_; }

 private:
  std::int64_t value_ = 0;
};
// [/snippet:race]

class AtomicCounter {
 public:
  void add() {
    const std::int64_t v = value_;
    std::this_thread::yield();
    value_ = v + 1;
  }
  [[nodiscard]] std::int64_t value() const { return value_; }

 private:
  std::int64_t value_ = 0;
};

}  // namespace ex
