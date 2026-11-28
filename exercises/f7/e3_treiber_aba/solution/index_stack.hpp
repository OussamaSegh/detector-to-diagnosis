// Exercise F7.3, solution: a lock-free stack of node indices (a Treiber stack), without ABA.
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
class IndexStack {
 public:
  explicit IndexStack(std::size_t capacity)
      : next_{std::make_unique<std::atomic<std::uint32_t>[]>(capacity)} {}

  // For tests only, and not thread-safe: called once, by the next pop, after it has read the
  // head and its successor and before its compare-and-swap.
  std::function<void()> before_cas;

  // [snippet:tagged]
  // The head is a node index and a tag in one 64-bit word. Every successful change of the head
  // increments the tag, so a compare-and-swap that read the head before someone else popped and
  // pushed the same node fails: the index is the same, the tag is not.
  void push(std::uint32_t node) {
    std::uint64_t head = head_.load(std::memory_order_relaxed);
    do {
      next_[node].store(index(head), std::memory_order_relaxed);
    } while (!head_.compare_exchange_weak(head, make(node, tag(head) + 1),
                                          std::memory_order_release, std::memory_order_relaxed));
  }

  std::optional<std::uint32_t> pop() {
    std::uint64_t head = head_.load(std::memory_order_acquire);
    for (;;) {
      if (index(head) == kNil) return std::nullopt;
      const std::uint32_t next = next_[index(head)].load(std::memory_order_relaxed);
      if (before_cas) std::exchange(before_cas, nullptr)();
      if (head_.compare_exchange_weak(head, make(next, tag(head) + 1), std::memory_order_acquire,
                                      std::memory_order_acquire))
        return index(head);
    }
  }
  // [/snippet:tagged]

  static_assert(std::atomic<std::uint64_t>::is_always_lock_free);

 private:
  static std::uint32_t index(std::uint64_t w) { return static_cast<std::uint32_t>(w); }
  static std::uint32_t tag(std::uint64_t w) { return static_cast<std::uint32_t>(w >> 32); }
  static std::uint64_t make(std::uint32_t i, std::uint32_t t) {
    return (std::uint64_t{t} << 32) | i;
  }

  std::unique_ptr<std::atomic<std::uint32_t>[]> next_;
  std::atomic<std::uint64_t> head_{make(kNil, 0)};
};

}  // namespace ex
