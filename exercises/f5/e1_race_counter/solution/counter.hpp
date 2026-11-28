// Exercise F5.1, solution: a hit counter shared by threads, fixed two ways.
#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>
#include <thread>

namespace ex {

// [snippet:locked]
// Fixed with a mutex: the read, the pause and the write are one critical section.
class LockedCounter {
 public:
  void add() {
    const std::lock_guard lock{mu_};
    const std::int64_t v = value_;
    std::this_thread::yield();  // the pause is still here; no other thread can enter now
    value_ = v + 1;
  }
  [[nodiscard]] std::int64_t value() const {
    const std::lock_guard lock{mu_};
    return value_;
  }

 private:
  mutable std::mutex mu_;
  std::int64_t value_ = 0;
};
// [/snippet:locked]

// [snippet:atomic]
// Fixed with an atomic: the read-modify-write is one indivisible operation.
class AtomicCounter {
 public:
  void add() { value_.fetch_add(1, std::memory_order_relaxed); }
  [[nodiscard]] std::int64_t value() const { return value_.load(std::memory_order_relaxed); }

 private:
  std::atomic<std::int64_t> value_{0};
};
// [/snippet:atomic]

}  // namespace ex
