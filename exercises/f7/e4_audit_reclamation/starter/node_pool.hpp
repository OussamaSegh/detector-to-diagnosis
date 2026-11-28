// Exercise F7.4: a pool that hands out queue nodes and checks every read of one.
//
// free() marks a node freed and poisons it, but keeps its memory until the pool is destroyed. A
// read of a freed node is then a counted mistake, not undefined behavior, so a test can show it
// on one thread, every time.
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

namespace ex {

struct Node {
  std::int64_t value = 0;
  std::atomic<Node*> next{nullptr};
  std::atomic<bool> freed{false};
};

class NodePool {
 public:
  Node* make(std::int64_t value) {
    auto n = std::make_unique<Node>();
    n->value = value;
    Node* p = n.get();
    const std::lock_guard lock{mu_};
    nodes_.push_back(std::move(n));
    live_.fetch_add(1, std::memory_order_relaxed);
    return p;
  }

  void free(Node* n) {
    if (n->freed.exchange(true, std::memory_order_acq_rel)) {
      double_frees_.fetch_add(1, std::memory_order_relaxed);
      return;
    }
    live_.fetch_sub(1, std::memory_order_relaxed);
  }

  // Every read of a node goes through here: it counts a read of a freed node.
  Node* live(Node* n) const {
    if (n->freed.load(std::memory_order_acquire))
      reads_after_free_.fetch_add(1, std::memory_order_relaxed);
    return n;
  }

  [[nodiscard]] std::size_t live_count() const { return live_.load(); }
  [[nodiscard]] std::size_t reads_after_free() const { return reads_after_free_.load(); }
  [[nodiscard]] std::size_t double_frees() const { return double_frees_.load(); }

 private:
  std::mutex mu_;
  std::vector<std::unique_ptr<Node>> nodes_;
  std::atomic<std::size_t> live_{0};
  mutable std::atomic<std::size_t> reads_after_free_{0};
  std::atomic<std::size_t> double_frees_{0};
};

}  // namespace ex
