// Exercise F4.1, solution: start a child process, wait for it, and say how it ended.
#pragma once

#include <cerrno>
#include <string>
#include <vector>

#include <fcntl.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

namespace ex {

// How a child ended. `value` is the exit status, the signal number, or the errno of the failure.
struct Outcome {
  enum class Kind { exited, killed, exec_failed, fork_failed };
  Kind kind;
  int value;
  friend bool operator==(const Outcome&, const Outcome&) = default;
};

// [snippet:run]
// Runs argv[0] (searched in PATH) with the arguments argv[1...] and waits for it.
inline Outcome run_child(const std::vector<std::string>& argv) {
  // Everything the child needs is built before fork: after fork, the child may only call
  // async-signal-safe functions (execvp, write, _exit), and allocating memory is not one.
  std::vector<char*> args;
  args.reserve(argv.size() + 1);
  for (const auto& a : argv) args.push_back(const_cast<char*>(a.c_str()));
  args.push_back(nullptr);

  // A pipe closed on exec: if exec succeeds, the parent reads end of file; if it fails, the child
  // writes its errno into the pipe. This tells "could not start" from "started and exited 127".
  int report[2];
  if (::pipe2(report, O_CLOEXEC) != 0) return {Outcome::Kind::fork_failed, errno};

  const ::pid_t pid = ::fork();
  if (pid < 0) {
    const int e = errno;
    ::close(report[0]);
    ::close(report[1]);
    return {Outcome::Kind::fork_failed, e};
  }
  if (pid == 0) {  // the child
    ::close(report[0]);
    ::execvp(args[0], args.data());
    const int e = errno;  // exec returns only when it failed
    (void)!::write(report[1], &e, sizeof e);
    ::_exit(127);
  }

  ::close(report[1]);
  int exec_errno = 0;
  ::ssize_t n = 0;
  do {
    n = ::read(report[0], &exec_errno, sizeof exec_errno);
  } while (n < 0 && errno == EINTR);
  ::close(report[0]);

  // Always wait, also when exec failed: a child that is not waited for stays a zombie.
  int status = 0;
  while (::waitpid(pid, &status, 0) < 0) {
    if (errno != EINTR) return {Outcome::Kind::fork_failed, errno};
  }
  if (n == static_cast<::ssize_t>(sizeof exec_errno))
    return {Outcome::Kind::exec_failed, exec_errno};
  if (WIFSIGNALED(status)) return {Outcome::Kind::killed, WTERMSIG(status)};
  return {Outcome::Kind::exited, WEXITSTATUS(status)};
}
// [/snippet:run]

// Runs the child, and again after a failure, at most `restarts` more times. A child that could
// not be started is not restarted: the next attempt would fail the same way.
inline std::vector<Outcome> supervise(const std::vector<std::string>& argv, int restarts) {
  std::vector<Outcome> outcomes;
  for (int attempt = 0; attempt <= restarts; ++attempt) {
    const Outcome o = run_child(argv);
    outcomes.push_back(o);
    if (o.kind == Outcome::Kind::exited && o.value == 0) break;
    if (o.kind == Outcome::Kind::exec_failed || o.kind == Outcome::Kind::fork_failed) break;
  }
  return outcomes;
}

}  // namespace ex
