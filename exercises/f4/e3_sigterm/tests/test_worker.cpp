#include <gtest/gtest.h>

#include <csignal>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include <sys/wait.h>
#include <unistd.h>

#include "worker.hpp"

namespace {

struct Result {
  int status = 0;  // as waitpid reports it
  std::string log;
  std::string summary;
};

std::string slurp(const std::filesystem::path& p) {
  std::ifstream in{p};
  std::stringstream s;
  s << in.rdbuf();
  return s.str();
}

int count(const std::string& text, const std::string& word) {
  int n = 0;
  for (auto pos = text.find(word); pos != std::string::npos; pos = text.find(word, pos + 1)) ++n;
  return n;
}

// Runs the worker in a child process, sends it `sig` as soon as it is ready, and collects what
// it left behind. No sleep: the child says when it is ready through a pipe.
Result run_and_signal(int sig, const std::string& name) {
  const auto dir = std::filesystem::temp_directory_path();
  const auto tag = name + "_" + std::to_string(::getpid());
  const auto log = dir / ("f4_e3_log_" + tag);
  const auto summary = dir / ("f4_e3_summary_" + tag);
  std::filesystem::remove(log);
  std::filesystem::remove(summary);

  int ready[2];
  if (::pipe(ready) != 0) return {};
  const pid_t pid = ::fork();
  if (pid == 0) {
    ::close(ready[0]);
    ::_exit(ex::process_until_signal(log.string(), summary.string(), ready[1]));
  }
  ::close(ready[1]);
  char byte = 0;
  const bool child_ready = ::read(ready[0], &byte, 1) == 1;  // 0: the child died first
  ::close(ready[0]);
  if (child_ready) ::kill(pid, sig);
  Result r;
  ::waitpid(pid, &r.status, 0);
  r.log = slurp(log);
  r.summary = slurp(summary);
  std::filesystem::remove(log);
  std::filesystem::remove(summary);
  return r;
}

}  // namespace

TEST(Worker, SigtermEndsWithStatusZeroAndASummary) {
  const Result r = run_and_signal(SIGTERM, "term");
  ASSERT_TRUE(WIFEXITED(r.status)) << "killed by signal " << WTERMSIG(r.status);
  EXPECT_EQ(WEXITSTATUS(r.status), 0);
  EXPECT_NE(r.summary.find("shutdown: SIGTERM\n"), std::string::npos) << r.summary;
}

TEST(Worker, NoBlockIsCutInTwo) {
  const Result r = run_and_signal(SIGTERM, "blocks");
  const int begun = count(r.log, " begin\n");
  EXPECT_GE(begun, 1);
  EXPECT_EQ(count(r.log, " end "), begun);
  EXPECT_NE(r.summary.find("blocks: " + std::to_string(begun) + "\n"), std::string::npos)
      << r.summary;
}

TEST(Worker, SigintEndsTheSameWay) {
  const Result r = run_and_signal(SIGINT, "int");
  ASSERT_TRUE(WIFEXITED(r.status)) << "killed by signal " << WTERMSIG(r.status);
  EXPECT_EQ(WEXITSTATUS(r.status), 0);
  EXPECT_NE(r.summary.find("shutdown: SIGINT\n"), std::string::npos) << r.summary;
}
