```{=latex}
\setcounter{chapter}{5}
\renewcommand{\thechapter}{F\arabic{chapter}}
\renewcommand{\theHchapter}{F\arabic{chapter}}
```

# Design patterns in modern C++ {#chf6}

::: box-why
A design pattern is a name for a solution that keeps coming back: "the sink is an adapter",
"make the window a strategy", "the bus is an observer". The name lets a team discuss a design in
a sentence, and a reviewer recognize a known trap. C++ gives most patterns three forms, with
inheritance, with templates and with `std::function` or `std::variant`, and each form has a cost
you can measure. This chapter teaches the patterns at the level of code, with those costs, and
the MiniDAQ code that uses each one or the reason it does not. Appendix A takes the same ideas
to the level of the architecture.
:::

**A day in the life.** A client of the control server subscribes to state changes, receives
"running", and unsubscribes from inside its callback because it wanted only that one event. The
server stops answering. Nothing crashed and nothing was logged: the event bus held its mutex
while it called the client, and the client's `unsubscribe` waited for the same mutex, on the
same thread, forever. The bus was an observer, a pattern everybody knows, written with the
one mistake the pattern is known for. You will audit it in Exercise F6.4.

## Learning objectives {.unnumbered}

After this chapter you can:

1. Explain the SOLID principles with a counterexample each, and say when a pattern is not worth
   its indirection.
2. Create objects with a factory, a registry and a builder, and explain why a singleton makes a
   system hard to test.
3. Use adapter, decorator, pimpl and composite to shape interfaces.
4. Implement strategy, observer, command, state, template method, visitor and null object, and
   choose between inheritance, templates, `std::function` and `std::variant` by their measured
   cost.
5. Write RAII scope guards, type erasure from zero, policy-based classes and CRTP, and replace
   tag dispatch with concepts.
6. Name the concurrency patterns of Chapter F5 and F4 and say where MiniDAQ uses each.

## Prerequisites and estimated time {.unnumbered}

Chapters F1, F2 and F5: classes, virtual functions, templates and concepts, lambdas,
`std::variant`, mutexes. Reading: about 3 hours. Exercises: 3 hours 30 minutes. Reading MiniDAQ:
45 minutes.

## Why patterns, and when not

A pattern is worth its cost when the thing it makes easy is a thing that actually changes. A
strategy object for a rule that has had one form for ten years is an indirection every reader
must follow, for nothing. The SOLID principles say what "easy to change" means, and each has a
failure that shows why.

- **Single responsibility.** A class has one reason to change. The counterexample: a `Run` class
  that decodes packets, writes files and formats the status page; a change to the status page
  retests the decoder.
- **Open for extension, closed for modification.** New behavior is added by adding code, not by
  editing working code. The counterexample: a chain of `if (type == ...)` that every new source
  type edits (Exercise F6.1).
- **Liskov substitution.** A derived class can stand wherever its base is used. The
  counterexample: a `ReadOnlySink` derived from `Sink` whose `write` throws; every caller of
  `Sink` now has a case it did not know about.
- **Interface segregation.** Clients depend only on what they call. The counterexample: one
  `Hardware` interface with forty functions, so a test double of the temperature sensor must
  implement the high-voltage ramp.
- **Dependency inversion.** High-level code depends on interfaces it owns; the details implement
  them. MiniDAQ's acquisition service depends on `DetectorPort` and `CoincidenceSinkPort`, which
  it declares; the UDP receiver and the list-mode sink implement them (Chapter 6, Appendix A).

## Creating objects

### Factory and registry

A *factory* builds an object of a type the caller does not name, behind an interface. A
*registry* maps names to factories, so that the code that reads the configuration's
`source.type` never changes when a source is added:

```{.cpp include="exercises/f6/e1_source_registry/solution/registry.hpp" snippet="registry"}
```

Two decisions in that listing matter more than the pattern. An unknown name is an error that
lists the known ones: never a silent default, which would turn a typing mistake into a simulated
run with real-looking data. And the registry is an object that `main` builds and passes down,
not a global, so a test can make its own.

### Builder

A *builder* assembles an object that has many optional parts and must be valid when it is
finished. A configuration is the usual case: set the fields in any order, then `build()` checks
them together and returns the object or the list of errors. C++20's designated initializers
cover the simple cases without a builder class:

