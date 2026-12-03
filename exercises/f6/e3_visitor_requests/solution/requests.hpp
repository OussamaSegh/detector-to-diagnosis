// Exercise F6.3, solution: control requests as a std::variant, handled with std::visit.
#pragma once

#include <string>
#include <type_traits>
#include <variant>

namespace ex {

// The requests of the control protocol, one type each, with only their own data.
struct StartRun {
  std::string run_name;
};
struct StopRun {};
struct GetStatus {};
struct SetThreshold {
  int channel;
  double kev;
};

using Request = std::variant<StartRun, StopRun, GetStatus, SetThreshold>;

// The acquisition as the handler sees it.
struct Acquisition {
  bool running = false;
  std::string run_name;
  double thresholds_kev[4] = {350.0, 350.0, 350.0, 350.0};
};

// [snippet:overloaded]
// A set of lambdas that std::visit treats as one visitor with one operator() per type.
template <class... Fs>
struct Overloaded : Fs... {
  using Fs::operator()...;
};
// [/snippet:overloaded]

// [snippet:handle]
// Applies a request and returns the reply. The compiler checks that every alternative of
// Request is handled: add a type to the variant and this function no longer compiles until it
// says what to do with it.
inline std::string handle(const Request& r, Acquisition& a) {
  return std::visit(Overloaded{
                        [&](const StartRun& s) -> std::string {
                          if (a.running) return "refused: a run is in progress";
                          a.running = true;
                          a.run_name = s.run_name;
                          return "started " + s.run_name;
                        },
                        [&](const StopRun&) -> std::string {
                          if (!a.running) return "refused: no run in progress";
                          a.running = false;
                          return "stopped " + a.run_name;
                        },
                        [&](const GetStatus&) -> std::string {
                          return a.running ? "running " + a.run_name : "idle";
                        },
                        [&](const SetThreshold& t) -> std::string {
                          if (t.channel < 0 || t.channel >= 4)
                            return "refused: no channel " + std::to_string(t.channel);
                          if (a.running) return "refused: a run is in progress";
                          a.thresholds_kev[t.channel] = t.kev;
                          return "threshold set";
                        },
                    },
                    r);
}
// [/snippet:handle]

// A second visitor over the same requests, for the audit trail: what was asked, not what happened.
// [snippet:describe]
inline std::string describe(const Request& r) {
  return std::visit(
      [](const auto& q) -> std::string {
        using T = std::decay_t<decltype(q)>;
        if constexpr (std::is_same_v<T, StartRun>)
          return "start " + q.run_name;
        else if constexpr (std::is_same_v<T, StopRun>)
          return "stop";
        else if constexpr (std::is_same_v<T, GetStatus>)
          return "status";
        else if constexpr (std::is_same_v<T, SetThreshold>)
          return "threshold " + std::to_string(q.channel);
        else  // a fifth request type is a compile error here, not "described" as another one
          static_assert(false, "describe: a request type without a description");
      },
      r);
}
// [/snippet:describe]

}  // namespace ex
