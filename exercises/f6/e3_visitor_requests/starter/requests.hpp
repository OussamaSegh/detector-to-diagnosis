// Exercise F6.3, starter: control requests as a std::variant.
//
// TODO: handle() asks the variant for each type in turn with holds_alternative and forgot one.
// Rewrite it with std::visit and an overload set, so that the compiler checks every type is
// handled; then write describe() the same way (see README.md).
#pragma once

#include <string>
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

inline std::string handle(const Request& r, Acquisition& a) {
  if (std::holds_alternative<StartRun>(r)) {
    if (a.running) return "refused: a run is in progress";
    a.running = true;
    a.run_name = std::get<StartRun>(r).run_name;
    return "started " + a.run_name;
  }
  if (std::holds_alternative<StopRun>(r)) {
    if (!a.running) return "refused: no run in progress";
    a.running = false;
    return "stopped " + a.run_name;
  }
  if (std::holds_alternative<GetStatus>(r)) return a.running ? "running " + a.run_name : "idle";
  return "unknown request";  // TODO: SetThreshold was added later and nobody noticed
}

inline std::string describe(const Request& /*r*/) { return ""; }  // TODO

}  // namespace ex
