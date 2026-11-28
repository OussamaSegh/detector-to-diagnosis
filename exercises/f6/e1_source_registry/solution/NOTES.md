# Notes on the solution

**Factory and registry.** A factory is a function that builds an object of a type the caller
does not name. A registry maps names to factories, so the code that reads the configuration
never changes when a source is added: the new source registers itself (open for extension,
closed for modification).

**No silent default.** The starter's fallback turned a typing mistake into a simulated run, with
data that looks real. On a medical device that is a hazard, not a convenience. An unknown name is
an error, and the error says what would have been accepted.

**No global registry.** The registry is an object that `main` builds and passes down, not a
singleton that each source fills from a static initializer. A test makes its own, adds a test
source and throws it away. Static self-registration across translation units also depends on
the order of static initialization and on the linker keeping object files nobody references.

**MiniDAQ's choice.** `make_default_detector` in `minidaq/src/control/adapters.cpp` is an `if`
chain over two types, because there are two, the configuration validates the name first, and
the product build must not contain the simulator at all (`#if MINIDAQ_WITH_SIMULATOR`). A
registry pays off when the set of types grows or comes from plug-ins.
