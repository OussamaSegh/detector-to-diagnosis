// Exercise F4.3, starter: a worker that should shut down cleanly on SIGTERM or SIGINT.
//
// TODO: the handler below ends the process in the middle of a block, without a summary, and calls
// functions that are not async-signal-safe. SIGINT is not handled at all. See README.md.
#pragma once

#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>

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

inline void on_sigterm(int) {
  std::printf("stopping\n");  // TODO: not async-signal-safe
  std::exit(0);               // TODO: neither is this, and the block is cut in two
}

// Processes blocks until SIGTERM or SIGINT arrives, finishes the block it is on, writes a summary
// and returns 0. One byte is written to `ready_fd` once the signals are taken care of.
inline int process_until_signal(const std::string& log_path, const std::string& summary_path,
                                int ready_fd) {
  std::signal(SIGTERM, on_sigterm);
  std::ofstream log{log_path};
  const char ready = 'r';
  (void)!::write(ready_fd, &ready, 1);
  int blocks = 0;
  while (true) {  // TODO: when does this loop end?
    process_block(log, blocks + 1);
    ++blocks;
  }
  std::ofstream summary{summary_path};  // TODO: never reached
  summary << "blocks: " << blocks << '\n';
  return 0;
}

}  // namespace ex
