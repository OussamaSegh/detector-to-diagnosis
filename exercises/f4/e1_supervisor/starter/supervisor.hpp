// Exercise F4.1, starter: start a child process, wait for it, and say how it ended.
//
// TODO: this version runs the command through std::system. It cannot tell a child killed by a
// signal from one that exited, nor a program that does not exist from one that exited with 127.
// Rewrite run_child with fork, execvp and waitpid (see README.md).
#pragma once

#include <cstdlib>
#include <string>
#include <vector>

#include <sys/wait.h>

namespace ex {

// How a child ended. `value` is the exit status, the signal number, or the errno of the failure.
struct Outcome {
  enum class Kind { exited, killed, exec_failed, fork_failed };
  Kind kind;
  int value;
  friend bool operator==(const Outcome&, const Outcome&) = default;
};

inline Outcome run_child(const std::vector<std::string>& argv) {
  std::string command;
  for (const auto& a : argv) command += a + " ";  // TODO: a space in an argument splits it
  const int status = std::system(command.c_str());
  return {Outcome::Kind::exited, WEXITSTATUS(status)};
}

// Runs the child, and again after a failure, at most `restarts` more times.
inline std::vector<Outcome> supervise(const std::vector<std::string>& argv, int restarts) {
  std::vector<Outcome> outcomes;
  for (int attempt = 0; attempt <= restarts; ++attempt) {
    outcomes.push_back(run_child(argv));
    // TODO: stop after a success, and do not restart a child that could not be started.
  }
  return outcomes;
}

}  // namespace ex
