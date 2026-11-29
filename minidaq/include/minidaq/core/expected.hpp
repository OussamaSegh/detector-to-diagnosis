// SPDX-License-Identifier: MIT
// MiniDAQ - minidaq::Expected<T, E>, the result type of every operation that can fail (Chapter 1).
//
// It is std::expected, under MiniDAQ's own name (ADR 0046). Until 3.0 this header also held a
// small implementation of its own, for Clang 18 with libstdc++ 13, where <expected> was empty
// (ADR 0006, ADR 0035); GCC 15 and Clang 21 with libstdc++ 15 both provide it, so the names
// below are only aliases, and a library without it is refused here rather than worked around.
#pragma once

#include <version>

#if !defined(__cpp_lib_expected) || __cpp_lib_expected < 202202L
#error "MiniDAQ needs std::expected (C++23): GCC 15 or Clang 21 with libstdc++ 15 (ADR 0046)"
#endif

#include <expected>

namespace minidaq {
template <typename T, typename E>
using Expected = std::expected<T, E>;
template <typename E>
using Unexpected = std::unexpected<E>;
}  // namespace minidaq
