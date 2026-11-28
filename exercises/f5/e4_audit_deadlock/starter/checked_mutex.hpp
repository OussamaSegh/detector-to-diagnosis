// A mutex that records the order in which each thread takes mutexes, as ThreadSanitizer and the
// Linux kernel's lockdep do. Taking B while holding A records the edge A -> B. Taking A while
// holding B after that closes a cycle: two threads could each hold one and wait for the other.
// The cycle is reported without any thread having to wait, so a test finds the deadlock in a
// schedule that never deadlocks. try_lock records no edge: it never waits. Locking a mutex the
// thread already holds would wait forever; it throws std::logic_error instead.
#pragma once

#include <algorithm>
#include <cstddef>
#include <mutex>
#include <set>
#include <stdexcept>
#include <utility>
#include <vector>

namespace ex {

class CheckedMutex {
 public:
  void lock() {
    if (std::find(held().begin(), held().end(), this) != held().end()) {
      throw std::logic_error{"CheckedMutex locked twice by one thread"};
    }
    note_order();
    mu_.lock();
    held().push_back(this);
  }
  bool try_lock() {
    if (!mu_.try_lock()) return false;
    held().push_back(this);
    return true;
  }
  void unlock() {
    auto& h = held();
    h.erase(std::find(h.begin(), h.end(), this));
    mu_.unlock();
  }

  // How many lock-order cycles have been seen since the last reset.
  static int inversions() {
    const std::lock_guard lock{graph_mu()};
    return inversions_count();
  }
  static void reset() {
    const std::lock_guard lock{graph_mu()};
    edges().clear();
    inversions_count() = 0;
  }

 private:
  using Edge = std::pair<const CheckedMutex*, const CheckedMutex*>;

  void note_order() const {
    const std::lock_guard lock{graph_mu()};
    for (const CheckedMutex* before : held()) {
      if (reaches(this, before)) ++inversions_count();
      edges().insert({before, this});
    }
  }
  // Is there a path from -> ... -> to in the recorded edges?
  static bool reaches(const CheckedMutex* from, const CheckedMutex* to) {
    std::vector<const CheckedMutex*> todo{from};
    std::set<const CheckedMutex*> seen;
    while (!todo.empty()) {
      const CheckedMutex* m = todo.back();
      todo.pop_back();
      if (m == to) return true;
      if (!seen.insert(m).second) continue;
      for (const auto& [a, b] : edges()) {
        if (a == m) todo.push_back(b);
      }
    }
    return false;
  }
  static std::vector<CheckedMutex*>& held() {
    thread_local std::vector<CheckedMutex*> h;
    return h;
  }
  static std::mutex& graph_mu() {
    static std::mutex m;
    return m;
  }
  static std::set<Edge>& edges() {
    static std::set<Edge> e;
    return e;
  }
  static int& inversions_count() {
    static int n = 0;
    return n;
  }

  std::mutex mu_;
};

}  // namespace ex
