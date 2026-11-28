// Exercise F4.2, solution: an event loop over epoll, with timers (timerfd) and a wake-up (eventfd).
#pragma once

#include <array>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <system_error>
#include <utility>
#include <vector>

#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <sys/timerfd.h>
#include <unistd.h>

namespace ex {

class EventLoop {
 public:
  using Callback = std::function<void()>;

  EventLoop()
      : ep_{::epoll_create1(EPOLL_CLOEXEC)}, wake_{::eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK)} {
    if (ep_ < 0 || wake_ < 0 || !add(wake_)) {
      const int e = errno;
      close_all();
      throw std::system_error{e, std::generic_category(), "event loop"};
    }
  }
  ~EventLoop() { close_all(); }
  EventLoop(const EventLoop&) = delete;
  EventLoop& operator=(const EventLoop&) = delete;
  EventLoop(EventLoop&&) = delete;
  EventLoop& operator=(EventLoop&&) = delete;

  // Calls `on_readable` on the loop's thread whenever `fd` has data or its peer closed it.
  bool watch(int fd, Callback on_readable) {
    if (!add(fd)) return false;
    handlers_[fd] = std::move(on_readable);
    return true;
  }

  // Stops watching `fd`. The caller still owns it and closes it.
  void unwatch(int fd) {
    if (handlers_.erase(fd) > 0) ::epoll_ctl(ep_, EPOLL_CTL_DEL, fd, nullptr);
  }

  // [snippet:timer]
  // Calls `on_tick` every `period`, on the loop's thread. A timerfd is a descriptor that becomes
  // readable when the timer expires; reading it returns how many expirations were missed.
  bool every(std::chrono::milliseconds period, Callback on_tick) {
    const int t = ::timerfd_create(CLOCK_MONOTONIC, TFD_CLOEXEC | TFD_NONBLOCK);
    if (t < 0) return false;
    timers_.push_back(t);
    const auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(period).count();
    ::itimerspec spec{};
    spec.it_value.tv_sec = static_cast<::time_t>(ns / 1'000'000'000);
    spec.it_value.tv_nsec = static_cast<long>(ns % 1'000'000'000);
    spec.it_interval = spec.it_value;
    if (::timerfd_settime(t, 0, &spec, nullptr) != 0) return false;
    return watch(t, [t, tick = std::move(on_tick)] {
      std::uint64_t expirations = 0;
      if (::read(t, &expirations, sizeof expirations) == sizeof expirations) tick();
    });
  }
  // [/snippet:timer]

  // [snippet:wake]
  // Runs `fn` on the loop's thread. Safe to call from any thread: the write to the eventfd wakes
  // an epoll_wait that would otherwise sleep until the next descriptor event.
  void post(Callback fn) {
    {
      const std::lock_guard lock{mu_};
      posted_.push_back(std::move(fn));
    }
    wake();
  }

  // Makes run() return after the callback it is running, if any. Safe from any thread.
  void stop() {
    stop_.store(true, std::memory_order_release);
    wake();
  }
  // [/snippet:wake]

  // [snippet:run]
  void run() {
    std::array<::epoll_event, 16> events{};
    while (!stop_.load(std::memory_order_acquire)) {
      const int n = ::epoll_wait(ep_, events.data(), static_cast<int>(events.size()), -1);
      if (n < 0) {
        if (errno == EINTR) continue;  // a signal interrupted the wait: wait again
        throw std::system_error{errno, std::generic_category(), "epoll_wait"};
      }
      for (int i = 0; i < n && !stop_.load(std::memory_order_acquire); ++i) {
        const int fd = events[static_cast<std::size_t>(i)].data.fd;
        if (fd == wake_) {
          std::uint64_t count = 0;
          (void)!::read(wake_, &count, sizeof count);  // reset the counter to 0
          run_posted();
          continue;
        }
        const auto it = handlers_.find(fd);
        if (it == handlers_.end()) continue;  // unwatched by an earlier callback of this round
        const Callback cb = it->second;       // a copy: the callback may unwatch its own fd
        cb();
      }
    }
  }
  // [/snippet:run]

 private:
  bool add(int fd) {
    ::epoll_event ev{};
    ev.events = EPOLLIN;  // level-triggered: reported while data is waiting
    ev.data.fd = fd;
    return ::epoll_ctl(ep_, EPOLL_CTL_ADD, fd, &ev) == 0;
  }
  void wake() {
    const std::uint64_t one = 1;
    (void)!::write(wake_, &one, sizeof one);
  }
  void run_posted() {
    std::vector<Callback> batch;
    {
      const std::lock_guard lock{mu_};
      batch.swap(posted_);
    }
    for (auto& fn : batch) fn();  // outside the lock: fn may post again
  }
  void close_all() noexcept {
    for (const int t : timers_) ::close(t);
    if (wake_ >= 0) ::close(wake_);
    if (ep_ >= 0) ::close(ep_);
  }

  int ep_;
  int wake_;
  std::map<int, Callback> handlers_;
  std::vector<int> timers_;
  std::atomic<bool> stop_{false};
  std::mutex mu_;
  std::vector<Callback> posted_;
};

}  // namespace ex