```cpp
const SorterConfig cfg{.window = Picoseconds{4'000}, .delay = Picoseconds{100'000}};
```

A builder earns its class when validation crosses fields (a delay well above the window) or when
the object is immutable once built. MiniDAQ's configuration reader plays that role: it reads the
whole document, collects every error with its JSON path, and returns a configuration only when
there is none (Chapter 6).

### Why not a singleton

A singleton is a class with exactly one instance, reached from anywhere through a static
function. It looks like a convenience and behaves like a global variable. Every function that
calls `Config::instance()` has a hidden input, so a test cannot give it a different
configuration; tests that run in one process share its state; and its construction order against
other statics is not defined across translation units. Pass the object as a parameter instead.
MiniDAQ has no singleton; the closest it comes is the process-wide crash handler of Chapter 21,
which the operating system's signal interface forces on it.

## Structure

### Adapter: ports and adapters

An *adapter* makes an existing thing fit an interface it was not written for. MiniDAQ's
`DetectorPort` is the interface the acquisition needs ("give me words"); the UDP receiver, the
simulator and a file replay are adapters that make a socket, a generator and a file fit it.
`minidaq/src/control/adapters.cpp` builds the right one from the configuration. Ports and
adapters are why every MiniDAQ test can run without hardware (Chapter 18).

### Decorator

A *decorator* wraps an object with the same interface and adds behavior: a sink that counts what
passes through and forwards it, a source that records every batch to a file for later replay.
Decorators stack, and each does one thing:

```cpp
class MeteredSink final : public CoincidenceSinkPort {
 public:
  explicit MeteredSink(std::unique_ptr<CoincidenceSinkPort> inner) : inner_{std::move(inner)} {}
  void write(std::span<const Coincidence> batch) override {
    n_ += batch.size();
    inner_->write(batch);
  }
  // ... the rest of the interface forwards to inner_
 private:
  std::unique_ptr<CoincidenceSinkPort> inner_;
  std::size_t n_ = 0;
};
```

### Pimpl and the stable ABI

*Pointer to implementation* moves a class's private members into a struct defined only in the
`.cpp`, and keeps a `std::unique_ptr` to it in the header. Code that includes the header no longer
recompiles when the private members change, and a shared library can change its implementation
without breaking the *binary* interface (the layout that compiled callers rely on, Chapter F3).
The costs are one allocation per object and one indirection per call; the destructor must be
declared in the header and defined in the `.cpp`, where the struct is complete.

### Composite

A *composite* treats a group like one element: a detector is made of modules, a module of
blocks, a block of crystals, and "count the dead channels" works on any level. In C++ it is a
class that holds children of its own interface, or simply a tree of values with a recursive
function. MiniDAQ's geometry is the second kind: plain arrays and index arithmetic, because the
tree never changes during a run and the per-event code must not chase pointers.

## Behavior

### Strategy, three ways, measured

A *strategy* is an exchangeable rule: the coincidence window decides whether two singles pair,
and the pairing loop does not care how. C++ gives it three forms:

```{.cpp include="exercises/f6/e2_strategy_three_ways/solution/pairing.hpp" snippet="virtual"}
```

```{.cpp include="exercises/f6/e2_strategy_three_ways/solution/pairing.hpp" snippet="template"}
```

```{.cpp include="exercises/f6/e2_strategy_three_ways/solution/pairing.hpp" snippet="function"}
```

| Form | Chosen | Time per million singles | What it costs |
|---|---|---|---|
| Template parameter | at compile time | 0.66 ms | one instantiation per window type, code in headers |
| Virtual interface | at run time | 0.82 ms | an indirect call, unless the compiler devirtualizes |
| `std::function` | at run time | 1.66 ms | an indirect call nothing can inline, maybe an allocation |

Table: The three forms of the window strategy of Exercise F6.2, medians of 5 runs over a
million singles (4-core Xeon at 2.3 GHz, GCC 13, `-O2`).

The virtual form is close to the template here because GCC sees the one implementation behind
the pointer. At 70 million singles per second, 1 ns per single is 7 % of a core, so the form
matters in the per-event loop and nowhere else. MiniDAQ's coincidence sorter goes one step
further: its window modes and multiples policies are a closed set read from the configuration,
so they are enums and a `switch` that the compiler checks for missing cases.

### Observer

