```{=latex}
\setcounter{chapter}{5}
\renewcommand{\thechapter}{F\arabic{chapter}}
\renewcommand{\theHchapter}{F\arabic{chapter}}
```

# Design patterns in modern C++ {#chf6}

::: box-why
A design pattern names a solution that keeps coming back: "the sink is an adapter", "the bus is
an observer". The name lets a team discuss a design in a sentence, and a reviewer recognize a
known trap. C++ gives most patterns three forms (inheritance, templates, and `std::function` or
`std::variant`), each with a measurable cost. This chapter teaches the patterns in code, with
those costs and the MiniDAQ code that uses each. Appendix A takes them to the architecture.
:::

**A day in the life.** A control client subscribes to state changes, receives "running", and
unsubscribes from inside its callback. The server stops answering, with no crash and no log. The
event bus held its mutex while calling the client, and the client's `unsubscribe` waited for the
same mutex, on the same thread, forever. The bus was an observer, written with the one mistake the
pattern is known for. You will audit it in Exercise F6.4.

**Before you start.** Chapters F1, F2 and F5: classes, virtual functions, templates and concepts,
lambdas, `std::variant`, mutexes. Reading: about 4 hours. Exercises: 3 hours 30 minutes. Reading
MiniDAQ: 45 minutes.

## Why patterns, and when not

A pattern is worth its cost when what it makes easy actually changes. A strategy object for a
rule unchanged in ten years is an indirection every reader follows for nothing. The SOLID
principles say what "easy to change" means, each with a failure that shows why:

- **Single responsibility.** A class has one reason to change. Counterexample: a `Run` class that
  decodes packets, writes files and formats the status page, so a status-page change retests the
  decoder.
- **Open for extension, closed for modification.** New behavior is new code, not edited code.
  Counterexample: an `if (type == ...)` chain that every new source type edits (Exercise F6.1).
- **Liskov substitution.** A derived class can stand wherever its base is used. Counterexample: a
  `ReadOnlySink` whose `write` throws, a case no caller of `Sink` knew about.
- **Interface segregation.** Clients depend only on what they call. Counterexample: a `Hardware`
  interface of forty functions, so a temperature-sensor test double must implement the
  high-voltage ramp.
- **Dependency inversion.** High-level code depends on interfaces it owns, and the details
  implement them. MiniDAQ's acquisition service declares `DetectorPort` and `CoincidenceSinkPort`;
  the UDP receiver and the list-mode sink implement them (Chapter 6, Appendix A).

## The three mechanisms behind every pattern

Almost every pattern here is one idea, *the caller does not name the code it calls*, built with
one of three language mechanisms. Most catalog entries below name a use of one of them.

**An interface with virtual functions.** The caller holds a base-class pointer or reference, and
the object decides at run time which function runs (Chapter F1). The set of implementations is
*open*: anyone can add a class later, without touching the caller. The price is an indirect call,
and objects that usually live on the heap behind a `std::unique_ptr`.

**A template parameter.** The caller is a template, compiled separately for each type. The call is
direct and can be inlined, so it costs nothing at run time. The choice is fixed at compile time,
the code lives in a header, and a concept (Chapter F2) says what the type must provide.

**A value that holds one of several things.** `std::variant<A, B, C>` holds one of a *closed* list
of types, and `std::visit` calls the right function for it. `std::function` holds any callable of
one signature. Both are ordinary values: copied, stored and queued, with no base class.

| | Chosen | New cases are added by | The compiler checks every case | Typical cost |
|---|---|---|---|---|
| Virtual interface | at run time | a new class, anywhere | no | an indirect call |
| Template parameter | at compile time | a new type, anywhere | when the template is used | none |
| `std::variant` | at run time | editing the list of types | yes, in every `std::visit` | a branch on the index |
| `std::function` | at run time | any callable | no | an indirect call that is not inlined |

The second and third columns are the real choice. If plug-ins or test doubles must be added
without editing the caller, the set is open: use an interface, or a template when the type is
known at compile time. If a specification fixes the set (a protocol's request types, a machine's
states), it is closed: use a variant or an enum, and let the compiler find every place a new case
must be handled.

### Dependency inversion, before and after

The rest of the book leans on the last principle most, so here it is in code. Before:

