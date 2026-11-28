// Exercise F6.1, starter: event sources, chosen by the configuration's source.type.
//
// TODO: create() is a chain of ifs that must be edited for every new source, and an unknown type
// silently becomes a simulation. Turn it into a registry of factories (see README.md).
#pragma once

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <utility>

namespace ex {

// What the configuration says about the source: its type and its options, as text.
struct SourceConfig {
  std::string type;
  std::map<std::string, std::string> options;
};

// The interface every source implements (the port of Chapter 6).
class Source {
 public:
  virtual ~Source() = default;
  [[nodiscard]] virtual std::string describe() const = 0;
};

// A source, or the reason there is none. Exactly one of the two is set.
struct Created {
  std::unique_ptr<Source> source;
  std::string error;
};

class SourceRegistry {
 public:
  using Factory = std::function<Created(const SourceConfig&)>;

  // Adds a type. Returns false, and changes nothing, if the name is taken.
  bool add(std::string /*type*/, Factory /*make*/) { return false; }  // TODO

  // Makes the source the configuration names.
  [[nodiscard]] Created create(const SourceConfig& cfg) const;
};

// Two sources and the registry that knows them, as the server builds it at start-up.
class SimulatedSource final : public Source {
 public:
  explicit SimulatedSource(double rate_hz) : rate_hz_{rate_hz} {}
  [[nodiscard]] std::string describe() const override {
    return "simulated at " + std::to_string(static_cast<long>(rate_hz_)) + " Hz";
  }

 private:
  double rate_hz_;
};

class FileSource final : public Source {
 public:
  explicit FileSource(std::string path) : path_{std::move(path)} {}
  [[nodiscard]] std::string describe() const override { return "replay of " + path_; }

 private:
  std::string path_;
};

inline Created SourceRegistry::create(const SourceConfig& cfg) const {
  if (cfg.type == "file") {
    const auto it = cfg.options.find("path");
    if (it == cfg.options.end()) return {nullptr, "file source: path is missing"};
    return {std::make_unique<FileSource>(it->second), {}};
  }
  // TODO: every other type, also a misspelled one, ends up here
  const auto it = cfg.options.find("rate_hz");
  return {
      std::make_unique<SimulatedSource>(it == cfg.options.end() ? 1000.0 : std::stod(it->second)),
      {}};
}

inline SourceRegistry standard_sources() { return SourceRegistry{}; }

}  // namespace ex
