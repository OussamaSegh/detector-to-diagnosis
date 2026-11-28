// Exercise F4.3, solution: a worker that shuts down cleanly on SIGTERM or SIGINT.
#pragma once

#include <csignal>
#include <cstdint>
#include <fstream>
#include <string>

#include <sys/signalfd.h>
#include <unistd.h>

namespace ex {

// One block of work: decode, compute, write. The log shows where each block begins and ends, so
// that a block cut in the middle can be seen.
inline void process_block(std::ofstream& log, int n) {
  log << "block " << n << " begin\n" << std::flush;
  std::uint64_t sum = 0;
  for (std::uint64_t i = 0; i < 200'000; ++i) sum += i * i % 7;  // the work
  log << "block " << n << " end " << sum % 10 << '\n' << std::flush;
}

// [snippet:worker]
// Processes blocks until SIGTERM or SIGINT arrives, finishes the block it is on, writes a summary
// and returns 0. One byte is written to `ready_fd` once the signals are taken care of, so that a
// supervisor (or a test) knows when a signal can no longer kill the process.
inline int process_until_signal(const std::string& log_path, const std::string& summary_path,
                                int ready_fd) {
  // Block the signals: they are no longer delivered to a handler, they wait as "pending", and
  // the signalfd reads them like data. No code runs inside a signal handler at all.
  sigset_t stop_signals;
  sigemptyset(&stop_signals);
  sigaddset(&stop_signals, SIGTERM);
  sigaddset(&stop_signals, SIGINT);
  if (sigprocmask(SIG_BLOCK, &stop_signals, nullptr) != 0) return 1;
  const int sfd = ::signalfd(-1, &stop_signals, SFD_NONBLOCK | SFD_CLOEXEC);
  if (sfd < 0) return 1;

  std::ofstream log{log_path};
  const char ready = 'r';
  (void)!::write(ready_fd, &ready, 1);

  int blocks = 0;
  signalfd_siginfo info{};
  while (true) {
    process_block(log, blocks + 1);
    ++blocks;
    // Between two blocks, and only there, look for a pending signal.
    if (::read(sfd, &info, sizeof info) == static_cast<ssize_t>(sizeof info)) break;
  }
  ::close(sfd);

  std::ofstream summary{summary_path};
  summary << "blocks: " << blocks << '\n'
          << "shutdown: " << (info.ssi_signo == SIGTERM ? "SIGTERM" : "SIGINT") << '\n';
  return summary.flush() ? 0 : 1;
}
// [/snippet:worker]

}  // namespace ex