```cpp
class AcquisitionService {
 public:
  void run() {
    UdpReceiver rx{"0.0.0.0", 5000};          // the service names the detail it uses
    ListModeFile out{"/var/lib/minidaq/run.mdql"};
    while (auto words = rx.receive()) out.write(sort(*words));
  }
};
```

A test of `run` needs a network port, a packet sender and a writable directory, and cannot make
the receiver fail on the third call. After:

```cpp
class DetectorPort {                            // owned by the service: what it needs
 public:
  virtual ~DetectorPort() = default;
  virtual std::optional<Words> receive() = 0;
};
class CoincidenceSinkPort {
 public:
  virtual ~CoincidenceSinkPort() = default;
  virtual void write(std::span<const Coincidence> batch) = 0;
};

class AcquisitionService {
 public:
  AcquisitionService(DetectorPort& in, CoincidenceSinkPort& out) : in_{in}, out_{out} {}
  void run() { while (auto words = in_.receive()) out_.write(sort(*words)); }
 private:
  DetectorPort& in_;
  CoincidenceSinkPort& out_;
};
```

The service now depends on two small interfaces that say what *it* needs, in its own words.
`UdpReceiver` and `ListModeFile` implement them, and only `main` knows both sides. The dependency
has turned round: low-level code depends on an interface the high-level code owns. A test hands
in a `DetectorPort` that returns three batches and then fails, and a sink that records what it
got. It runs in a millisecond, with no socket and no disk. Every pattern under "Structure" is a
way of standing behind such a port.

## Creating objects

### Factory and registry

A *factory* builds an object of a type the caller does not name, behind an interface. A
*registry* maps names to factories, so the code that reads `source.type` never changes when a
source is added:

```{.cpp include="exercises/f6/e1_source_registry/solution/registry.hpp" snippet="registry"}
```

Two decisions matter more than the pattern. An unknown name is an error that lists the known
ones; a silent default would turn a typo into a simulated run with real-looking data. And `main`
builds the registry and passes it down, not a global, so a test can make its own.

### Builder

A *builder* assembles an object with many optional parts that must be valid when finished. A
configuration is the usual case: set the fields in any order, then `build()` checks them together
and returns the object or the errors. C++20's designated initializers cover simple cases without
a builder:

```cpp
const SorterConfig cfg{.window = Picoseconds{4'000}, .delay = Picoseconds{100'000}};
```

A builder earns its class when validation crosses fields (a delay well above the window) or the
object is immutable once built. MiniDAQ's configuration reader plays that role: it collects every
error with its JSON path, and returns a configuration only when there is none (Chapter 6).

The shape of one, for a time window whose two fields must agree:

```cpp
class WindowBuilder {
 public:
  WindowBuilder& window(Picoseconds w) { window_ = w; return *this; }   // returns itself,
  WindowBuilder& delay(Picoseconds d) { delay_ = d; return *this; }     // so calls chain
  std::expected<SorterConfig, std::vector<std::string>> build() const {
    std::vector<std::string> errors;
    if (!window_) errors.push_back("window is required");
    if (window_ && *window_ <= Picoseconds{0}) errors.push_back("window must be positive");
    if (window_ && delay_ && *delay_ < 4 * *window_)
      errors.push_back("delay must be at least four windows");
    if (!errors.empty()) return std::unexpected{std::move(errors)};
    return SorterConfig{.window = *window_, .delay = delay_.value_or(25 * *window_)};
  }
 private:
  std::optional<Picoseconds> window_, delay_;
};

auto cfg = WindowBuilder{}.window(Picoseconds{4'000}).delay(Picoseconds{100'000}).build();
```

Three properties make it worth a class. A `SorterConfig` that exists is valid, so no later code
checks it again. Every error is reported at once, which helps whoever corrects the file by hand.
And a missing field's default is computed in one place, from the other fields.

### Why not a singleton

A singleton is a class with exactly one instance, reached from anywhere through a static function.
It behaves like a global variable. Every caller of `Config::instance()` has a hidden input that a
test cannot change, tests in one process share its state, and its construction order against
other statics is undefined across translation units. Pass the object as a parameter instead.
MiniDAQ has no singleton; the closest is Chapter 21's process-wide crash handler, forced by the
signal interface.

The difference shows in the first test:

```cpp
bool in_window(const Single& a, const Single& b) {            // hidden input
  return b.time - a.time <= Config::instance().window();
}
bool in_window(const Single& a, const Single& b, Picoseconds window) {   // stated input
  return b.time - a.time <= window;
}
```

A test of the second passes three values and checks a boolean. A test of the first must set and
then restore a global configuration, and cannot run in parallel with a test that wants another
window. The second's signature also tells the truth about what the function depends on.

## Structure

### Adapter: ports and adapters

An *adapter* makes an existing thing fit an interface it was not written for. MiniDAQ's
`DetectorPort` is what the acquisition needs ("give me words"). The UDP receiver, the simulator
and a file replay adapt a socket, a generator and a file to it, and
`minidaq/src/control/adapters.cpp` picks one from the configuration. Ports and adapters let every
MiniDAQ test run without hardware (Chapter 18).

### Decorator

A *decorator* wraps an object in the same interface and adds behavior: a sink that counts and
forwards, a source that records every batch for later replay. Decorators stack, each doing one
thing:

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
`.cpp`, held by a `std::unique_ptr` in the header. Includers no longer recompile when the private
members change, and a shared library can change its implementation without breaking the *binary*
interface (Chapter F3). It costs one allocation per object and one indirection per call. Declare
the destructor in the header and define it in the `.cpp`, where the struct is complete.

```cpp
// recorder.hpp: all that callers see
class Recorder {
 public:
  explicit Recorder(std::filesystem::path dir);
  ~Recorder();                                   // declared here, defined in the .cpp
  Recorder(Recorder&&) noexcept;
  Recorder& operator=(Recorder&&) noexcept;
  void record(std::span<const std::uint64_t> words);
 private:
  struct Impl;                                   // only declared: its members are not here
  std::unique_ptr<Impl> impl_;
};

// recorder.cpp: where Impl is complete
struct Recorder::Impl {
  std::filesystem::path dir;
  std::ofstream file;
  std::uint64_t written = 0;
};
Recorder::Recorder(std::filesystem::path dir) : impl_{std::make_unique<Impl>(std::move(dir))} {}
Recorder::~Recorder() = default;
Recorder::Recorder(Recorder&&) noexcept = default;
Recorder& Recorder::operator=(Recorder&&) noexcept = default;
void Recorder::record(std::span<const std::uint64_t> words) { impl_->written += words.size(); }
```

The header does not include `<fstream>`, and adding a member to `Impl` recompiles one file. A
compiler-generated destructor would be generated in every includer, where `Impl` is incomplete.
The resulting error about `std::unique_ptr` and an incomplete type is everyone's first encounter
with this pattern.

### Composite

A *composite* treats a group like one element: a detector holds modules, a module blocks, a block
crystals, and "count the dead channels" works on any level. In C++ it is a class holding children
of its own interface, or a tree of values with a recursive function. MiniDAQ's geometry is plain
arrays and index arithmetic, because the tree never changes during a run and per-event code must
not chase pointers.

## Behavior

### Strategy, three ways, measured

A *strategy* is an exchangeable rule: the coincidence window decides whether two singles pair,
and the pairing loop does not care how. It has three forms:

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

The virtual form is close to the template because GCC sees the one implementation behind the
pointer. At 70 million singles per second, 1 ns per single is 7 % of a core, so the form matters
in the per-event loop and nowhere else. MiniDAQ's sorter goes further: its window modes and
multiples policies are a closed set, so they are enums and a `switch` the compiler checks.

### Observer

An *observer* subscribes to another object's events without the source knowing it. The source
keeps a list of callbacks and calls them. One rule binds every implementation: **do not call the
observers while holding your own lock.** An observer may call back, and a callback is unknown
code that may block or lock. Copy the list under the lock, release it, then call. MiniDAQ's state
machine learned this the hard way (Chapter 6); its listener now runs outside the state lock, in
transition order kept by a ticket.

### Command

A *command* turns a request into an object that can be queued, logged, sent, checked for
permission and undone. MiniDAQ's control requests are commands: each JSON line is parsed into a
request object, checked against the client's role, applied, and written to the audit trail with
its result (Chapter 17). Only a request that is a value makes the audit trail and the permission
check possible.

### State

