# Exercise F6.1 (E): A registry of sources

**Goal.** The configuration's `source.type` names the source of events. The starter builds it
with a chain of `if`s that must be edited for every new source, and a misspelled type silently
becomes a simulation. Turn `SourceRegistry` into a registry of factories: each type is added
once with a function that builds it, and an unknown type is an error that lists the known ones.

**Time.** 45 minutes.

**Acceptance tests** (`tests/test_registry.cpp`):
- the two standard types are built from their options;
- `"simulatd"` is an error, `unknown source type 'simulatd'; known: file, simulated`, and no
  source;
- a missing option is an error;
- a test adds its own type without editing the registry, and a type cannot be added twice.

**Hint.** A `std::map<std::string, std::function<Created(const SourceConfig&)>>` is the whole
registry. A sorted map also gives the error message its order.
