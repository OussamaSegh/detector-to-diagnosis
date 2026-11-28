#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <string>
#include <thread>

#include <sys/socket.h>
#include <unistd.h>

#include "event_loop.hpp"

using ex::EventLoop;
using namespace std::chrono_literals;

namespace {

// A connected pair of local sockets, closed at the end of the test.
struct SocketPair {
  int ours = -1;    // the loop watches this end
  int theirs = -1;  // the test plays the client on this end
  SocketPair() {
    int fds[2];
    if (::socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, fds) == 0) {
      ours = fds[0];
      theirs = fds[1];
    }
  }
  ~SocketPair() {
    if (ours >= 0) ::close(ours);
    if (theirs >= 0) ::close(theirs);
  }
  SocketPair(const SocketPair&) = delete;
  SocketPair& operator=(const SocketPair&) = delete;
};

void send_text(int fd, const std::string& s) {
  ASSERT_EQ(::write(fd, s.data(), s.size()), static_cast<ssize_t>(s.size()));
}

std::string receive(int fd) {
  char buf[256];
  const ssize_t n = ::read(fd, buf, sizeof buf);
  return n > 0 ? std::string(buf, static_cast<std::size_t>(n)) : std::string{};
}

}  // namespace

TEST(EventLoop, ServesTwoSockets) {
  EventLoop loop;
  SocketPair a;
  SocketPair b;
  int served = 0;
  auto reply = [&](int fd) {
    return [&, fd] {
      const std::string request = receive(fd);
      send_text(fd, "ack " + request);
      if (++served == 2) loop.stop();
    };
  };
  ASSERT_TRUE(loop.watch(a.ours, reply(a.ours)));
  ASSERT_TRUE(loop.watch(b.ours, reply(b.ours)));
  send_text(a.theirs, "status");
  send_text(b.theirs, "stop");
  loop.run();
  EXPECT_EQ(receive(a.theirs), "ack status");
  EXPECT_EQ(receive(b.theirs), "ack stop");
}

TEST(EventLoop, WatchingABadDescriptorFails) {
  EventLoop loop;
  EXPECT_FALSE(loop.watch(-1, [] {}));
}

TEST(EventLoop, ATimerTicksBetweenSocketEvents) {
  EventLoop loop;
  SocketPair a;
  int ticks = 0;
  std::string seen;
  ASSERT_TRUE(loop.watch(a.ours, [&] { seen += receive(a.ours); }));
  ASSERT_TRUE(loop.every(5ms, [&] {
    if (++ticks == 3) loop.stop();
  }));
  send_text(a.theirs, "run 1");
  loop.run();
  EXPECT_EQ(ticks, 3);
  EXPECT_EQ(seen, "run 1");
}

TEST(EventLoop, PostFromAnotherThreadWakesTheLoop) {
  EventLoop loop;
  std::atomic<bool> ran{false};
  std::thread runner{[&] { loop.run(); }};  // threads: joined
  loop.post([&] { ran = true; });
  // A limit only a loop that never wakes reaches; then stop it, so that the test ends.
  const auto deadline = std::chrono::steady_clock::now() + 5s;   // clock: deadline
  while (!ran && std::chrono::steady_clock::now() < deadline) {  // clock: deadline
    std::this_thread::sleep_for(1ms);                            // sleep: poll
  }
  const bool ran_before_stop = ran;
  loop.stop();
  runner.join();
  EXPECT_TRUE(ran_before_stop);
}

TEST(EventLoop, StopFromAnotherThreadEndsRun) {
  EventLoop loop;
  std::thread runner{[&] { loop.run(); }};  // threads: joined
  loop.stop();
  runner.join();  // returns only if stop() woke the loop
  SUCCEED();
}