The *state* pattern gives each state an object that decides what an event does. For a small,
fixed machine a *table* is clearer. MiniDAQ's acquisition states and events are two enums, and
`transitions` in `minidaq/include/minidaq/control/acquisition_state.hpp` is a `constexpr` array of
(state, event, next state) rows that tests, documentation and diagram all read. An event with no
row is an illegal transition, reported with both names. A state class hierarchy pays off only
when each state has much behavior of its own.

The table form for a machine with three states:

```cpp
enum class State { idle, running, fault };
enum class Event { start, stop, error, reset };
struct Row { State from; Event on; State to; };

inline constexpr std::array rows{
    Row{State::idle, Event::start, State::running},
    Row{State::running, Event::stop, State::idle},
    Row{State::idle, Event::error, State::fault},
    Row{State::running, Event::error, State::fault},
    Row{State::fault, Event::reset, State::idle},
};

constexpr std::optional<State> next(State s, Event e) {
  for (const Row& r : rows)
    if (r.from == s && r.on == e) return r.to;
  return std::nullopt;                         // no row: the event is illegal in this state
}
static_assert(next(State::fault, Event::start) == std::nullopt);   // checked by the compiler
```

Everything the machine may do is five lines, reviewable against a diagram; everything else is
refused in one place. The `static_assert` is a requirement ("a faulted system does not start")
checked at every build. The alternative grows by itself in most code bases: a `bool running_`, a
`bool faulted_`, and `if`s everywhere deciding what the combination means, including
`running_ && faulted_`, which nobody intended.

### Template method and CRTP

A *template method* is a base-class function that fixes an algorithm's steps and calls virtual
functions for the ones that vary: `run()` calls `open()`, `process()` and `close()`. The
*curiously recurring template pattern* does it at compile time: the base, a template on the
derived class, calls it through `static_cast<Derived&>(*this)`. C++23's *deducing this*
(`this auto& self`) needs no template parameter. Use the virtual form when the derived class is
chosen at run time, and CRTP for a hot loop with a known type.

The three side by side, for a source whose `run` fixes the steps and whose `read_block` varies:

```cpp
class Source {                                   // 1. template method: a virtual step
 public:
  virtual ~Source() = default;
  void run() { open(); while (read_block()) {} close(); }
 private:
  virtual void open() {}
  virtual bool read_block() = 0;
  virtual void close() {}
};

template <class Derived>
class SourceBase {                               // 2. CRTP: the step is found at compile time
 public:
  void run() { while (static_cast<Derived&>(*this).read_block()) {} }
};
class FileSource : public SourceBase<FileSource> {
 public:
  bool read_block();
};

class AnySource {                                // 3. deducing this, C++23
 public:
  void run(this auto& self) { while (self.read_block()) {} }
};
class ReplaySource : public AnySource {
 public:
  bool read_block();
};
```

In the first, a derived class cannot change `run` (not virtual), and nobody outside can call the
steps (private): the base keeps control of the order, the point of the pattern. In the second and
third, `read_block` can be inlined, but there is no common base type: a `FileSource` and a
`ReplaySource` cannot share a container without one of the first section's mechanisms.

### Visitor with `std::variant`

The classic *visitor* adds an operation to a closed hierarchy through an `accept` function in
every class. `std::variant` and `std::visit` do the same on a closed set of plain types, and the
compiler checks that every alternative is handled:

```{.cpp include="exercises/f6/e3_visitor_requests/solution/requests.hpp" snippet="overloaded"}
```

```{.cpp include="exercises/f6/e3_visitor_requests/solution/requests.hpp" snippet="handle"}
```

Add a fifth request type to the variant and every `visit` that does not handle it stops
compiling. A chain of `std::holds_alternative` compiles on and answers "unknown request".

### Null object

A *null object* implements an interface by doing nothing, so callers need no `if (ptr)`. For
`"type": "none"` in MiniDAQ's output section, the service gets a `CountingSink` that counts and
discards coincidences, instead of a null pointer checked on every batch. The pattern is wrong
when "nothing" must be noticed: a null *logger* in a regulated system hides the evidence.

::: box-mistakes
- Calling observers, listeners or any callback while holding a lock.
- A factory with a silent default for an unknown name.
- A singleton for "the configuration", which every test then shares.
- A strategy object for a rule that never varies.
- A virtual function in the per-event loop when the type is known at compile time.
:::

## C++ idioms

### RAII and scope guards

