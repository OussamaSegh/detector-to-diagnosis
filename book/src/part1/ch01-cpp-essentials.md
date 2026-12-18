# C++20/23 essentials for production code {#ch01}

::: box-why
A DAQ team needs C++ that is fast, low-latency and fit for production. The last part is easy to
underrate. A scanner serves for ten years or more, and your DAQ code will be read, changed,
re-verified and audited long after you wrote it. Production C++ makes ownership, error paths and
failure modes obvious to the next engineer and provable to an auditor. This chapter sets the
language baseline every later chapter relies on.
:::

**A day in the life.** It is 8:40 on a Tuesday. A clinical site reports a faint band artifact in
a 40-minute amyloid scan. In the acquisition log, one block's singles rate jumps to about 4.29
billion counts per second for one sample. You know the number: just under 2^32, next to
`UINT32_MAX` (4,294,967,295). Someone computed a rate as `uint32_t current - uint32_t previous`
after a counter reset, and the subtraction wrapped. Reconstruction trusted the rate for its
dead-time correction. Nothing crashed, every test passed, and a patient image was quietly wrong.

This chapter is about code where that kind of mistake is hard to make: types that carry their
units, errors that cannot be ignored, ownership that cannot leak or dangle, and tools that catch
undefined behavior before it reaches a scanner.

**Before you start.** You should be comfortable with C++17: classes, templates, `std::unique_ptr`,
lambdas and the standard containers; Chapters F1 and F2 teach them from the start. You need a Linux
machine (Ubuntu 26.04 or WSL2) with GCC 15, Clang 21, CMake 3.28 or later and Ninja; the repository
README lists the one-line install.

Reading time is about 3 hours. The exercises take 5 to 6 hours and the MiniDAQ milestone about 2
hours.

## Ownership and lifetime

### The intuition

Every object in a C++ program has exactly one owner that decides when it dies. In a DAQ this
decides whether a pipeline runs for eight hours or corrupts memory after forty minutes. Buffers of
singles travel from the network receiver to the decoder, the sorter and the writer. At every
hand-off, the receiver must know its role. Either it now owns the buffer and must free or recycle
it, or it only looks at it and must not keep the pointer after the call.

C++ gives you a tool for each role:

- **Owning types** manage a resource and release it in their destructor: `std::vector`,
  `std::string`, `std::unique_ptr`, `std::shared_ptr`, a file handle class, a lock guard.
  This is [RAII]{.idx key="RAII (resource acquisition is initialization)"} (resource
  acquisition is initialization). The resource lives as long as an object, and the destructor
  runs on every exit path, including early returns and exceptions.
- **Non-owning views** refer to data someone else owns: references, raw pointers used as "maybe
  a reference", `std::span<T>`, `std::string_view`. They are cheap to copy and never free
  anything.

