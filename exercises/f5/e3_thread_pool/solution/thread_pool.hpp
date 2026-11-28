// Exercise F5.3, solution: a fixed-size thread pool that returns futures.
#pragma once

#include <condition_variable>
#include <cstddef>
#include <deque>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace ex {

class ThreadPool {
 public:
  explicit ThreadPool(std::size_t threads) {
    if (threads == 0) threads = 1;
    workers_.reserve(threads);
    for (std::size_t i = 0; i < threads; ++i) workers_.emplace_back([this] { work(); });
  }

  // Runs every task already submitted, then joins the threads.
  ~ThreadPool() {
    {
      const std::lock_guard lock{mu_};
      stopping_ = true;
    }
    ready_.notify_all();
    workers_.clear();  // std::jthread joins in its destructor
  }
  ThreadPool(const ThreadPool&) = delete;
  ThreadPool& operator=(const ThreadPool&) = delete;
  ThreadPool(ThreadPool&&) = delete;
  ThreadPool& operator=(ThreadPool&&) = delete;

  // [snippet:submit]
  // Queues `f` and returns the future of its result. An exception thrown by `f` is stored in
  // the future and thrown again by get().
  template <class F>
  auto submit(F f) -> std::future<std::invoke_result_t<F>> {
    using R = std::invoke_result_t<F>;
    // packaged_task is move-only and std::function needs a copyable target: share it.
    auto task = std::make_shared<std::packaged_task<R()>>(std::move(f));
    std::future<R> result = task->get_future();
    {
      const std::lock_guard lock{mu_};
      tasks_.emplace_back([task] { (*task)(); });
    }
    ready_.notify_one();
    return result;
  }
  // [/snippet:submit]

  [[nodiscard]] std::size_t size() const { return workers_.size(); }

 private:
  // [snippet:work]
  void work() {
    while (true) {
      std::function<void()> task;
      {
        std::unique_lock lock{mu_};
        ready_.wait(lock, [this] { return stopping_ || !tasks_.empty(); });
        if (tasks_.empty()) return;  // stopping, and nothing left to do
        task = std::move(tasks_.front());
        tasks_.pop_front();
      }
      task();  // outside the lock, so that the other workers can take tasks meanwhile
    }
  }
  // [/snippet:work]

  std::mutex mu_;
  std::condition_variable ready_;
  std::deque<std::function<void()>> tasks_;
  bool stopping_ = false;
  std::vector<std::jthread> workers_;  // last: the threads start after the members they use
};

}  // namespace ex
