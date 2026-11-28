// Exercise F4.4, solution: a write loop that survives short writes and interrupted calls.
#pragma once

#include <cerrno>
#include <cstddef>
#include <functional>
#include <span>

#include <unistd.h>

namespace ex {

// The system call, or a stand-in that a test injects: same arguments, same result, sets errno.
using WriteFn = std::function<::ssize_t(int, const void*, std::size_t)>;

// [snippet:fixed]
// Writes all of `data` to `fd`. Returns 0, or the errno of the failure.
inline int write_all(int fd, std::span<const std::byte> data, const WriteFn& write_fn = ::write) {
  while (!data.empty()) {
    const ::ssize_t n = write_fn(fd, data.data(), data.size());
    if (n < 0) {
      if (errno == EINTR) continue;  // interrupted before it wrote anything: try again
      return errno;                  // ENOSPC, EIO, EPIPE...: the caller must know
    }
    if (n == 0) return EIO;  // no progress: stop, instead of looping forever
    data = data.subspan(static_cast<std::size_t>(n));  // a short write: write the rest
  }
  return 0;
}
// [/snippet:fixed]

}  // namespace ex
