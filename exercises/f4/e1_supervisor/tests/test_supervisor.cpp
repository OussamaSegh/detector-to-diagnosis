#include <gtest/gtest.h>

#include <cerrno>
#include <csignal>
#include <filesystem>
#include <string>
#include <vector>

#include <sys/wait.h>
#include <unistd.h>

#include "supervisor.hpp"

using ex::Outcome;
using ex::run_child;
using ex::supervise;
using Kind = Outcome::Kind;

namespace {

// No child of this process is left unwaited (a zombie).
bool no_children_left() {
  int status = 0;
  return ::waitpid(-1, &status, WNOHANG) < 0 && errno == ECHILD;
}

}  // namespace

TEST(Supervisor, ReportsTheExitStatus) {
  EXPECT_EQ(run_child({"true"}), (Outcome{Kind::exited, 0}));
  EXPECT_EQ(run_child({"sh", "-c", "exit 3"}), (Outcome{Kind::exited, 3}));
  EXPECT_TRUE(no_children_left());
}

TEST(Supervisor, PassesArgumentsWithSpacesUnchanged) {
  // The script exits 0 only if it got exactly one argument, "run 1".
  EXPECT_EQ(run_child({"sh", "-c", "[ $# -eq 1 ] && [ \"$1\" = 'run 1' ]", "sh", "run 1"}),
            (Outcome{Kind::exited, 0}));
}

TEST(Supervisor, ReportsTheSignalThatKilledTheChild) {
  EXPECT_EQ(run_child({"sh", "-c", "kill -TERM $$"}), (Outcome{Kind::killed, SIGTERM}));
  EXPECT_EQ(run_child({"sh", "-c", "kill -KILL $$"}), (Outcome{Kind::killed, SIGKILL}));
  EXPECT_TRUE(no_children_left());
}

TEST(Supervisor, TellsAMissingProgramFromAnExitStatusOf127) {
  EXPECT_EQ(run_child({"minidaq-no-such-program"}), (Outcome{Kind::exec_failed, ENOENT}));
  EXPECT_EQ(run_child({"sh", "-c", "exit 127"}), (Outcome{Kind::exited, 127}));
  EXPECT_TRUE(no_children_left());
}

TEST(Supervisor, RunsAProgramByItsPathOrFromPath) {
  // A name with a '/' is run as it is; a bare name is searched in PATH before fork, so that the
  // child calls only execv, which is async-signal-safe (execvp is not).
  EXPECT_EQ(run_child({"/bin/sh", "-c", "exit 4"}), (Outcome{Kind::exited, 4}));
  EXPECT_EQ(run_child({"/minidaq-no-such-dir/prog"}), (Outcome{Kind::exec_failed, ENOENT}));
  EXPECT_EQ(run_child({}), (Outcome{Kind::exec_failed, EINVAL}));
  EXPECT_TRUE(no_children_left());
}

TEST(Supervisor, RestartsAFailingChildUntilItSucceeds) {
  // The child fails twice, then succeeds: it counts its runs in a scratch file.
  const auto counter =
      std::filesystem::temp_directory_path() / ("f4_e1_count_" + std::to_string(::getpid()));
  std::filesystem::remove(counter);
  const std::string script =
      "n=$(cat \"$1\" 2>/dev/null || echo 0); n=$((n+1)); echo $n > \"$1\"; [ $n -ge 3 ]";
  const auto outcomes = supervise({"sh", "-c", script, "sh", counter.string()}, 5);
  std::filesystem::remove(counter);
  ASSERT_EQ(outcomes.size(), 3U);
  EXPECT_EQ(outcomes[0], (Outcome{Kind::exited, 1}));
  EXPECT_EQ(outcomes[2], (Outcome{Kind::exited, 0}));
}

TEST(Supervisor, GivesUpAfterTheRestartLimit) { EXPECT_EQ(supervise({"false"}, 2).size(), 3U); }

TEST(Supervisor, DoesNotRestartWhatCannotStart) {
  const auto outcomes = supervise({"minidaq-no-such-program"}, 5);
  ASSERT_EQ(outcomes.size(), 1U);
  EXPECT_EQ(outcomes[0].kind, Kind::exec_failed);
}