An *observer* lets objects subscribe to events of another without the source knowing them. The
source keeps a list of callbacks and calls them when something happens. The pattern has one
rule that every implementation must keep: **do not call the observers while holding your own
lock.** An observer may call back (subscribe, unsubscribe, ask for the state), and a callback is
unknown code that may block or take other locks. Copy the list under the lock, release it, then
call. MiniDAQ's state machine learned this the hard way (Chapter 6): its listener now runs
outside the state lock, in transition order kept by a ticket.

### Command

A *command* turns a request into an object: it can be queued, logged, sent over a network,
checked for permission and undone. MiniDAQ's control requests are commands. Each arrives as a
JSON line, is parsed into a request object, checked against the client's role, applied, and
written to the audit trail with its result (Chapter 17). A request that is a value, not a function
call, is what makes the audit trail and the permission check possible.

### State

The *state* pattern gives each state its own object, and the object decides what an event does.
For a small, fixed machine a *table* is clearer: MiniDAQ's acquisition states and events are two
enums, and `transitions` in `minidaq/include/minidaq/control/acquisition_state.hpp` is a
`constexpr` array of (state, event, next state) rows that the tests, the documentation and the
diagram all read. An event that has no row is an illegal transition, reported with both names. A
state class hierarchy pays off when each state has much behavior of its own.

### Template method and CRTP

A *template method* is a base-class function that fixes the steps of an algorithm and calls
virtual functions for the steps that vary: `run()` calls `open()`, `process()` and `close()`.
The *curiously recurring template pattern* does the same at compile time: the base is a template
on the derived class and calls it through `static_cast<Derived&>(*this)`, with no virtual call.
C++23's *deducing this* (`this auto& self`) gives the same without the template parameter. Use
the virtual form when the derived classes are chosen at run time, and CRTP when the step is in a
hot loop and the type is known.

### Visitor with `std::variant`

The classic *visitor* adds an operation to a closed hierarchy without editing its classes, with an
`accept` function in every class. `std::variant` and `std::visit` give the same on a closed set
of plain types, and the compiler checks that every alternative is handled:

```{.cpp include="exercises/f6/e3_visitor_requests/solution/requests.hpp" snippet="overloaded"}
```

```{.cpp include="exercises/f6/e3_visitor_requests/solution/requests.hpp" snippet="handle"}
```

Add a fifth request type to the variant and every `visit` that does not handle it stops
compiling. A chain of `std::holds_alternative` compiles on and answers "unknown request".

### Null object

A *null object* implements an interface by doing nothing, so that callers need no `if (ptr)`.
MiniDAQ's output section can say `"type": "none"`, and the service then gets a `CountingSink`
that counts the coincidences and discards them, instead of a null pointer checked on every
batch. The pattern is wrong when "nothing" must be noticed: a null *logger* in a regulated system
hides the evidence.

::: box-mistakes
- Calling observers, listeners or any callback while holding a lock.
- A factory with a silent default for an unknown name.
- A singleton for "the configuration", which every test then shares.
- A strategy object for a rule that never varies.
- A virtual function in the per-event loop when the type is known at compile time.
:::

## C++ idioms

### RAII and scope guards

RAII (Chapter F1) ties a resource to an object's lifetime. A *scope guard* is RAII for an action:
a lambda that runs when the scope ends, unless it is dismissed. It undoes a half-finished step
when a later step throws:

```cpp
auto remove_part = scope_exit{[&] { std::filesystem::remove(part); }};
write_all(fd, data);
rename_no_replace(part, final_name);
remove_part.release();  // done: keep the file
```

The Library Fundamentals TS has `std::experimental::scope_exit`; it is not in C++23, so a project
writes its own ten-line class.

### Type erasure, written from zero

`std::function` holds any callable of one signature, without the callables sharing a base class.
That is *type erasure*: a small interface (concept) and a template implementation (model) hidden
inside a value type.

```cpp
class AnySink {
 public:
  template <class S>
  AnySink(S s) : self_{std::make_unique<Model<S>>(std::move(s))} {}
  void write(std::span<const Coincidence> b) { self_->write(b); }

 private:
  struct Concept {
    virtual ~Concept() = default;
    virtual void write(std::span<const Coincidence>) = 0;
  };
  template <class S>
  struct Model final : Concept {
    explicit Model(S s) : s_{std::move(s)} {}
    void write(std::span<const Coincidence> b) override { s_.write(b); }
    S s_;
  };
  std::unique_ptr<Concept> self_;
};
```

