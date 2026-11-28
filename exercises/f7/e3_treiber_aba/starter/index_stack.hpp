// Exercise F7.3, starter: a lock-free stack of node indices (a Treiber stack).
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <utility>

namespace ex {

inline constexpr std::uint32_t kNil = 0xFFFF'FFFF;

// The free list of a pool of `capacity` nodes: push gives a node back, pop takes one. Nodes are
// indices, so the stack never allocates and a node can be pushed again as soon as it is popped.
//
// TODO: pop has the ABA problem. Between reading the head and the compare-and-swap, other
// threads can pop the head, pop its successor and push the head again; the compare-and-swap then
// succeeds and installs a successor that is no longer on the stack.
class IndexStack {
 public:
  explicit IndexStack(std::size_t capacity)
      : next_{std::make_unique<std::atomic<std::uint32_t>[]>(capacity)} {}

  // For tests only, and not thread-safe: called once, by the next pop, after it has read the
  // head and its successor and before its compare-and-swap.
  std::function<void()> before_cas;

  // [snippet:aba]
  void push(std::uint32_t node) {
    std::uint32_t head = head_.load(std::memory_order_relaxed);
    do {
      next_[node].store(head, std::memory_order_relaxed);
    } while (!head_.compare_exchange_weak(head, node, std::memory_order_release,
                                          std::memory_order_relaxed));
  }

  std::optional<std::uint32_t> pop() {
    std::uint32_t head = head_.load(std::memory_order_acquire);
    for (;;) {
      if (head == kNil) return std::nullopt;
      const std::uint32_t next = next_[head].load(std::memory_order_relaxed);
      if (before_cas) std::exchange(before_cas, nullptr)();
      if (head_.compare_exchange_weak(head, next, std::memory_order_acquire,
                                      std::memory_order_acquire))
        return head;
    }
  }
  // [/snippet:aba]

 private:
  std::unique_ptr<std::atomic<std::uint32_t>[]> next_;
  std::atomic<std::uint32_t> head_{kNil};
};

}  // namespace ex
