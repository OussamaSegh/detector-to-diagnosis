// Exercise F5.2, starter: a queue between two threads. It neither waits nor has a bound.
//
// TODO: add two condition variables. push() waits while the queue is full, pop() waits while it
// is empty, close() wakes everybody (see README.md).
#pragma once

#include <cstddef>
#include <deque>
#include <mutex>
#include <optional>
#include <utility>

namespace ex {

template <class T>
class BoundedQueue {
 public:
  explicit BoundedQueue(std::size_t capacity) : capacity_{capacity == 0 ? 1 : capacity} {}

  // Waits while the queue is full. Returns false, and drops `v`, once the queue is closed.
  bool push(T v) {
    const std::lock_guard lock{mu_};
    if (closed_) return false;
    items_.push_back(std::move(v));  // TODO: the capacity is never checked
    return true;
  }

  // Waits while the queue is empty. Returns nothing once it is closed and empty.
  std::optional<T> pop() {
    const std::lock_guard lock{mu_};
    if (items_.empty()) return std::nullopt;  // TODO: wait instead
    T v = std::move(items_.front());
    items_.pop_front();
    return v;
  }

  // No more pushes. Wakes every waiting thread; pop() still returns what is left.
  void close() {
    const std::lock_guard lock{mu_};
    closed_ = true;
  }

  // Never waits: false if the queue is full or closed.
  bool try_push(T v) { return push(std::move(v)); }

  [[nodiscard]] std::size_t size() const {
    const std::lock_guard lock{mu_};
    return items_.size();
  }
  [[nodiscard]] std::size_t capacity() const { return capacity_; }

 private:
  const std::size_t capacity_;
  mutable std::mutex mu_;
  std::deque<T> items_;
  bool closed_ = false;
};

}  // namespace ex
