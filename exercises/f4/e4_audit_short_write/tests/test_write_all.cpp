#include <gtest/gtest.h>

#include <cerrno>
#include <cstddef>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

#include <fcntl.h>
#include <unistd.h>

#include "write_all.hpp"

namespace {

std::vector<std::byte> block(std::size_t n) {
  std::vector<std::byte> b(n);
  for (std::size_t i = 0; i < n; ++i) b[i] = static_cast<std::byte>(i % 251);
  return b;
}

// A disk that takes at most `chunk` bytes per call, as a pipe, a socket or a nearly full file
// system may, and fails on the calls listed in `errors` (call number, errno).
struct FakeDisk {
  std::size_t chunk;
  std::vector<std::pair<int, int>> errors;
  std::vector<std::byte> written{};
  int calls = 0;

  explicit FakeDisk(std::size_t max_per_call, std::vector<std::pair<int, int>> fail_on = {})
      : chunk{max_per_call}, errors{std::move(fail_on)} {}

  ex::WriteFn fn() {
    return [this](int, const void* buf, std::size_t n) -> ::ssize_t {
      ++calls;
      for (const auto& [call, err] : errors) {
        if (call == calls) {
          errno = err;
          return -1;
        }
      }
      const std::size_t k = std::min(n, chunk);
      const auto* p = static_cast<const std::byte*>(buf);
      written.insert(written.end(), p, p + k);
      return static_cast<::ssize_t>(k);
    };
  }
};

}  // namespace

TEST(WriteAll, WritesEverythingThroughShortWrites) {
  const auto data = block(1000);
  FakeDisk disk{3};
  EXPECT_EQ(ex::write_all(7, data, disk.fn()), 0);
  EXPECT_EQ(disk.written, data);
}

TEST(WriteAll, RetriesAnInterruptedCall) {
  const auto data = block(100);
  FakeDisk disk{64, {{1, EINTR}}};
  EXPECT_EQ(ex::write_all(7, data, disk.fn()), 0);
  EXPECT_EQ(disk.written, data);
}

TEST(WriteAll, ReportsAFullDiskAfterAPartialWrite) {
  FakeDisk disk{40, {{2, ENOSPC}}};
  EXPECT_EQ(ex::write_all(7, block(100), disk.fn()), ENOSPC);
  EXPECT_EQ(disk.written.size(), 40U);
}

TEST(WriteAll, StopsWhenNothingIsWritten) {
  FakeDisk disk{0};
  EXPECT_NE(ex::write_all(7, block(10), disk.fn()), 0);
  EXPECT_LT(disk.calls, 10);  // it gave up instead of looping forever
}

TEST(WriteAll, WritesARealFile) {
  const auto path =
      std::filesystem::temp_directory_path() / ("f4_e4_" + std::to_string(::getpid()));
  const auto data = block(70'000);
  const int fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
  ASSERT_GE(fd, 0);
  EXPECT_EQ(ex::write_all(fd, data), 0);
  ::close(fd);
  std::ifstream in{path, std::ios::binary};
  const std::string back{std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{}};
  std::filesystem::remove(path);
  ASSERT_EQ(back.size(), data.size());
  EXPECT_EQ(std::memcmp(back.data(), data.data(), data.size()), 0);
}
