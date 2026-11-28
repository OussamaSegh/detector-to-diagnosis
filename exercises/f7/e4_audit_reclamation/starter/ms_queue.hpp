// Exercise F7.4, starter: the recorded change, a lock-free queue (Michael and Scott, 1996).
#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <optional>
#include <utility>

#include "node_pool.hpp"

namespace ex {

// A multi-producer, multi-consumer queue of 64-bit values. head_ points at a dummy node; the
// first value is in head_->next. Nodes come from a NodePool.
class Queue {
 public:
  explicit Queue(NodePool& pool) : pool_{pool} {
    Node* dummy = pool_.make(0);
    head_.store(dummy);
    tail_.store(dummy);
  }

  ~Queue() {
    for (Node* n = head_.load(); n != nullptr;) {
      Node* next = n->next.load();
      pool_.free(n);
      n = next;
    }
  }

  // For tests only, and not thread-safe: called once, by the next pop, right after it has read
  // the head.
  std::function<void()> after_head_read;

  void push(std::int64_t v) {
    Node* n = pool_.make(v);
    for (;;) {
      Node* tail = tail_.load();
      Node* next = pool_.live(tail)->next.load();
      if (tail != tail_.load()) continue;
      if (next != nullptr) {  // the tail lags: help it on
        tail_.compare_exchange_weak(tail, next);
        continue;
      }
      if (tail->next.compare_exchange_weak(next, n)) {
        tail_.compare_exchange_strong(tail, n);
        return;
      }
    }
  }

  // [snippet:change]
  std::optional<std::int64_t> pop() {
    for (;;) {
      Node* head = head_.load();
      if (after_head_read) std::exchange(after_head_read, nullptr)();
      Node* tail = tail_.load();
      Node* next = pool_.live(head)->next.load();
      if (head != head_.load()) continue;
      if (next == nullptr) return std::nullopt;
      if (head == tail) {
        tail_.compare_exchange_weak(tail, next);
        continue;
      }
      const std::int64_t v = pool_.live(next)->value;
      if (head_.compare_exchange_weak(head, next)) {
        pool_.free(head);  // unlinked: nobody can reach it any more
        return v;
      }
    }
  }
  // [/snippet:change]

 private:
  NodePool& pool_;
  std::atomic<Node*> head_{nullptr};
  std::atomic<Node*> tail_{nullptr};
};

}  // namespace ex
