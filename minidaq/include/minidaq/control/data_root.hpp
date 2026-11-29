// SPDX-License-Identifier: MIT
// MiniDAQ - the server's data root: the one directory below which every file path that a control
// client gives must stay (CR-0048, SRS-SEC-010, threat T-58).
//
// A configuration names the directory a run is written into and two files the service reads. When
// the configuration came from a file the operator wrote, those paths were the operator's choice;
// sent by a client over the control protocol, they are untrusted input (MDQ-PR-118). The server
// opens its root once at start-up, and the service resolves each client path against it before
// using it: a relative path is taken below the root, a path with a ".." component is refused
// whatever it would resolve to, and the canonical result, with every symbolic link followed, must
// be the root or below it.
//
// The check is made when the path is accepted, not at every open. A link replaced inside the root
// afterwards needs write access to the root, which only the server's own user has (CR-0048 states
// this residual risk); the run uses the canonical path that was checked.
#pragma once

#include <array>
#include <filesystem>
#include <string>
#include <string_view>

#include "minidaq/core/expected.hpp"

namespace minidaq::control {

// The configuration members that hold a path a client gives, as JSON pointers. A test reads the
// configuration schema and fails if a string member named like a path is not in this list, so a
// new one cannot be added without being confined (the invariant CodeQL's filter rests on).
inline constexpr std::array<std::string_view, 3> confined_members{
    "/output/directory", "/calibration/file", "/rt_profile_file"};

class DataRoot {
 public:
  // The directory must exist, be a directory and not be a symbolic link itself. The error says why.
  static Expected<DataRoot, std::string> open(const std::filesystem::path& dir);

  // The canonical path of `given` when it is the root or below it; otherwise an error whose text
  // repeats `given` as it was given, never what it resolved to, so that a refusal does not tell a
  // client where a link points.
  [[nodiscard]] Expected<std::filesystem::path, std::string> resolve(std::string_view given) const;

  [[nodiscard]] const std::filesystem::path& path() const { return root_; }

 private:
  explicit DataRoot(std::filesystem::path root) : root_{std::move(root)} {}
  std::filesystem::path root_;  // canonical
};

}  // namespace minidaq::control