A *scope guard* is RAII (Chapter F1) for an action: a lambda that runs when the scope ends, unless
dismissed. It undoes a half-finished step when a later step throws:

```cpp
auto remove_part = scope_exit{[&] { std::filesystem::remove(part); }};
write_all(fd, data);
rename_no_replace(part, final_name);
remove_part.release();  // done: keep the file
```

The Library Fundamentals TS has `std::experimental::scope_exit`, but C++23 does not, so a project
writes its own ten-line class:

```cpp
template <class F>
class scope_exit {
 public:
  explicit scope_exit(F f) : f_{std::move(f)} {}
  ~scope_exit() { if (armed_) f_(); }            // f_ must not throw: this is a destructor
  void release() noexcept { armed_ = false; }
  scope_exit(const scope_exit&) = delete;
  scope_exit& operator=(const scope_exit&) = delete;
 private:
  F f_;
  bool armed_ = true;
};
```

Without it, the function needs a `try` and `catch` that removes the file and rethrows, plus a
second removal where `rename_no_replace` returns an error. The guard states the cleanup once,
next to the step that needs it, and every way out runs it.

### Type erasure, written from zero

`std::function` holds any callable of one signature, without a common base class. That is *type
erasure*: a small interface (concept) and a template implementation (model) hidden inside a value
type.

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

Any type with a `write` member fits, and none inherits from anything. The virtual call is still
inside; the gain is that the user's types stay plain values.

### Policy-based design and concepts instead of tag dispatch

A *policy* is a template parameter that supplies one decision: `BoundedQueue<T, BlockWhenFull>` or
`BoundedQueue<T, DropWhenFull>`. It is the strategy pattern at compile time, and a concept says what
a policy must provide, with an error at the call. *Tag dispatch* once chose an overload by an empty
tag type (`std::random_access_iterator_tag`); a `requires` clause or `if constexpr` now says it
directly.

## When a pattern is wanted, and when it is not

A beginner fresh from the catalog sees patterns everywhere. Better to wait for one of three signs
in existing code:

1. **The same `switch` or `if` chain appears in several functions.** One branch on `source.type`
   is fine. Three places edited together when a type is added are a registry or a variant waiting
   to be written: the third is the one that gets forgotten.
2. **A test needs something it cannot have.** If testing a class needs a socket, a clock, a disk
   that fills or a device, the class names a detail it should receive through a port. The test
   is the interface's second user, and usually its reason to exist.
3. **A change in one module forces changes in unrelated ones.** The status page changes and the
   decoder is retested: a responsibility is misplaced, or a header shows too much (pimpl).

And three signs that a pattern should come out again:

- an interface with one implementation and no test double, after a year;
- a factory that is called from one place with a constant argument;
- a reader who must open five files to find the code that does the work.

In a regulated project each abstraction has a second cost: the architecture document describes
it and a reviewer verifies it. MiniDAQ's hot path has almost none, and its control plane has a
handful of ports, each there because a test or a second adapter needed it.

## Concurrency patterns

The previous chapters built each of these. By name, with where MiniDAQ uses them:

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

**Exercise F6.1 (E): A registry of sources.** *Goal:* replace a chain of `if`s with a silent default
by a registry of factories, with an error that lists the known types for an unknown one. *Time:* 45
minutes. The starter, the acceptance tests and the hints are in `exercises/f6/e1_source_registry/`.

**Exercise F6.2 (M): One strategy, three ways, measured.** *Goal:* write the coincidence window as a
virtual interface, a template parameter and a `std::function`, check that they agree, and benchmark
them. *Time:* 60 minutes. The starter, the acceptance tests and the hints are in
`exercises/f6/e2_strategy_three_ways/`.

**Exercise F6.3 (M): A visitor over control requests.** *Goal:* replace a `holds_alternative` chain
that forgot one request type with `std::visit` and an overload set, and add a second visitor for the
audit trail. *Time:* 45 minutes. The starter, the acceptance tests and the hints are in
`exercises/f6/e3_visitor_requests/`.

**Exercise F6.4 (A): An observer that calls back under its own lock.** *Goal:* audit a recorded
event bus that holds its mutex while calling subscribers, write the findings in `REVIEW.md` and fix
it. *Time:* 45 minutes. The starter, the acceptance tests and the hints are in
`exercises/f6/e4_audit_observer_lock/`.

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
