#include <gtest/gtest.h>

#include <memory>
#include <string>

#include "registry.hpp"

using ex::Created;
using ex::SourceConfig;

TEST(SourceRegistry, MakesTheTypesItKnows) {
  const auto r = ex::standard_sources();
  const Created sim = r.create({"simulated", {{"rate_hz", "2000"}}});
  ASSERT_NE(sim.source, nullptr) << sim.error;
  EXPECT_EQ(sim.source->describe(), "simulated at 2000 Hz");
  const Created file = r.create({"file", {{"path", "run-1.mdql"}}});
  ASSERT_NE(file.source, nullptr) << file.error;
  EXPECT_EQ(file.source->describe(), "replay of run-1.mdql");
}

TEST(SourceRegistry, AnUnknownTypeIsAnErrorThatListsTheKnownOnes) {
  const auto r = ex::standard_sources();
  const Created c = r.create({"simulatd", {{"rate_hz", "2000"}}});  // a typing mistake
  EXPECT_EQ(c.source, nullptr) << "an unknown type must not become a simulation";
  EXPECT_EQ(c.error, "unknown source type 'simulatd'; known: file, simulated");
}

TEST(SourceRegistry, AMissingOptionIsAnError) {
  const auto r = ex::standard_sources();
  const Created c = r.create({"simulated", {}});
  EXPECT_EQ(c.source, nullptr);
  EXPECT_EQ(c.error, "simulated source: rate_hz is missing");
}

namespace {
class TestSource final : public ex::Source {
 public:
  [[nodiscard]] std::string describe() const override { return "test pattern"; }
};
}  // namespace

TEST(SourceRegistry, ANewTypeIsAddedWithoutEditingTheRegistry) {
  auto r = ex::standard_sources();
  EXPECT_TRUE(r.add(
      "test", [](const SourceConfig&) -> Created { return {std::make_unique<TestSource>(), {}}; }));
  const Created c = r.create({"test", {}});
  ASSERT_NE(c.source, nullptr) << c.error;
  EXPECT_EQ(c.source->describe(), "test pattern");
}

TEST(SourceRegistry, ATypeCannotBeRegisteredTwice) {
  auto r = ex::standard_sources();
  EXPECT_FALSE(r.add("file", [](const SourceConfig&) -> Created { return {nullptr, "second"}; }));
  EXPECT_NE(r.create({"file", {{"path", "a"}}}).source, nullptr);  // the first one is kept
}
