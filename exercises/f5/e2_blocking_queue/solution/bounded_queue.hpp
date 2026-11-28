// Exercise F5.2, solution: a bounded blocking queue, written from a mutex and two condition
// variables.
#pragma once

#include <condition_variable>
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

  // [snippet:queue]
  // Waits while the queue is full. Returns false, and drops `v`, once the queue is closed.
  bool push(T v) {
    std::unique_lock lock{mu_};
    not_full_.wait(lock, [&] { return closed_ || items_.size() < capacity_; });
    if (closed_) return false;
    items_.push_back(std::move(v));
    lock.unlock();  // notify outside the lock: the woken thread need not wait for it
    not_empty_.notify_one();
    return true;
  }

  // Waits while the queue is empty. Returns nothing once it is closed and empty.
  std::optional<T> pop() {
    std::unique_lock lock{mu_};
    // The predicate is checked again after every wake-up, including a spurious one.
    not_empty_.wait(lock, [&] { return closed_ || !items_.empty(); });
    if (items_.empty()) return std::nullopt;  // closed, and everything was taken
    T v = std::move(items_.front());
    items_.pop_front();
    lock.unlock();
    not_full_.notify_one();
    return v;
  }

  // No more pushes. Wakes every waiting thread; pop() still returns what is left.
  void close() {
    {
      const std::lock_guard lock{mu_};
      closed_ = true;
    }
    not_full_.notify_all();
    not_empty_.notify_all();
  }
  // [/snippet:queue]

  // Never waits: false if the queue is full or closed.
  bool try_push(T v) {
    {
      const std::lock_guard lock{mu_};
      if (closed_ || items_.size() >= capacity_) return false;
      items_.push_back(std::move(v));
    }
    not_empty_.notify_one();
    return true;
  }

  [[nodiscard]] std::size_t size() const {
    const std::lock_guard lock{mu_};
    return items_.size();
  }
  [[nodiscard]] std::size_t capacity() const { return capacity_; }

 private:
  const std::size_t capacity_;
  mutable std::mutex mu_;
  std::condition_variable not_full_;
  std::condition_variable not_empty_;
  std::deque<T> items_;
  bool closed_ = false;
};

}  // namespace ex
