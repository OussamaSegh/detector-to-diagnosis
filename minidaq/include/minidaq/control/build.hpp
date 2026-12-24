// SPDX-License-Identifier: MIT
// MiniDAQ - what this build of the control plane contains (CR-0029). A product build
// (CMake option MINIDAQ_WITH_SIMULATOR off) has no simulator: no synthetic source and no
// simulated front-end boards, and it refuses a configuration that asks for them. It also
// refuses the fsync policy "none" (CR-0058).
#pragma once

#include <string_view>

#ifndef MINIDAQ_WITH_SIMULATOR
#define MINIDAQ_WITH_SIMULATOR 1
#endif

namespace minidaq::control {

inline constexpr bool with_simulator = MINIDAQ_WITH_SIMULATOR != 0;
// The refusal of a product build, the same words for the source and the boards.
inline constexpr const char* no_simulator_in_product =
    "this is a product build: the simulator is not part of it";

// With "none" a list-mode file can have its final name before its data is on the disk, so
// risk control RC-09 does not hold. Only a development build, for measurements, accepts it.
[[nodiscard]] constexpr bool accepts_fsync_policy(std::string_view policy,
                                                  bool product = !with_simulator) noexcept {
  return !product || policy != "none";
}
inline constexpr const char* no_fsync_in_product =
    "this is a product build: a list-mode file must be on the disk before it has its final name";

}  // namespace minidaq::control
