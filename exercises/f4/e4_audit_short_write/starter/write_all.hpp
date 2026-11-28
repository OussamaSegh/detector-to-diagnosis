// Exercise F4.4: the change as it was recorded (see CHANGE.md). Review it, then fix it.
#pragma once

#include <cerrno>
#include <cstddef>
#include <functional>
#include <span>

#include <unistd.h>

namespace ex {

// The system call, or a stand-in that a test injects: same arguments, same result, sets errno.
using WriteFn = std::function<::ssize_t(int, const void*, std::size_t)>;

// [snippet:change]
// Writes all of `data` to `fd`. Returns 0, or the errno of the failure.
inline int write_all(int fd, std::span<const std::byte> data, const WriteFn& write_fn = ::write) {
  const ::ssize_t n = write_fn(fd, data.data(), data.size());
  if (n < 0) return errno;
  return 0;
}
// [/snippet:change]

}  // namespace ex
