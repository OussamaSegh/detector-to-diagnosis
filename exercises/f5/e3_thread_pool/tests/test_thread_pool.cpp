#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <future>
#include <mutex>
#include <set>
#include <stdexcept>
#include <thread>
#include <vector>

#include "thread_pool.hpp"

using ex::ThreadPool;
using namespace std::chrono_literals;

TEST(ThreadPool, ReturnsEveryResult) {
  ThreadPool pool{4};
  std::vector<std::future<int>> results;
  for (int i = 0; i < 100; ++i) results.push_back(pool.submit([i] { return i * i; }));
  int sum = 0;
  for (auto& r : results) sum += r.get();
  EXPECT_EQ(sum, 328'350);  // 0^2 + ... + 99^2
}

TEST(ThreadPool, AnExceptionReachesTheCaller) {
  ThreadPool pool{2};
  auto f = pool.submit([]() -> int { throw std::runtime_error{"bad block"}; });
  EXPECT_THROW(f.get(), std::runtime_error);
  EXPECT_EQ(pool.submit([] { return 1; }).get(), 1);  // the worker survived
}

TEST(ThreadPool, RunsTasksOnItsOwnThreads) {
  ThreadPool pool{3};
  std::vector<std::future<std::thread::id>> ids;
  for (int i = 0; i < 30; ++i)
    ids.push_back(pool.submit([] { return std::this_thread::get_id(); }));
  std::set<std::thread::id> distinct;
  for (auto& f : ids) distinct.insert(f.get());
  EXPECT_LE(distinct.size(), 3U);
  EXPECT_EQ(distinct.count(std::this_thread::get_id()), 0U) << "a task ran on the caller's thread";
}

// Four tasks that each wait until all four are running: only four threads at once can finish
// them before the deadline, which only a pool that runs tasks one by one reaches.
TEST(ThreadPool, RunsTasksAtTheSameTime) {
  ThreadPool pool{4};
  std::mutex mu;
  std::condition_variable cv;
  int running = 0;
  auto task = [&] {
    std::unique_lock lock{mu};
    ++running;
    cv.notify_all();
    return cv.wait_for(lock, 2s, [&] { return running == 4; });  // clock: deadline
  };
  std::vector<std::future<bool>> all;
  for (int i = 0; i < 4; ++i) all.push_back(pool.submit(task));
  for (auto& f : all) EXPECT_TRUE(f.get());
}

TEST(ThreadPool, TheDestructorFinishesQueuedTasks) {
  std::atomic<int> done{0};
  {
    ThreadPool pool{2};
    for (int i = 0; i < 50; ++i) pool.submit([&] { ++done; });
  }
  EXPECT_EQ(done.load(), 50);
}
