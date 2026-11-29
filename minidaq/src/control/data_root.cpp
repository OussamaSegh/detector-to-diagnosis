// SPDX-License-Identifier: MIT
#include "minidaq/control/data_root.hpp"

#include <algorithm>
#include <system_error>

namespace minidaq::control {

namespace fs = std::filesystem;

Expected<DataRoot, std::string> DataRoot::open(const fs::path& dir) {
  std::error_code ec;
  const auto st = fs::symlink_status(dir, ec);
  if (ec || !fs::exists(st)) {
    return Unexpected{"the data root \"" + dir.string() + "\" does not exist"};
  }
  if (fs::is_symlink(st)) {
    return Unexpected{"the data root \"" + dir.string() +
                      "\" is a symbolic link; give the directory itself"};
  }
  if (!fs::is_directory(st)) {
    return Unexpected{"the data root \"" + dir.string() + "\" is not a directory"};
  }
  fs::path root = fs::canonical(dir, ec);
  if (ec) {
    return Unexpected{"the data root \"" + dir.string() + "\": " + ec.message()};
  }
  return DataRoot{std::move(root)};
}

Expected<fs::path, std::string> DataRoot::resolve(std::string_view given) const {
  const std::string quoted = "\"" + std::string{given} + "\"";
  if (given.empty()) {
    return Unexpected{quoted + " is not a path"};
  }
  const fs::path p{std::string{given}};
  // Lexically first, before the file system is asked anything: ".." is refused even where it would
  // stay below the root, so that the rule is one a reader can check by eye.
  if (std::ranges::any_of(p, [](const fs::path& part) { return part == ".."; })) {
    return Unexpected{
        quoted + " has a \"..\" component; the paths of a configuration stay below the data root"};
  }
  std::error_code ec;
  // weakly_canonical follows every link of the part that exists, so a link inside the root that
  // points outside is seen; the part that does not exist yet is appended as it is.
  fs::path resolved = fs::weakly_canonical(p.is_absolute() ? p : root_ / p, ec);
  if (ec) {
    return Unexpected{quoted + ": " + ec.message()};
  }
  const auto [r, q] = std::ranges::mismatch(root_, resolved);
  if (r != root_.end()) {
    return Unexpected{quoted + " is outside the data root"};
  }
  (void)q;
  return resolved;
}

}  // namespace minidaq::control
