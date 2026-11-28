// Exercise F6.2, solution: one strategy, the coincidence window, in three forms.
#pragma once

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>

namespace ex {

// Counts the neighbors in a time-sorted list of singles whose time difference the window
// accepts. The rest of the pair stage is the same whatever the window is: that is the point.

// [snippet:virtual]
// 1. Inheritance: the policy is an object behind an interface, chosen at run time.
class WindowPolicy {
 public:
  virtual ~WindowPolicy() = default;
  [[nodiscard]] virtual bool accepts(std::int64_t dt_ps) const = 0;
};

class FixedWindow final : public WindowPolicy {
 public:
  explicit FixedWindow(std::int64_t width_ps) : width_ps_{width_ps} {}
  [[nodiscard]] bool accepts(std::int64_t dt_ps) const override { return dt_ps <= width_ps_; }

 private:
  std::int64_t width_ps_;
};

inline std::size_t count_pairs(std::span<const std::int64_t> t, const WindowPolicy& w) {
  std::size_t n = 0;
  for (std::size_t i = 1; i < t.size(); ++i) n += w.accepts(t[i] - t[i - 1]) ? 1U : 0U;
  return n;
}
// [/snippet:virtual]

// [snippet:template]
// 2. A template parameter: the policy is a type, chosen at compile time, and the call inlines.
template <class Window>
  requires requires(const Window& w, std::int64_t dt) {
    { w(dt) } -> std::convertible_to<bool>;
  }
std::size_t count_pairs_with(std::span<const std::int64_t> t, const Window& w) {
  std::size_t n = 0;
  for (std::size_t i = 1; i < t.size(); ++i) n += w(t[i] - t[i - 1]) ? 1U : 0U;
  return n;
}

struct FixedWindowFn {
  std::int64_t width_ps;
  [[nodiscard]] bool operator()(std::int64_t dt_ps) const { return dt_ps <= width_ps; }
};
// [/snippet:template]

// [snippet:function]
// 3. std::function: any callable, chosen at run time, without a class hierarchy.
inline std::size_t count_pairs_fn(std::span<const std::int64_t> t,
                                  const std::function<bool(std::int64_t)>& w) {
  std::size_t n = 0;
  for (std::size_t i = 1; i < t.size(); ++i) n += w(t[i] - t[i - 1]) ? 1U : 0U;
  return n;
}
// [/snippet:function]

}  // namespace ex
