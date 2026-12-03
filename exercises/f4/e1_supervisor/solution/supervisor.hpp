// Exercise F4.1, solution: start a child process, wait for it, and say how it ended.
#pragma once

#include <cerrno>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

#include <fcntl.h>
#include <sys/stat.h>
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
// The file execvp would run for `name`: `name` itself if it holds a '/', otherwise the first
// executable regular file of that name in a directory of PATH. Empty if there is none.
inline std::string find_program(const std::string& name) {
  if (name.find('/') != std::string::npos) return name;
  const char* env = std::getenv("PATH");
  std::string_view dirs = env != nullptr && *env != '\0' ? env : "/usr/local/bin:/usr/bin:/bin";
  for (;;) {
    const std::size_t colon = dirs.find(':');
    const std::string_view dir = dirs.substr(0, colon);
    const std::string candidate = (dir.empty() ? std::string{"."} : std::string{dir}) + "/" + name;
    struct ::stat st = {};
    if (::stat(candidate.c_str(), &st) == 0 && S_ISREG(st.st_mode) &&
        ::access(candidate.c_str(), X_OK) == 0)
      return candidate;
    if (colon == std::string_view::npos) return {};
    dirs.remove_prefix(colon + 1);
  }
}

// Runs argv[0] (searched in PATH) with the arguments argv[1...] and waits for it.
inline Outcome run_child(const std::vector<std::string>& argv) {
  if (argv.empty()) return {Outcome::Kind::exec_failed, EINVAL};
  // Everything the child needs is prepared before fork: after fork, the child may only call
  // async-signal-safe functions (execv, write, _exit). Allocating memory is not one, and
  // neither is execvp, whose search of PATH may allocate: the parent searches PATH instead.
  const std::string program = find_program(argv[0]);
  if (program.empty()) return {Outcome::Kind::exec_failed, ENOENT};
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
    ::execv(program.c_str(), args.data());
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
