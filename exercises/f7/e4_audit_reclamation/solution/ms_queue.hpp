// Exercise F7.4, solution: the lock-free queue, with hazard pointers for its memory.
#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

#include "node_pool.hpp"

namespace ex {

// [snippet:hazard]
// Hazard pointers. A thread that is about to read a node first publishes its address in a slot
// of its own; a node that has been unlinked is retired, not freed, and is freed only when no slot
// holds it.
class Hazards {
 public:
  static constexpr std::size_t kThreads = 16;  // concurrent operations at most

  // Two slots for one operation, given back when it ends.
  class Guard {
   public:
    explicit Guard(Hazards& h) : h_{h}, pair_{h.claim()} {}
    ~Guard() {
      clear();
      h_.owned_[pair_].store(false);
    }
    Guard(const Guard&) = delete;
    Guard& operator=(const Guard&) = delete;

    // Reads `src` and publishes what it read in slot `i`, until the two agree: after that the
    // node cannot be freed while the slot holds it.
    Node* protect(std::size_t i, const std::atomic<Node*>& src) {
      Node* p = src.load();
      for (;;) {
        h_.slots_[2 * pair_ + i].store(p);
        Node* again = src.load();
        if (again == p) return p;
        p = again;
      }
    }
    void set(std::size_t i, Node* p) { h_.slots_[2 * pair_ + i].store(p); }
    void clear() {
      set(0, nullptr);
      set(1, nullptr);
    }

   private:
    Hazards& h_;
    std::size_t pair_;
  };

  [[nodiscard]] bool held(const Node* n) const {
    for (const auto& s : slots_) {
      if (s.load() == n) return true;
    }
    return false;
  }

 private:
  std::size_t claim() {
    for (std::size_t i = 0; i < kThreads; ++i) {
      bool expected = false;
      if (owned_[i].compare_exchange_strong(expected, true)) return i;
    }
    throw std::length_error{"more concurrent queue operations than hazard slots"};
  }

  std::array<std::atomic<bool>, kThreads> owned_{};
  std::array<std::atomic<Node*>, 2 * kThreads> slots_{};
};
// [/snippet:hazard]

// A multi-producer, multi-consumer queue of 64-bit values (Michael and Scott, 1996). head_
// points at a dummy node; the first value is in head_->next. Nodes come from a NodePool.
class Queue {
 public:
  static constexpr std::size_t kRetireBatch = 16;  // scan the slots once this many are retired

  explicit Queue(NodePool& pool) : pool_{pool} {
    Node* dummy = pool_.make(0);
    head_.store(dummy);
    tail_.store(dummy);
  }

  // No other thread may use the queue any more: every node is freed.
  ~Queue() {
    for (Node* n = head_.load(); n != nullptr;) {
      Node* next = n->next.load();
      pool_.free(n);
      n = next;
    }
    for (Node* n : retired_) pool_.free(n);
  }

  // For tests only, and not thread-safe: called once, by the next pop, right after it has read
  // the head.
  std::function<void()> after_head_read;

  void push(std::int64_t v) {
    Node* n = pool_.make(v);
    Hazards::Guard g{hazards_};
    for (;;) {
      Node* tail = g.protect(0, tail_);
      Node* next = pool_.live(tail)->next.load();
      if (tail != tail_.load()) continue;
      if (next != nullptr) {
        tail_.compare_exchange_weak(tail, next);
        continue;
      }
      if (tail->next.compare_exchange_weak(next, n)) {
        tail_.compare_exchange_strong(tail, n);
        return;
      }
    }
  }

  // [snippet:fixed]
  std::optional<std::int64_t> pop() {
    Hazards::Guard g{hazards_};
    for (;;) {
      Node* head = g.protect(0, head_);  // head cannot be freed from here on
      if (after_head_read) std::exchange(after_head_read, nullptr)();
      Node* tail = tail_.load();
      Node* next = pool_.live(head)->next.load();
      g.set(1, next);
      if (head != head_.load()) continue;  // and so next was still head's successor when set
      if (next == nullptr) return std::nullopt;
      if (head == tail) {
        tail_.compare_exchange_weak(tail, next);
        continue;
      }
      const std::int64_t v = pool_.live(next)->value;
      if (head_.compare_exchange_weak(head, next)) {
        g.clear();
        retire(head);  // freed once no other operation holds it
        return v;
      }
    }
  }
  // [/snippet:fixed]

 private:
  void retire(Node* n) {
    const std::lock_guard lock{retire_mu_};
    retired_.push_back(n);
    if (retired_.size() < kRetireBatch) return;
    std::erase_if(retired_, [this](Node* r) {
      if (hazards_.held(r)) return false;
      pool_.free(r);
      return true;
    });
  }

  NodePool& pool_;
  Hazards hazards_;
  std::atomic<Node*> head_{nullptr};
  std::atomic<Node*> tail_{nullptr};
  // Retiring takes a lock, so pop is lock-free only up to its retire; a production version keeps
  // one retire list per thread (see NOTES.md).
  std::mutex retire_mu_;
  std::vector<Node*> retired_;
};

}  // namespace ex
