// Exercise F5.3, starter: a thread pool that returns futures.
//
// TODO: this version runs every task at once, on the caller's thread, and starts no thread at
// all. Start `threads` workers that take tasks from a queue (see README.md).
#pragma once

#include <cstddef>
#include <future>
#include <type_traits>
#include <utility>

namespace ex {

class ThreadPool {
 public:
  explicit ThreadPool(std::size_t threads) : threads_{threads == 0 ? 1 : threads} {}

  // Queues `f` and returns the future of its result. An exception thrown by `f` is stored in
  // the future and thrown again by get().
  template <class F>
  auto submit(F f) -> std::future<std::invoke_result_t<F>> {
    using R = std::invoke_result_t<F>;
    std::packaged_task<R()> task{std::move(f)};
    std::future<R> result = task.get_future();
    task();  // TODO: on the caller's thread, before submit returns
    return result;
  }

  [[nodiscard]] std::size_t size() const { return threads_; }

 private:
  std::size_t threads_;
};

}  // namespace ex
