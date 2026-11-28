// Exercise F6.1, solution: a registry of event sources, chosen by the configuration's source.type.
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

// [snippet:registry]
class SourceRegistry {
 public:
  using Factory = std::function<Created(const SourceConfig&)>;

  // Adds a type. Returns false, and changes nothing, if the name is taken.
  bool add(std::string type, Factory make) {
    return factories_.try_emplace(std::move(type), std::move(make)).second;
  }

  // Makes the source the configuration names. An unknown type is an error that lists the known
  // ones: never a silent default.
  [[nodiscard]] Created create(const SourceConfig& cfg) const {
    const auto it = factories_.find(cfg.type);
    if (it == factories_.end()) {
      std::string known;
      for (const auto& [name, make] : factories_) known += (known.empty() ? "" : ", ") + name;
      return {nullptr, "unknown source type '" + cfg.type + "'; known: " + known};
    }
    return it->second(cfg);
  }

 private:
  std::map<std::string, Factory> factories_;  // sorted, so the error lists them in order
};
// [/snippet:registry]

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

inline SourceRegistry standard_sources() {
  SourceRegistry r;
  r.add("simulated", [](const SourceConfig& c) -> Created {
    const auto it = c.options.find("rate_hz");
    if (it == c.options.end()) return {nullptr, "simulated source: rate_hz is missing"};
    return {std::make_unique<SimulatedSource>(std::stod(it->second)), {}};
  });
  r.add("file", [](const SourceConfig& c) -> Created {
    const auto it = c.options.find("path");
    if (it == c.options.end()) return {nullptr, "file source: path is missing"};
    return {std::make_unique<FileSource>(it->second), {}};
  });
  return r;
}

}  // namespace ex