Any type with a `write` member fits, and none of them inherits from anything. The virtual call is
still there, hidden inside; what is gained is that the user's types stay plain values.

### Policy-based design and concepts instead of tag dispatch

A *policy* is a template parameter that supplies one decision: `BoundedQueue<T, BlockWhenFull>`
or `BoundedQueue<T, DropWhenFull>`. It is the strategy pattern at compile time, and C++20 concepts
say what a policy must provide, with an error at the call instead of deep in the template. Before
concepts, *tag dispatch* chose an overload by an empty tag type (`std::random_access_iterator_tag`);
a `requires` clause or `if constexpr` on a concept now says the same directly.

## Concurrency patterns

The previous chapters built each of these. Here they are by name, with where MiniDAQ uses them.

- **Producer-consumer**: a bounded queue between two threads (Chapter F5's `BoundedQueue`;
  MiniDAQ's list-mode sink hands full blocks to its own I/O thread).
- **Pipeline**: a chain of producer-consumer stages, one thread each (the acquisition pipeline:
  source, decode, sort, pair, write).
- **Monitor**: a class whose every function takes its one private mutex (the state machine, the
  sink's counters).
- **Active object**: an object with its own thread and a queue of requests; callers post work and
  go on, and may get a future for the result (the list-mode sink, seen from the pipeline).
- **Reactor**: one thread waits for many descriptors and dispatches to handlers (Chapter F4's
  event loop; the control server's `poll` loop).
- **Thread pool**: fixed workers and a task queue (Chapter F5; reconstruction, not acquisition).
- **Double buffering**: one buffer is filled while the other is read, and they swap (the classic
  form is a display; MiniDAQ's service keeps a previous and a latest latency snapshot and reports
  the interval between them).

::: box-regulated
IEC 62304 asks for a software architecture that identifies the software items and the interfaces
between them, and for segregation where a risk control relies on it. Patterns are how those
interfaces become real code: the ports are the interfaces of the architecture document, the
adapters are the items behind them, and a test double of a port is how each item is verified
alone. A pattern that a design document names should be visible in the code under the same
name, so that a reviewer can check one against the other.
:::

::: box-askteam
Ask which patterns the team's code base names in its design documents, and whether the names in
the code match. Ask how the team decides between a virtual interface and a template in
performance-critical code, and whether anyone has measured it.
:::

## Worked example: an observer, made safe

The event bus of the opening scene:

```cpp
void publish(const std::string& event) {
  const std::lock_guard lock{mu_};
  for (const auto& [id, cb] : subscribers_) cb(event);
}
```

1. **Find the call back.** The specification says a client may unsubscribe from its own
   callback. `unsubscribe` locks `mu_`, which `publish` holds, on the same thread.
2. **Show it without hanging.** In the test, give the bus an error-checking mutex
   (`PTHREAD_MUTEX_ERRORCHECK`): locking it twice returns `EDEADLK` and the test fails at once
   instead of hanging.
3. **Copy, release, call.** Copy the list under the lock (`shared_ptr`s to the callbacks, so the
   copy is cheap and a callback outlives its removal), release the lock, then call each one.
4. **Decide what "unsubscribed" means.** A subscriber removed by an earlier callback of the same
   event should not be called: check again before each call. A callback may still run once after
   `unsubscribe` returned on *another* thread; say so in the interface, or make `unsubscribe`
   wait for running callbacks.
5. **Verify.** The tests unsubscribe from a callback, subscribe from a callback, publish from a
   callback and remove another subscriber mid-event. That is Exercise F6.4.

## Exercises {.unnumbered}

**Exercise F6.1 (E): A registry of sources.** *Goal:* replace a chain of `if`s with a silent
default by a registry of factories, with an error that lists the known types for an unknown one.
*Starter:* `exercises/f6/e1_source_registry/`. *Acceptance:* `tests/test_registry.cpp`,
including a misspelled type and a type a test adds itself. *Time:* 45 minutes.

**Exercise F6.2 (M): One strategy, three ways, measured.** *Goal:* write the coincidence window as
a virtual interface, a template parameter and a `std::function`, check that they agree, and
benchmark them. *Starter:* `exercises/f6/e2_strategy_three_ways/`. *Acceptance:*
`tests/test_pairing.cpp`, and the benchmark `bench_pairing.cpp` run in a release build. *Time:*
60 minutes.

**Exercise F6.3 (M): A visitor over control requests.** *Goal:* replace a `holds_alternative`
chain that forgot one request type with `std::visit` and an overload set, and add a second
visitor for the audit trail. *Starter:* `exercises/f6/e3_visitor_requests/`. *Acceptance:*
`tests/test_requests.cpp`. *Time:* 45 minutes.

**Exercise F6.4 (A): An observer that calls back under its own lock.** *Goal:* audit a recorded
event bus that holds its mutex while calling subscribers, write the findings in `REVIEW.md` and
fix it. *Starter:* `exercises/f6/e4_audit_observer_lock/` (`CHANGE.md` holds the change).
*Acceptance:* `tests/test_event_bus.cpp`, with an error-checking mutex. *Time:* 45 minutes.

## Reading MiniDAQ {.unnumbered}

1. **`minidaq/include/minidaq/control/ports.hpp` and `minidaq/src/control/adapters.cpp`.** List
   the ports and, for each, the adapters that implement it. Read `make_default_detector`: why is
   it an `if` chain and not a registry, and what does the `#if MINIDAQ_WITH_SIMULATOR` guarantee
   about the product build? What does it return for an unknown type?
2. **`minidaq/include/minidaq/control/acquisition_state.hpp`.** Read the `transitions` table and
   `next_state`. Draw the machine from the table alone, then compare your drawing with Chapter
   6's figure. What does `apply` return for an event that has no row?
3. **The state machine's listener**, in the same header and in
   `minidaq/src/control/acquisition_state.cpp`. Which pattern is it? Find where it is called, and
   which lock is held at that moment.
4. **`minidaq/include/minidaq/processing/coincidence_sorter.hpp`.** Find `WindowMode` and
   `MultiplesPolicy`. Why are they enums and not strategy objects?

Then read Appendix A's section on the architecture's ports, and Chapter 6's account of the
state machine.

## Check yourself {.unnumbered}

1. Give a counterexample for the open/closed principle, and the pattern that fixes it.
2. Why must a factory not fall back to a default for an unknown name?
3. What makes a singleton hard to test?
4. What is the difference between an adapter and a decorator?
5. What does pimpl buy, and what does it cost?
6. Name the three forms of a strategy in C++ and the cost of each.
7. What is the rule every observer must follow, and why?
8. Why is a control request better as a command object than as a function call?
9. When is a transition table better than the state pattern?
10. How does `std::visit` with an overload set catch a request type nobody handles?
11. What is type erasure, and where is the virtual call in it?
12. What has replaced tag dispatch?
13. Which concurrency pattern is MiniDAQ's control server, and which is its acquisition?

## Summary {.unnumbered}

- A pattern is a name for a known solution. Use it where the thing it makes easy actually
  changes; SOLID says what "easy to change" means.
- Factories and registries build objects from configuration, with errors for unknown names; a
  builder validates parts together; a singleton is a global variable.
- Adapters fit things to ports, decorators add behavior with the same interface, pimpl hides
  layout, composites treat groups as one.
- Strategy, observer, command, state, template method, visitor and null object each have
  inheritance, template and value forms. Measure the per-event ones; choose the clearest elsewhere.
- Never call back under your own lock.
- RAII, scope guards, type erasure, policies and CRTP are C++'s own patterns; concepts replace tag
  dispatch.

## Further reading {.unnumbered}

- Erich Gamma, Richard Helm, Ralph Johnson and John Vlissides, *Design Patterns*,
  Addison-Wesley, 1994. The catalogue, in C++98 and Smalltalk.
- Klaus Iglberger, *C++ Software Design*, O'Reilly, 2022. The same patterns in modern C++, with
  type erasure and value semantics.
- Fedor G. Pikus, *Hands-On Design Patterns with C++*, 2nd edition, Packt, 2023. The C++ idioms:
  CRTP, policies, scope guards.
- Sean Parent, "Inheritance Is The Base Class of Evil", GoingNative 2013. The talk that made type
  erasure a household idiom.

```{=latex}
\setcounter{chapter}{0}
\renewcommand{\thechapter}{\arabic{chapter}}
\renewcommand{\theHchapter}{\arabic{chapter}}
```