The rule that follows is short. **Owning types live in data members and in local variables.
Views travel through function parameters.** A function that takes `std::span<const Single>`
looks at the singles during the call and forgets them. A function that takes
`std::vector<Single>` by value, or `std::unique_ptr<Buffer>`, takes ownership. A good API lets
you tell which from the signature. Figure [](#fig-ch01-ownership) shows the rule on MiniDAQ's pipeline.

```{.figure #fig-ch01-ownership src="book/figures/tikz/ch01/ownership.tex" caption="Owners and views on MiniDAQ's pipeline. A buffer moves from stage to stage with one owner at a time; a stage that only reads it during a call receives a span and keeps nothing." alt="Four boxes in a row, network receiver, decoder, sorter and writer, joined by arrows labeled move. Below the decoder, the buffer it owns, held by a std::unique_ptr, one owner at a time. Two gray boxes, a histogram and a monitor, point at the buffer with dashed arrows: they receive a std::span and only look during a call. A note says owners live in members and locals, views travel through parameters and are forgotten after the call." width="100%"}
```

### Value semantics and the Rule of 0

The default in modern C++ is [value semantics]{.idx}: a copy is an independent object, and the
object owns all its parts. `std::vector<Single> a = b;` gives two vectors you can change
independently. Value types compose well, are easy to test and cannot be shared by accident across
threads. The C++ Core Guidelines recommend them as the default.

If all your data members already have correct value semantics, so does your class, with no
special member function written. That is the **Rule of 0** (Core Guidelines C.20):

> If you can avoid defining default operations, do.

```cpp
// Rule of 0: no destructor, no copy or move operations declared.
class RunSummary {
 public:
  void add(const Single& s) { energies_.push_back(s.energy); }
 private:
  std::string run_id_;
  std::vector<KeV> energies_;
};
```

The compiler generates the copy and move operations and the destructor, each correct member by
member.

The **Rule of 5** applies when a class directly manages a resource with no RAII wrapper yet: a
file descriptor, an `mmap`ed region, a DMA buffer from a driver. If you write any of the five
special members, think about all five. The classic bug (Exercise 1.2) is a destructor that frees
memory while the generated copy copies the pointer: two objects, one allocation, two `delete[]`
calls.

The robust pattern: one tiny move-only (or Rule of 5) class per raw resource, and everything else
built from those wrappers with the Rule of 0. MiniDAQ's `FileDescriptor` and `MappedRegion`
(Chapters 12 and 22) are such wrappers.

### Move semantics in one page

Chapter F2 teaches moves, copy elision and the smart pointers. After `auto b = std::move(a);`,
`a` is "valid but unspecified": destroy it or assign to it, but do not assume it is empty unless
the type promises it (`std::unique_ptr` does; `std::vector` does not). Three rules cover almost
every case in production code:

1. Mark move operations `noexcept`. `std::vector` moves its elements during growth only if the
   move cannot throw; otherwise it copies them. A missing `noexcept` can turn a cheap
   reallocation of a vector of buffers into a deep copy of every buffer.
2. Do not `std::move` a local in a `return` statement. `return local;` already moves or elides;
   `return std::move(local);` prevents elision.
3. Take a parameter you will store by value, and move it into place:
   `void set_name(std::string n) { name_ = std::move(n); }`. A temporary costs one move; an
   lvalue costs the one copy it would have cost anyway.

### Smart pointers: which one and when

| Need | Use | Cost |
|---|---|---|
| One owner, heap object | `std::unique_ptr<T>` | same as a raw pointer |
| One owner, heap array | `std::unique_ptr<T[]>` or `std::vector<T>` | same as a raw pointer |
| Shared ownership across threads or modules with unclear lifetimes | `std::shared_ptr<T>` | atomic reference count on copy, control block |
| Observe something that may die | `std::weak_ptr<T>` | as `shared_ptr` |
| Observe something that outlives you | `T&`, `T*`, `std::span`, `std::string_view` | free |

In a DAQ hot path, `std::shared_ptr` deserves suspicion. Each copy and each destruction is an
atomic operation on a cache line every holder touches. At tens of millions of events per second
those atomics show up in profiles. Chapter 3 passes buffers between stages with
`std::unique_ptr`, or by index into a pre-allocated pool, not with `shared_ptr`.

### Views and how they dangle

`std::string_view` and `std::span` are the most useful interface additions since C++11, and the
most common new source of lifetime bugs. A view is a pointer and a length into storage somebody
else owns. It dangles when that storage dies or moves.

```cpp
std::string_view crystal_label(CrystalId id) {
  std::string s = "crystal-" + std::to_string(id.value());
  return s;  // BUG: the view outlives s
}

std::string_view v = std::string("tmp");   // BUG: temporary dies at the semicolon
std::span<const Single> sp = make_vector(); // BUG: same, with a vector
```

And the subtle one, from Exercise 1.4:

```cpp
const std::string& first = names.front();
names.push_back("x");  // may reallocate; `first` now refers to freed memory
```

Figure [](#fig-ch01-dangling) shows the container case step by step. How experts avoid these:

- **Never return a view to a local or to a temporary.** Return an owning type instead.
- **Never store a view in a data member** unless the class is itself a view and documents the
  lifetime of what it views. A `struct Config { std::string_view path; }` is a dangling pointer
  waiting for a refactoring.
- **Do not hold a view, reference or iterator into a container across an operation that
  may reallocate it** (`push_back`, `insert`, `resize`, `reserve`).
- **Compile with lifetime warnings.** GCC warns about some dangling references with
  `-Wdangling-reference` (since GCC 13). GCC 15.2,
  the book's compiler, enables it with `-Wextra`, not with `-Wall` alone, so name it or use both.
  Clang has `-Wdangling` and `-Wreturn-stack-address`. They catch the simple cases, not the
  container case.
- **Run tests under AddressSanitizer.** It reports `stack-use-after-return` and
  `heap-use-after-free` at the exact line, including the container case the compiler misses.

```{.figure #fig-ch01-dangling src="book/figures/tikz/ch01/dangling.tex" caption="How a reference into a vector dangles. The vector is full, so push_back allocates new storage, moves the elements and frees the old storage; the reference still points at it." alt="Before: a vector of capacity 4 holding a, b, c, d, with a reference named first pointing at a. An arrow labeled push_back x leads to after: the old storage is shaded and labeled freed, and first still points at it and dangles; below, new storage of capacity 8 holds a, b, c, d, x. A note says the compiler cannot see it and AddressSanitizer reports heap-use-after-free at the first use of first." width="100%"}
```

::: box-mistakes
- Writing a destructor "for safety" in a class whose members already clean up. It
  suppresses the implicit move operations, so the class silently becomes copy-only.
- Using `std::shared_ptr` because the ownership is unclear. Shared ownership does not fix
  unclear ownership; it hides it until shutdown order goes wrong.
- Returning `std::string_view` from a function that builds a string.
:::

## Type design: let the compiler check your units

### The intuition

To the CPU, a timestamp in picoseconds, an energy in keV and a crystal number are all numbers.
To the physics they are three different things, and mixing them is a bug the compiler could
catch for free. Most real DAQ codebases have at some point added nanoseconds to clock ticks.
Strong types make that a compile error.

### A zero-cost Quantity

MiniDAQ's time and energy types are instances of one small template. The tag type is never
instantiated; it only makes `Quantity<PicosecondsTag, int64_t>` and `Quantity<KeVTag, float>`
different types. Figure [](#fig-ch01-units) lists which expressions compile.

```{.cpp include="minidaq/include/minidaq/core/quantity.hpp"}
```

Each design decision closes a class of bugs:

- **The constructor is `explicit`.** `Picoseconds t = 4000;` does not compile; you write
  `Picoseconds{4000}` or, better, `4_ns`. Every place a raw number becomes a time is visible
  and easy to review.
- **There is no conversion back to `Rep`.** The only way out is `count()`, which is greppable.
- **Arithmetic is defined only within one unit**, plus scaling by a plain number.
  `Picoseconds + KeV` fails to compile. The operators are hidden friends, so they do not
  pollute overload resolution for other types.
- **The ratio of two times is a plain number** (`window / tick`): how many ticks fit in the
  window.
- **Comparisons are defaulted** with `operator<=>`, so all six exist and agree.

```{.figure #fig-ch01-units src="book/figures/tikz/ch01/units.tex" caption="What the strong types allow. Arithmetic within a unit and scaling by a number compile; mixing units, implicit construction from a raw number and implicit conversion back do not." alt="A table of six expressions with a check or a cross. Compile: t1 plus 4_ns, a time; t2 minus t1 divided by tick, a plain number; e times 0.5, scaling. Do not compile: t1 plus e, because there is no operator for picoseconds plus keV; Picoseconds t equals 4000, because the constructor is explicit; and assigning t1 to a std::int64_t, because there is no conversion back and count() is the greppable way out." width="90%"}
```

The units header defines the concrete types and user-defined literals:

```{.cpp include="minidaq/include/minidaq/core/units.hpp"}
```

A reviewer will ask about two choices.

*Why integer picoseconds and not `double` seconds?* A `double` has a 53-bit mantissa. Past
$2^{53}$ ps (about 2.5 hours), adjacent `double` values are more than 1 ps apart. Coincidence
sorting subtracts timestamps nanoseconds apart from absolute times hours long, which is exactly
what floating point does badly. A signed 64-bit count of picoseconds covers about 106 days
exactly, and signed differences answer "which came first".

*Why `float` for energy?* A LYSO/SiPM detector resolves about 10% at 511 keV (about 50 keV
FWHM); a `float` resolves about 0.00003 keV at that scale. A `float` keeps a `Single` at 16
bytes, four per 64-byte cache line, which matters more than you might think (Chapter 2).

Ids are not quantities, so they get a poorer type: equality, ordering and hashing, nothing else.

```{.cpp include="minidaq/include/minidaq/core/ids.hpp"}
```

Finally, the two record types that flow through the whole pipeline:

```{.cpp include="minidaq/include/minidaq/core/single.hpp"}
```

The `static_assert`s are not decoration. Later code depends on 16-byte singles that are
trivially copyable, so they can be `memcpy`ed into network buffers and files. Adding a field
now breaks the build at once.

### enum class and [[nodiscard]]

`enum class` gives scoped enumerations that do not convert to `int` implicitly. Give one an
explicit underlying type when it appears in a data structure or a file format
(`enum class CoincidenceKind : std::uint8_t`), so its size does not depend on the compiler.

`[[nodiscard]]` makes the compiler warn when a return value is ignored. It matters most on
functions whose only effect is their return value (`count()`, `parse_single()`) and on error
types. On a *type*, every function returning it inherits the warning:

```cpp
enum class [[nodiscard]] WriteStatus : std::uint8_t { ok, disk_full, io_error };
WriteStatus write_block(...);
write_block(...);  // warning: ignoring return value of type 'WriteStatus'
```

With `-Werror`, an ignored error is now a build failure. "The engineer forgot to check the
return code" stops being a review finding and becomes something the build server rejects.

### Worked example: the cost of a strong type

Is the wrapper really free? Compile this with `-O2` on GCC 15 or Clang 21 (Compiler
Explorer, <https://godbolt.org>, is the fastest way):

```cpp
#include "minidaq/core/units.hpp"
minidaq::Picoseconds add(minidaq::Picoseconds a, minidaq::Picoseconds b) { return a + b; }
std::int64_t add_raw(std::int64_t a, std::int64_t b) { return a + b; }
```

Both functions compile to the same two instructions on x86-64 (`lea rax, [rdi+rsi]` and
`ret`). The wrapper is a trivially copyable class with one 8-byte member, so it travels in a
register like the raw integer. The abstraction exists only in the type checker.

::: box-mistakes
- Adding an implicit conversion operator "for convenience". It re-opens every hole the
  strong type closed.
- Strong-typing ids with arithmetic. Crystal 7 plus crystal 9 is not crystal 16.
- Forgetting the underlying type of an `enum class` that is written to disk.
:::

## Error handling in real-time code

### The intuition

A DAQ sees bad input all the time: a corrupted UDP packet, an impossible crystal id, a full
disk, a control client that sends nonsense. How the code reports errors decides two things:
whether the hot path stays fast and predictable, and whether the caller can forget them.

C++ offers four mechanisms, each with its place:

| Mechanism | Good for | Avoid for |
|---|---|---|
| Exceptions | Configuration, start-up, control-plane errors that abort an operation | Per-event errors on the hot path; code that must have bounded latency |
| `std::expected<T, E>` | Expected failures in data processing (parse errors, validation) | Programming errors that should never happen |
| Error codes / status enums | C APIs, very hot loops, cross-language boundaries | Places where the caller can silently ignore them (add `[[nodiscard]]`) |
| Assertions / contracts | Programming errors: violated preconditions and invariants | Validating external input |

### Why exceptions stay off the hot path

With today's table-based exceptions, a `try` block costs nothing until something throws. The
throw is the problem: it allocates the exception object, walks unwind tables and runs
destructors in every frame. On the reference machine, a throw and catch through 2, 11 and 51
frames took 2, 8 and 34 µs. Returning the same error as a `std::expected` took 2, 13 and 142 ns
(`measurements/ch01/costs.txt`). Some runtimes also contend on the unwinder's global lock. At 30
million singles per second you have about 33 ns per single. If one packet in a thousand throws
through 11 frames, that costs 8 ns per single, a quarter of the budget, in unpredictable bursts.

Two quieter costs follow. Code that can throw constrains the optimizer, and exception paths are
hard to test exhaustively. That is why many real-time codebases (games, trading, much embedded
and automotive software) build hot modules with `-fno-exceptions` or forbid throwing there.

MiniDAQ takes the middle ground most medical-device teams use. **Exceptions are allowed in
start-up and control code**, such as parsing a configuration or opening a socket, where a failure
aborts an operation a human started. **The per-event data path never throws**: it reports
problems through return values and counters. Figure [](#fig-ch01-errors) turns the rule into three questions.

```{.figure #fig-ch01-errors src="book/figures/tikz/ch01/errors.tex" caption="Which error mechanism, as MiniDAQ decides it. A bug is an assertion; a failure in start-up or control code is an exception; on the data path, a failure the caller must handle is a std::expected, and anything else is counted and the event dropped." alt="A decision tree. First question: can it happen if the code is correct? No, it is a bug: assertion or contract. Yes: is it on the per-event data path? No, it is start-up or control: exception, which aborts an operation a human started. Yes: must the caller act on it, event by event? Yes, as for parsing and validation: std::expected. No: a counter, and the event is dropped, never throwing and never logging per event." width="90%"}
```

### std::expected, and the shim MiniDAQ no longer needs

Chapter F2 introduces `std::expected<T, E>` (C++23) and its monadic operations. It holds a value
or an error; the caller must look before using the value, and the error type names every
failure. It is the right default for failures outside the program's control:

```cpp
#include <expected>

enum class ParseError { too_short, bad_crystal };

std::expected<int, ParseError> crystal_of(std::span<const std::byte> b) {
  if (b.size() < 4) return std::unexpected{ParseError::too_short};
  return std::to_integer<int>(b[0]);  // the value: the caller must look before using it
}

auto c = crystal_of(bytes);
if (!c) { count_error(c.error()); }  // the error type says exactly what can go wrong
else    { use(*c); }
```

MiniDAQ spells it `minidaq::Expected<T, E>`, an alias of `std::expected<T, E>`, for a reason you
will meet in real projects: a compiler can support C++23 while its standard library hides part of
it. On Ubuntu 24.04, the platform before MiniDAQ 3.0, Clang 18 with libstdc++ 13 got no
`std::expected`. The header was guarded on `__cpp_concepts >= 202002L`, and Clang 18 still
defined 201907L. MiniDAQ builds with both compilers, because each finds bugs the other misses, so
it shipped its own implementation for Clang behind the one name. Chapter 6 records the decision
(ADR 0006 for C++20, ADR 0035 for C++23) and the condition for deleting the shim. On Ubuntu
26.04, GCC 15 and Clang 21 with libstdc++ 15 both provide the type, so MiniDAQ 3.0 deleted the
shim (ADR 0046). The alias stayed, so no call site changed. The header now refuses to compile
where the library lacks the type, instead of working around it:

```{.cpp include="minidaq/include/minidaq/core/expected.hpp" lines="1-23"}
```

The parser the pipeline uses for MiniDAQ's 16-byte debug record shows the pattern in full. It
never throws, never allocates and never reads outside its span:

```{.cpp include="minidaq/src/format/raw_single.cpp" snippet="parse"}
```

The function is `noexcept`, so a reviewer knows it cannot surprise the hot path. Every error has
a name. `std::memcpy` reads the fields without alignment or aliasing undefined behavior (more on
that below). The non-finite check comes before the range check because every comparison with NaN
is false: `nan < 0.0f || nan > 2000.0f` is false, so a range check alone would accept NaN.

Callers decide what an error means. The decoder in Chapter 9 counts parse errors per board and
per kind and keeps going; a test asserts on the exact error; a command-line tool prints
`to_string(e)` and exits.

### Counting errors instead of logging them

In a DAQ, the most useful error handling is often a counter. A per-board, per-error-type counter
exposed by the control API (Chapter 6) costs one increment and is lock-free if each stage owns
its counters. It turns "something odd happened" into a number a risk control can check (Chapter
15: an acquisition with any silent drop must be flagged). Logging every bad event does the
opposite: a burst of corrupted packets becomes a burst of log lines that blocks the hot thread
on I/O.

### Contracts and assertions

Errors in *input* are expected and handled. Errors in *the program*, such as a violated
precondition or a broken invariant, are bugs: stop and make noise during development and
testing. C++26 adds contract assertions (`pre`, `post` and `contract_assert`, from proposal
P2900). Until your toolchain has them, use `assert` for cheap checks in debug and test builds.
For invariants whose violation would corrupt data, use an always-on check that terminates with a
clear message. A sorter that receives singles out of time order must not silently produce
coincidences; in MiniDAQ it raises a fault in the acquisition state machine (Chapter 6).

::: box-mistakes
- Throwing on malformed input in the per-event path.
- Returning `bool` for "it failed" and losing the reason.
- Using assertions to validate data from the network: they disappear in release builds.
:::

## Templates and concepts: constraining generic event processors

### The intuition

MiniDAQ runs the same events through different stages: an energy filter, a crystal filter, a
histogrammer, a writer. A template lets you write `feed(events, filter, sink)` once and get a
specialized, inlined loop for each combination. [Concepts]{.idx key="concepts"} (Chapter F2) state what the template requires, so a wrong type gets one line of error instead of pages. Figure [](#fig-ch01-concepts) shows what the check looks like at a call.

### Writing a concept

A `requires` expression lists the expressions that must compile and, optionally, what they
return:

```cpp
template <typename T>
concept SingleSink = requires(T& t, const T& ct, const Single& s) {
  t.consume(s);                                         // must be callable
  { ct.count() } -> std::convertible_to<std::uint64_t>; // and return a count
};

template <typename T>
concept SingleFilter = requires(const T& f, const Single& s) {
  { f.accept(s) } -> std::same_as<bool>;
};

template <SingleFilter F, SingleSink S>
std::uint64_t feed(std::span<const Single> in, const F& filter, S& sink);
```

Three habits make concepts work for you:

1. **Write the exact expression the algorithm uses.** If `feed` calls `accept` on a `const F&`,
   require it on a `const F&`. A weaker concept moves the error back into the template body.
2. **Prefer `std::same_as<bool>` for predicates.** `std::convertible_to<bool>` accepts integers
   and pointers, and a filter that returns a count by mistake should not compile.
3. **Use concepts for static polymorphism in hot code, virtual interfaces at boundaries.** A constrained template is
   instantiated per type and inlined. A virtual call costs an indirect branch per event and
   blocks inlining, but lets you swap implementations at run time. MiniDAQ uses virtual
   interfaces where hardware meets software (a network receiver or a replay file, Chapter 6) and
   concepts inside the per-event loops.

```{.figure #fig-ch01-concepts src="book/figures/tikz/ch01/concepts.tex" caption="A concept checks a type at the call. A filter whose accept returns bool satisfies SingleFilter and gives one inlined loop; one that returns int is rejected with a one-line message at the call, not pages of errors from the template's body." alt="Left, the concept SingleFilter: f.accept(s) must return exactly bool. Right, two structs. EnergyWindow's accept returns bool, and a green arrow says it satisfies the concept. CountingFilter's accept returns int, and an orange arrow says int is not bool. Below: feed with EnergyWindow compiles to one inlined loop; feed with CountingFilter gives one line of error at the call, constraints not satisfied." width="85%"}
```

### Ranges, briefly

Chapter F2 teaches ranges and views. A filter-and-transform pipeline reads like this:

```cpp
auto good = singles
          | std::views::filter([](const Single& s) { return s.energy >= 350.0_keV; })
          | std::views::transform([](const Single& s) { return s.crystal; });
```

Use ranges freely in analysis code, tests and tools. In the hot path, measure first. Most simple
pipelines compile to the same loop as hand-written code: the energy filter above took 5.1 ns per
single against 4.9 for the loop (`measurements/ch01/costs.txt`). Some adaptor combinations do
not, such as `filter` followed by `reverse`, and debug builds of range pipelines are much slower
than plain loops. Chapter 5 shows how to check.

::: box-mistakes
- Concepts that check something different from what the template does.
- `requires` clauses that only check `typename T::value_type` exists, not the operations.
- Virtual dispatch per event in the inner loop "for flexibility" nobody uses.
:::

## Compile-time work: constexpr lookup tables

### The intuition

Some facts never change while the program runs: how many crystals there are, which block a
crystal belongs to, where each crystal sits on the ring. If the compiler computes them, they
cost nothing at run time, cannot be broken by a start-up race, and can be checked with
`static_assert`.

`constexpr` allows compile-time evaluation; `consteval` requires it. `constinit` guarantees
compile-time initialization, with no static initialization order problems, without making the
variable `const`. C++20 allows `std::vector` and `std::string` in a constant evaluation if the
memory is freed before it ends, and many standard algorithms are `constexpr`.

### Worked example: the crystal position table

MiniDAQ's reference geometry uses typical values, not your scanner's. It is a ring of 24
detector blocks, three blocks deep axially, each with 16 by 16 crystals: 18,432 crystals. A
crystal id packs the ring index and the position around the ring, and the helpers decompose it
with integer arithmetic the compiler can check:

```{.cpp include="minidaq/include/minidaq/core/geometry.hpp" lines="1-56"}
```

The transaxial positions need sine and cosine. `std::sin` and `std::cos` are not `constexpr` in
C++20 or C++23; GCC accepts them as an extension and Clang rejects them, and the C++26 draft
makes them `constexpr`. MiniDAQ has a small `constexpr` implementation: range reduction to
$[-\pi/4, \pi/4]$ and a Taylor series. A unit test checks it against `std::sin`/`std::cos` to
$10^{-13}$ over thousands of points. The table itself is an immediately invoked lambda:

```{.cpp include="minidaq/include/minidaq/core/geometry.hpp" snippet="table"}
```

The array of 384 points lives in the binary's read-only data. There is no initialization code at
run time; confirm it with `nm -C` or by finding the values in `objdump -s -j .rodata`.

When is compile-time computation wrong? When the data is large (a 3D system matrix is
gigabytes), when it comes from a calibration file measured on the real scanner, or when it slows the build
noticeably. Crystal *positions* from the mechanical design fit; crystal *gains* from a
calibration run (Chapter 26) do not.

## Undefined behavior: a tour and the tools that find it

### The intuition

For some operations the C++ standard imposes no requirements at all: they have [undefined behavior]{.idx} (UB). This does not mean "the result is unpredictable". It means "the
compiler may assume this never happens", and optimizers use that aggressively. An overflow check
written after a signed overflow (`if (total + x < total)`) can be deleted, because signed
overflow "cannot happen". A null check after a dereference can be deleted, because the
dereference "proved" the pointer was not null. Programs with UB often work at `-O0`, fail at
`-O2`, and change with the next compiler release.

For a medical device, UB is a hazard in the ISO 14971 sense: a defect whose effect analysis
cannot bound. The only reliable defense is to keep it out of the code and run tools that catch
it.

### The five classes you will meet in a DAQ

**1. Lifetime errors.** Use after free, use after scope, dangling views, double free.
Caught by AddressSanitizer (`heap-use-after-free`, `stack-use-after-return`,
`attempting double-free`).

**2. Bounds errors.** Off-by-one writes into histograms, reads past the end of a packet. Caught
by AddressSanitizer for heap, stack and global arrays. `std::span`, `std::array::at()` and
libstdc++'s `_GLIBCXX_ASSERTIONS` mode add cheap checks on `operator[]` (Chapter 7 enables it in
hardened builds).

**3. Aliasing and alignment.** Reading a `std::uint64_t` through a pointer cast from a byte
buffer. The address may be misaligned (UB, and a real crash on some ARM targets), and no
`uint64_t` was ever created there (strict aliasing). UBSan's `alignment` check catches it. The
fix is `std::memcpy` or `std::bit_cast`, which compile to a single load.

**4. Arithmetic.** Signed integer overflow is UB; unsigned arithmetic wraps modulo $2^N$ by
definition. A shift by a negative amount, or by at least the width of the promoted type, is UB.
So is converting a floating-point value to an integer type that cannot represent it. Caught by
UBSan (`signed-integer-overflow`, `shift`, `float-cast-overflow`).

Why the asymmetry? C once supported machines with different signed representations, so signed
overflow could not be specified portably. Leaving it undefined also lets compilers assume
`i + 1 > i` for signed loop counters, which enables loop optimizations. Unsigned types were
modular from the start. C++20 mandates two's complement, but signed overflow remains UB. Use
unsigned types for bit patterns and modular counters (hardware timestamps that wrap), and signed
types where negative values mean something (time differences). The opening story is the mirror
image: unsigned wrap is *defined*, so that bug was not UB, just a wrong model. Defined behavior
is necessary, not sufficient.

**5. Data races.** Two threads access the same memory location, at least one writes, and
nothing synchronizes them: UB. ThreadSanitizer catches them (Chapter 3). Figure [](#fig-ch01-ub)
maps the five classes onto the tools.

### The tools

| Tool | Catches | Typical slowdown | How MiniDAQ uses it |
|---|---|---|---|
| Compiler warnings (`-Wall`, `-Wextra`, `-Wpedantic`, `-Wconversion`, `-Wshadow` and more) | Many conversions, shadowing, some lifetime bugs | none | Every target, with `-Werror` |
| AddressSanitizer (ASan) | Lifetime and bounds errors, leaks | about 2x | `asan-ubsan` preset, every CI run |
| Undefined behavior sanitizer (UBSan) | Overflow, shifts, alignment, null, bad casts | small | combined with ASan |
| ThreadSanitizer (TSan) | Data races, some deadlocks | 5x to 15x | `tsan` preset from Chapter 3 |
| MemorySanitizer (MSan) | Reads of uninitialized memory | about 3x | not used: needs every library rebuilt with it |
| Valgrind memcheck | Lifetime, uninitialized reads | 20x to 50x | occasional, for binaries you cannot rebuild |

```{.figure #fig-ch01-ub src="book/figures/tikz/ch01/ub.tex" caption="The five classes of undefined behavior in a DAQ and the tools that find them. No single tool covers every class, which is why MiniDAQ runs warnings everywhere and the sanitizers in separate builds." alt="A grid with five rows, lifetime errors, bounds errors, aliasing and alignment, arithmetic, and data races, and four columns, warnings, ASan, UBSan and TSan. ASan finds lifetime and bounds errors; UBSan finds alignment and arithmetic errors; TSan finds data races; warnings catch some lifetime and arithmetic cases. A note gives the slowdowns: none, about 2x, small, and 5 to 15x." width="80%"}
```

Two points trip up teams:

- **Make sanitizer findings fatal.** By default UBSan prints a message and continues, so CI
  shows a green build with a UB report buried in the log. MiniDAQ compiles with
  `-fno-sanitize-recover=all` and runs tests with `halt_on_error=1`.
- **Instrument everything in the process.** Uninstrumented code, including a pre-built
  GoogleTest, gives TSan false reports. MiniDAQ applies sanitizer flags globally through CMake,
  not per target:

```{.cmake include="cmake/Sanitizers.cmake"}
```

### Warnings as a team contract

The warning flags live on an interface target that every MiniDAQ target links. They apply to
MiniDAQ's code and never to third-party code from FetchContent:

```{.cmake include="cmake/Warnings.cmake"}
```

`-Wconversion` and `-Wsign-conversion` are noisy on old code and invaluable on new code. They flag
every implicit narrowing, which is where unit and range bugs hide. Turning them on at the start
costs a few `static_cast`s; adding them to a 200,000-line codebase later costs weeks. If your
team's code does not use them, raise it with the team rather than turn them on everywhere at
once.

### Worked example: hunting five bugs with sanitizers

Exercise 1.4 gives you five small functions with one UB bug each. The point is the method, so
here is one session. The test `UbHunt.CrystalLabel` passes in a normal debug build. Under the
`asan-ubsan` preset:

```text
$ ctest --preset asan-ubsan -R e4_ub_hunt/starter/UbHunt.CrystalLabel --output-on-failure
==6619==ERROR: AddressSanitizer: heap-use-after-free on address 0x506000000560
READ of size 2 at 0x506000000560 thread T0
    #0 ... in std::string::basic_string(const std::string&)
    #1 ... in ex::label_and_extend(...) ub_snippet.cpp:34
freed by thread T0 here:
    #3 ... in std::vector<std::string>::_M_realloc_append ...
    #4 ... in ex::label_and_extend(...) ub_snippet.cpp:32
```

The report names the bug class (use after free), the line that read freed memory (the
`return first;`) and the line that freed it (the `emplace_back` that reallocated). You do not
need to understand the function first; the report tells you where to look. All five starter
bugs are caught this way: two by ASan (the histogram overflow and this one) and three by UBSan
(signed overflow, misaligned load, shift exponent).

::: box-mistakes
- Treating "the tests pass" as evidence of no UB.
- Running sanitizers only before releases. Run them on every merge request.
- Suppressing a sanitizer report instead of understanding it.
:::

::: box-regulated
IEC 62304 asks for documented unit acceptance criteria and evidence that units meet them (Chapter
14). For class C software it lists additional acceptance criteria to consider, among them
initialization of variables, memory management and memory overflows, and boundary conditions:
exactly the defect classes this chapter's tools find. Your evidence for this chapter's practices is
concrete and auditable:

- The **coding standard** (warning set, `-Werror`, banned constructs) is a document in the
  repository, referenced from the software development plan, and enforced by the build.
- **Sanitizer runs in CI** produce logs attached to each release's test evidence. "All
  unit tests pass under ASan and UBSan with zero reports" is a verifiable acceptance
  criterion.
- **Strong types and `[[nodiscard]]`** are risk control measures by design (ISO 14971
  calls them inherent safety by design): they make a class of hazardous mistakes (mixing
  units, ignoring a write error) impossible to compile. Record them as such in the risk
  file, with the test that proves the protection (a compile-fail or trait test).
- **Toolchain versions** are part of the configuration you release; a different compiler
  can turn latent UB into a visible failure. Chapter 20 records them in every release.
:::

::: box-askteam
1. Which C++ standard and which compilers (and versions) does your scanner's DAQ build with,
   and is there a plan to move forward?
2. Is there a written coding standard (CERT, MISRA C++:2023, AUTOSAR, in-house)? Who
   approves deviations?
3. Are exceptions allowed in the acquisition code? Is any part built with
   `-fno-exceptions`?
4. Do the CI pipelines run AddressSanitizer, UBSan and ThreadSanitizer, and on which
   test suites?
5. How are physical units and timestamps represented today (raw integers, a units
   library, conventions in names)?
:::

## What C++23 adds, and what it replaces

MiniDAQ's baseline is C++23 as GCC 15 and Clang 21 with libstdc++ 15 both accept it (ADR 0046).
Chapter F2 tours the language from C++11 on. This table lists only what MiniDAQ uses, and where,
with the older equivalent you will find in C++20 or C++17 code:

| C++23 | Replaces | In MiniDAQ |
|---|---|---|
| `std::expected<T, E>` | an error code plus an out-parameter, or a hand-made result type | through `minidaq::Expected`, an alias of it (above) |
| `std::print`, `std::println` | `printf` and its `%zu`/`%llu` choices, or `std::cout <<` chains | the command-line programs in `minidaq/apps/`, with the format string checked against the arguments at compile time (coding standard, rule 1.5) |
| explicit object parameters (`this Self& self`) | a `const` and a non-`const` overload with the same body | `Batch<T>::view()`, one function that gives a `std::span<const T>` on a `const` batch |
| `std::ranges::to<C>()` | a loop that pushes each transformed element into a new container | the clock offsets in `layout()` (`control/adapters.cpp`) |
| `std::to_underlying(e)` | `static_cast<std::underlying_type_t<E>>(e)` | enumerations stored as integers in the flight recorder and traces |
| `if consteval` | `if (std::is_constant_evaluated())`, which is easy to get wrong inside `if constexpr` | not needed: no function asks whether it runs at compile time |
| `std::unreachable()` | `__builtin_unreachable()` | not used on values from outside the program (below) |
| `m[i, j]`, a subscript with several arguments | `m(i, j)` or index arithmetic such as `i * cols + j` | not used: without `std::mdspan` a container has to write it itself |

`std::unreachable()` tells the compiler a point cannot be reached, so it may remove the checks
that lead there. If the point is reached after all, the behavior is undefined. That is a fair
trade for a value the program made itself, and a bad one for a value from a register, a file or
a datagram. An enumeration read from the readout can hold a value no `case` names, so MiniDAQ's
switches over such values end in a defined fallback (`return "unknown";`). The coding standard
says so in rule 1.

Two well-known C++23 features are still out of reach. libstdc++ 15 has no `std::mdspan`
(`__cpp_lib_mdspan` is undefined). `import std;` needs build-system and compiler support MiniDAQ
does not depend on (modules stay out, ADR 0046). Check a feature against the standard library you
actually link, as the `std::expected` case shows; Chapter F2 does it with feature-test macros.

## Exercises {.unnumbered}

Solutions and model answers are in the solutions manual. Every coding exercise has a
starter and a solution under `exercises/ch01/` with shared acceptance tests. Build your
starters with:

```bash
cmake --preset debug -DMINIDAQ_BUILD_STARTERS=ON
cmake --build --preset debug
ctest --preset debug -L starter -R ch01
```

**Exercise 1.1 (E): Strong types for picoseconds and keV.** *Goal:* write `Picoseconds` and `KeV`
types that refuse to mix at compile time and cost nothing at run time. *Time:* 30 to 45 minutes. The
starter, the acceptance tests and the hints are in `exercises/ch01/e1_strong_types/`.

**Exercise 1.2 (M): From raw pointers to the Rule of 0.** *Goal:* refactor a legacy `EventBuffer`
that owns a raw `new[]` array into a class that declares no special members, exposes `std::span`,
has deep copies and `noexcept` moves. *Time:* 45 to 60 minutes. The starter, the acceptance tests
and the hints are in `exercises/ch01/e2_rule_of_zero/`.

**Exercise 1.3 (M): A parser that cannot be crashed.** *Goal:* implement
`parse_single(std::span<const std::byte>) -> Expected<Single, ParseError>` for the raw16 format and
fuzz it with ten malformed inputs plus a 200,000-iteration mutation loop. *Time:* 60 to 90 minutes.
The starter, the acceptance tests and the hints are in `exercises/ch01/e3_parse_single/`.

**Exercise 1.4 (H): Five seeded UB bugs.** *Goal:* find and fix five undefined-behavior bugs using
only sanitizer output, and document each in `FINDINGS.md` (class, tool, fix). *Time:* 90 minutes.
The starter, the acceptance tests and the hints are in `exercises/ch01/e4_ub_hunt/`.

**Exercise 1.5 (M, extra): A crystal geometry table built by the compiler.** *Goal:* a `consteval`
function that returns the positions of N crystals on a ring, using `minidaq::cmath::sincos`. *Time:*
45 minutes. The starter, the acceptance tests and the hints are in
`exercises/ch01/e5_constexpr_lut/`.

**Exercise 1.6 (M, extra): Constraining event processors with concepts.** *Goal:* define
`SingleSink` and `SingleFilter` concepts and a constrained `feed()`. *Time:* 45 to 60 minutes. The
starter, the acceptance tests and the hints are in `exercises/ch01/e6_event_concepts/`.

## MiniDAQ milestone: repository skeleton and core types {.unnumbered}

::: box-milestone
**Goal.** A repository that builds with one command on GCC and Clang, contains the core
types every later chapter uses (`Picoseconds`, `KeV`, `CrystalId`, `Single`,
`Coincidence`, the scanner geometry, the raw16 parser), and runs its unit tests under
ASan and UBSan in CI.

**Starting point:** tag `ch00` (an empty repository with only a README). **End point:**
tag `ch01`.
:::

**Step 1: the top-level CMake project.** Read the version from a `VERSION` file, so the book,
the code and the release notes agree. Expose options for tests, exercises and sanitizers:

```{.cmake include="CMakeLists.txt"}
```

**Step 2: presets.** `CMakePresets.json` defines `debug` (GCC), `release`, `clang-release`,
`asan-ubsan`, `tsan` and `coverage`, each with its own build directory under `build/`.
Dependencies are cached once in `.deps/`. Presets make the build reproducible: "configure with
the `asan-ubsan` preset" means the same flags for every developer and in CI.

**Step 3: dependencies.** GoogleTest is fetched at an exact commit, not a branch or a floating
tag, so every build of a MiniDAQ version uses identical framework sources (SOUP configuration
management, Chapter 14):

```{.cmake include="cmake/Dependencies.cmake"}
```

**Step 4: the core library and its tests.** Add this chapter's headers under
`minidaq/include/minidaq/core/` and `minidaq/include/minidaq/format/`, the parser, and unit
tests for each. The tests carry requirement tags in comments (`// REQ: SRS-CORE-001`), which
Chapter 14 turns into a traceability matrix.

**Step 5: CI.** `.github/workflows/ci.yml` builds and tests three presets on every push:
`debug`, `clang-release` and `asan-ubsan`. The same gates run locally with
`ci/run_all.sh`.

**Definition of done.**

- `ci/run_all.sh` passes: all unit tests and exercise solutions green on GCC debug, Clang
  release and Clang ASan+UBSan, with zero warnings under `-Werror`.
- `static_assert(sizeof(Single) == 16)` holds.
- The raw16 parser rejects every malformed input in the test suite.

**Verification output** (the author's run at the tag, on the book's first platform, Ubuntu
24.04 with GCC 13.3 and Clang 18.1.3; CTest 4, on Ubuntu 26.04, writes each summary as
"100% tests passed out of 39"):

```text
$ ci/run_all.sh
=== preset: debug ===          100% tests passed, 0 tests failed out of 39
=== preset: clang-release ===  100% tests passed, 0 tests failed out of 39
=== preset: asan-ubsan ===     100% tests passed, 0 tests failed out of 39
=== all gates passed: debug clang-release asan-ubsan ===
```

Commit and tag: `git tag ch01`.

## Summary {.unnumbered}

- Every object has one owner. Owning types live in members and locals; views travel through
  parameters.
- Prefer the Rule of 0; write the Rule of 5 only in small wrappers around raw resources, with
  `noexcept` moves.
- Views dangle when their storage dies or reallocates; ASan finds what the compiler cannot.
- Strong types make unit errors compile errors at zero run-time cost. Time is `int64_t`
  picoseconds.
- `[[nodiscard]]` on error types plus `-Werror` makes ignoring an error a build failure.
- The per-event path never throws: it returns `Expected` values and counts errors.
  Exceptions are for start-up and control.
- Concepts in hot code, virtual interfaces at hardware boundaries.
- Undefined behavior lets the optimizer assume your bug cannot happen. Build with strict
  warnings and test under ASan+UBSan (and TSan from Chapter 3).
- The coding standard, the sanitizer logs and the toolchain versions are regulatory evidence.

## Further reading {.unnumbered}

- Bjarne Stroustrup, *A Tour of C++*, 3rd edition, Addison-Wesley, 2022. The fastest
  complete overview of C++20.
- Bjarne Stroustrup and Herb Sutter (eds.), *C++ Core Guidelines*,
  <https://isocpp.github.io/CppCoreGuidelines/>. Sections C (classes, including C.20 and
  C.21 on default operations), R (resource management) and ES (expressions).
- Klaus Iglberger, *C++ Software Design*, O'Reilly, 2022. Value semantics, type erasure
  and design patterns in modern C++.
- John Regehr, "A Guide to Undefined Behavior in C and C++", parts 1 to 3, blog post,
  2010, <https://blog.regehr.org/archives/213>.
