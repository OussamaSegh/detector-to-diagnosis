```{=latex}
\setcounter{chapter}{0}
\renewcommand{\thechapter}{F\arabic{chapter}}
\renewcommand{\theHchapter}{F\arabic{chapter}}
```

# C++ from the ground up {#chf1}

::: box-why
Every later chapter assumes you can read a C++ class and say who owns each resource, when each
object dies, and what an error leaves half-done. A colleague's run-log class allocates a header and
an index with `new` and deletes them in the destructor. When the index's constructor throws on a
capacity of zero, the header leaks: no destructor runs for an object whose constructor did not
finish. The server grows by hundreds of megabytes a day. You will audit it in Exercise F1.4, and fix
it with less code.
:::

**Before you start.** You can write a loop, a function and a data structure in some programming
language, and you have a Linux machine set up as *How to use this book* describes, with GCC 15,
CMake and Ninja. No C++ beyond "hello, world" is assumed. Reading: about 3 hours. Exercises: 4 to 5
hours. Reading MiniDAQ: 1 hour.

## The compilation model

### The intuition

Python runs your source file. C++ translates each file into machine code, then joins the pieces
into one executable. Know which step produced a message, and you know where to look.

### Translation units, the preprocessor and the compiler

A **translation unit** is one `.cpp` file after the preprocessor has run on it. The preprocessor
substitutes text: `#include "energy.hpp"` pastes the file in place, `#define` substitutes names,
and `#if` keeps or drops lines. The compiler then sees one long file. A five-line `main.cpp` that
includes `<cstdio>` is over a thousand lines after preprocessing (`g++ -E main.cpp` shows them).

Here is the smallest program with the shape of a real one, three files:

```cpp
// energy.hpp: the declaration, what other files may call
#pragma once
double calibrate(int adc_counts);

// energy.cpp: the definition, the code itself
#include "energy.hpp"
double calibrate(int adc_counts) { return 0.25 * adc_counts + 1.5; }

// main.cpp: a user of it
#include <cstdio>
#include "energy.hpp"
int main() { std::printf("%.1f keV\n", calibrate(2038)); }
```

A **declaration** says that something exists and what its type is; a **definition** is the thing
itself. To compile a call, `main.cpp` needs only the declaration. `#pragma once`
keeps a header from being pasted twice into one translation unit.

Build it by hand, one step at a time:

```text
$ g++ -std=c++23 -c main.cpp       # main.o
$ g++ -std=c++23 -c energy.cpp     # energy.o
$ g++ main.o energy.o -o calib     # link
$ ./calib
511.0 keV
```

### The linker, and its two classic errors

The compiler turns each translation unit into an **object file** (`.o`). It holds machine code
and a table of symbols: the names it defines and the names it uses without defining. `nm` lists
that table:

```text
$ nm main.o
                 U _Z9calibratei
0000000000000000 T main
                 U printf
$ nm energy.o
0000000000000000 T _Z9calibratei
```

`T` is a definition in the code section, `U` an undefined name the linker must find elsewhere.
`_Z9calibratei` is `calibrate(int)` after **name mangling**: C++ encodes the parameter types into
the symbol, so the overloads `calibrate(int)` and `calibrate(double)` can both exist. (`nm -C`
demangles the names.)

The **linker** joins the object files and resolves each `U` to exactly one `T`. Forget
`energy.o` and it says so:

```text
$ g++ main.o -o calib
/usr/bin/ld: main.o: in function `main':
main.cpp:(.text+0xe): undefined reference to `calibrate(int)'
collect2: error: ld returned 1 exit status
```

An **undefined reference** is a linker error: the code compiled, but no definition was found.
Look at the link line, and at whether the declaration's types match the definition's.

The opposite error comes from the **one definition rule** (ODR): a function or global variable
is defined exactly once in the whole program. Put a definition in a header, and every translation
unit that includes it defines it again:

```text
$ echo 'double gain() { return 0.25; }' >> energy.hpp
$ g++ -std=c++23 -c main.cpp && g++ -std=c++23 -c energy.cpp   # both include it again
$ g++ main.o energy.o
/usr/bin/ld: energy.o: in function `gain()':
energy.cpp:(.text+0x0): multiple definition of `gain()'; main.o:main.cpp:(.text+0x0): first defined here
```

The fix is `inline double gain()`: the identical copies are then one definition. Functions that
are `constexpr` or defined inside a class body are inline already, and templates are exempt.
Two *different* definitions of one inline function are not diagnosed at all: the linker keeps
one and uses it everywhere (Chapter 32).

```{.dot caption="From source to executable. The preprocessor pastes headers into each .cpp file, the compiler turns each translation unit into an object file with defined (T) and undefined (U) symbols, and the linker resolves every undefined symbol to exactly one definition." width="85%"}
digraph build {
  rankdir=LR; nodesep=0.25; ranksep=0.35;
  node [shape=box, style="rounded,filled", fontname="Helvetica", fontsize=10, fillcolor="#eef3fb", color="#4a6fa5"];
  edge [fontname="Helvetica", fontsize=9];
  h [label="energy.hpp", fillcolor="#fff8e1", color="#b58900"];
  m [label="main.cpp"]; e [label="energy.cpp"];
  pm [label="preprocessed\nmain (1,000+ lines)"]; pe [label="preprocessed\nenergy"];
  om [label="main.o\nT main\nU calibrate(int)"]; oe [label="energy.o\nT calibrate(int)"];
  x [label="calib", fillcolor="#dff0d8", color="#3c763d"];
  h -> pm [style=dashed]; h -> pe [style=dashed];
  m -> pm [label=" cpp"]; e -> pe [label=" cpp"];
  pm -> om [label=" compile"]; pe -> oe [label=" compile"];
  om -> x [label=" link"]; oe -> x;
}
```

### The same program with CMake

Typed commands do not scale past a few files. Every project in this book is built with CMake,
which writes the commands from a description of the targets:

```cmake
cmake_minimum_required(VERSION 3.28)
project(calib LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_library(energy energy.cpp)
add_executable(calib main.cpp)
target_link_libraries(calib PRIVATE energy)
```

`cmake -S . -B build -G Ninja` configures and `cmake --build build` builds. A **target** is a
library or an executable; `target_link_libraries` puts `energy` on `calib`'s link line. Chapter 32
covers CMake in depth. MiniDAQ's `CMakePresets.json` names the configurations (`debug`,
`release`, `asan-ubsan`, `tsan` and others) so that nobody types the flags.

::: box-mistakes
- Reading the first error of a long compiler message last. Fix the first error first; many of the
  rest follow from it.
- `using namespace std;` in a header: it changes the meaning of every file that includes it.
:::

## Values, references and pointers

### The intuition

In Python and Java a variable of class type refers to an object on the heap, and a garbage
collector frees it later. In C++ a variable *is* the object, by default. It lives in a definite
place, dies at a definite point, and assigning it copies it. That difference, **value
semantics**, is the source of C++'s speed and of most beginners' surprises.

### Objects and their lifetime

Every object has a **storage duration** that says when it is created and destroyed:

- **Automatic** (local variables): created when the definition is reached, destroyed when the
  enclosing block ends, in reverse order of creation. They live on the **stack**, which the
  compiler reserves and releases by moving one register, so they cost nothing to allocate.
- **Dynamic**: created by `new` (or by a container or smart pointer on your behalf), destroyed by
  `delete`. They live on the **heap**, managed by the allocator, at tens to hundreds of
  nanoseconds per allocation (Chapter 2 measures it).
- **Static**: global variables and `static` locals, created once and destroyed when the program
  ends.

The examples of this Part use the plain `Single` of Exercise F1.3, with three members of built-in
types. MiniDAQ's own `Single` (Chapter 1) has the same members with unit types:

```cpp
struct Single {
  std::int64_t time_ps = 0;      // arrival time, picoseconds
  std::uint32_t crystal = 0;     // which crystal fired
  float energy_kev = 0.0F;       // deposited energy
};
```

```cpp
void process_run() {
  Single s{.time_ps = 1000, .crystal = 7, .energy_kev = 511.0F};  // automatic: on the stack
  std::vector<Single> batch(4096);   // the vector object is on the stack,
                                     // its 4,096 elements on the heap
  // ...
}  // batch is destroyed: it frees its heap array. Then s is destroyed.
```

The vector shows the pattern that makes C++ manageable: an automatic object that owns heap memory
and frees it in its destructor.

### Built-in types and arithmetic

C++ gives you the machine's own number types, with the machine's own limits:

| Type | Size on x86-64 Linux | Range or precision | Typical use in a DAQ |
|-------------------------------|------------------|----------------------------------|--------------------------------|
| `std::int64_t` | 8 bytes | about ±9.2 × 10^18^ | Timestamps in picoseconds |
| `std::uint32_t` | 4 bytes | 0 to 4,294,967,295 | Crystal ids, hardware counters |
| `std::uint8_t` | 1 byte | 0 to 255 | Raw bytes, small codes |
| `float` | 4 bytes | about 7 significant digits | Energies in keV |
| `double` | 8 bytes | about 16 significant digits | Sums, statistics, calibration |
| `std::size_t` | 8 bytes | 0 to 2^64^ − 1 | Sizes and indices |

Use the fixed-width types of `<cstdint>` whenever a value has a meaning in bits: a packet field,
a register counter, a record on disk. The standard does not fix the sizes of plain `int` and
`long`.

Three rules of arithmetic surprise every newcomer:

- **Unsigned arithmetic wraps.** `0u - 1u` is 4,294,967,295 by definition: exactly what a
  hardware counter does, and exactly wrong for a difference that should be negative.
- **Signed overflow is undefined behavior.** `INT32_MAX + 1` has no defined result, and the
  optimizer assumes it never happens.
- **Mixing signed and unsigned** converts the signed value to unsigned, so `-1 < 1u` is `false`.

MiniDAQ builds with `-Wconversion -Wsign-conversion` and treats warnings as errors, so the
compiler points at every such mix. The fix is an explicit `static_cast` that says what you meant,
or a better type.

Floating point is a different trap: `0.1 + 0.2 == 0.3` is `false`, so compare with a tolerance.
Accumulate millions of `float` energies into a `double`: a `float` sum rounds at each addition
and drifts.

### Copies, references and `const`

Assignment and parameter passing copy by default:

```cpp
std::vector<Single> a(1000);
std::vector<Single> b = a;   // a second vector with its own 1,000 elements
b[0].crystal = 99;           // a[0] is unchanged
```

A **reference** is another name for an existing object. It is bound when created and cannot be
rebound. Passing by reference avoids the copy, and `const` promises not to change the object:

```cpp
double total_energy(const std::vector<Single>& batch);  // no copy, no modification
void   sort_batch(std::vector<Single>& batch);          // no copy, sorts the caller's vector
Single make_single(std::int64_t t);                     // returns a new value
```

The rule of thumb: pass small types (up to two machine words, such as `int`, `double`,
a 16-byte `Single`) by value. Pass larger ones by `const&` to read them, and by `&` when the
function exists to change them.

### Pointers, and why production code rarely owns through them

A **pointer** is an object that holds an address. It can be null, it can be changed to point
elsewhere, and dereferencing it (`*p`, `p->x`) reaches the object it points at:

```cpp
Single s{};
Single* p = &s;        // p holds the address of s
p->crystal = 12;       // s.crystal is now 12
Single* q = nullptr;   // points at nothing; *q would be undefined behavior
```

A pointer says nothing about **ownership**: `Single* f()` might return a pointer you must not
free, or one you must. So modern C++ uses raw pointers and references only to *observe*. It owns
through types that say so: a value member, a container, `std::unique_ptr<T>` (one owner) or
`std::shared_ptr<T>` (shared, rarely right). Chapter 1 has the full table.

The worst pointer bug is a **dangling** pointer or reference, which outlives the object it refers
to:

```cpp
const Single& first(const std::vector<Single>& v) { return v.front(); }

const Single& s = first(load_batch());  // the vector returned by load_batch() is destroyed
                                        // at the end of this line; s refers to freed memory
```

Nothing fails at compile time, and the program may print the right value for a while. This is
**undefined behavior**: the language promises nothing (Chapter 1 tours its kinds). Build your
exercises with the `asan-ubsan` preset, and most become a clear error report.

## Classes, RAII and the rule of zero

### The intuition

A class bundles data with the functions that keep it valid. The most important run without a
call: the **constructor** when an object is created, the **destructor** when it is destroyed, on
every path out of its scope. Tie a resource (a file, a socket, a lock, heap memory) to an object's
lifetime, and it is released exactly once, whatever happens. That is **RAII**, "resource
acquisition is initialization", the one idea that makes C++ safe.

### Constructors and destructors

```cpp
class Stopwatch {
 public:
  explicit Stopwatch(std::string name)
      : name_{std::move(name)}, start_{std::chrono::steady_clock::now()} {}
  ~Stopwatch() {
    const auto us = std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now() - start_);
    std::printf("%s: %lld us\n", name_.c_str(), static_cast<long long>(us.count()));
  }
 private:
  std::string name_;
  std::chrono::steady_clock::time_point start_;
};

void decode_file() {
  Stopwatch w{"decode"};
  // ... any return, or any exception, below this line still prints the time
}
```

Three details matter:

- The **member initializer list** (after the colon) builds the members directly. Assigning them
  in the body would build them empty first and then overwrite them.
- Members are initialized in the order they are *declared*, whatever order the list names them
  in, and destroyed in reverse order.
- `explicit` stops the compiler from silently converting a `std::string` into a `Stopwatch`.

### RAII for a C resource

C libraries hand out resources as handles that you release by hand: `std::fopen` returns a
`FILE*` that you must `std::fclose`. Wrapping such a handle is the first RAII class most C++
engineers write, and it is Exercise F1.1. The class `File`, in
`exercises/f1/e1_raii_file/solution/file.hpp`, also has `open()`, a destructor that calls
`close()`, and `close()` itself; its copy and move members are:

```{.cpp include="exercises/f1/e1_raii_file/solution/file.hpp" from="File(const File&) = delete;" to="=}"}
```

The destructor closes. The copies are **deleted**: two `File`s holding one `FILE*` would close it
twice. The **moves** transfer the handle and leave the source empty, so a `File` can be returned
or stored in a vector. `File::open` returns an open file or nothing, so no `File` is half-built.
The destructor cannot report that `fclose` failed to flush on a full disk, so `close()` returns
whether it worked, for a caller that must know.

### Copy and move, shown with a counting type

A type that prints its special member functions shows what copies and moves do:

```cpp
struct Loud {
  Loud() { std::puts("construct"); }
  Loud(const Loud&) { std::puts("copy"); }
  Loud(Loud&&) noexcept { std::puts("move"); }
  ~Loud() { std::puts("destroy"); }
};

std::vector<Loud> v;
v.reserve(2);
Loud a;                      // construct
v.push_back(a);              // copy: a is still needed afterwards
v.push_back(std::move(a));   // move: we promise not to use a's value again
                             // at the end: destroy, destroy, destroy
```

A **move** is a copy that may steal. For a type that owns heap memory, a copy duplicates every
element; a move copies one pointer and empties the source. `std::move` itself moves nothing: it is a
cast meaning "you may steal from this", and the move constructor steals. A moved-from object must
still be valid (destroying or assigning it must work), but its value is unspecified unless its class
promises one.

### The rule of zero, three and five

The five **special member functions** are the destructor, the copy constructor, the copy
assignment, the move constructor and the move assignment. The compiler writes all of them, and
its versions copy, move and destroy each member in turn. Whether that is right depends on the
members:

- **Rule of zero.** If every member manages itself (values, `std::string`, `std::vector`,
  `std::unique_ptr`), declare none of the five. The compiler's versions are correct and
  efficient. This is the default for almost every class.
- **Rule of three.** A user-written destructor means the class manages a resource by hand. The
  compiler's copies then copy the handle, not the resource: two owners, one double free. The
  class needs a user-written copy constructor and copy assignment too (or must delete them).
- **Rule of five.** Since C++11 it also wants the two moves. Declaring a destructor or a copy
  operation suppresses the compiler's moves, so without them every "move" silently copies.

Exercise F1.2 writes all five for a buffer that owns a `new[]` array, and tests them by counting
allocations. Two of the five, from the class `Samples` in
`exercises/f1/e2_rule_of_five/solution/samples.hpp`, which also holds the copy constructor, the
move assignment and `swap()`:

```{.cpp include="exercises/f1/e2_rule_of_five/solution/samples.hpp" from="// 2. Copy assignment" to="size_{std::exchange(other.size_, 0)} {}"}
```

The copy assignment uses **copy and swap**: build a complete copy, then swap it in, so a throwing
copy leaves the object unchanged. The moves are `noexcept` because `std::vector` moves its
elements when it grows only if their move cannot throw; otherwise it copies them all. Write the
five once, then let the library write them: a `std::vector<double>` member needs none of this.

### Inheritance and virtual functions

A class can be derived from a base class and inherit its members. A **virtual** function lets
code that holds a reference to the base call the derived class's version. This is how C++
expresses "any kind of event source":

```cpp
class Source {
 public:
  virtual ~Source() = default;                  // a base class with virtual functions needs this
  virtual std::size_t read(std::span<std::uint64_t> out) = 0;  // pure virtual: no default
};

class ReplaySource final : public Source {
 public:
  explicit ReplaySource(std::vector<std::uint64_t> words) : words_{std::move(words)} {}
  std::size_t read(std::span<std::uint64_t> out) override {
    const auto n = std::min(out.size(), words_.size() - next_);
    std::copy_n(words_.begin() + static_cast<std::ptrdiff_t>(next_), n, out.begin());
    next_ += n;
    return n;
  }
 private:
  std::vector<std::uint64_t> words_;
  std::size_t next_ = 0;
};

std::unique_ptr<Source> src = std::make_unique<ReplaySource>(recorded_words);
std::size_t n = src->read(buffer);              // calls ReplaySource::read
```

`= 0` makes `Source` abstract. `override` makes the compiler check that the function overrides a
virtual one, so a typo cannot silently declare a new function. `final` says nothing derives from
`ReplaySource`. The **virtual destructor** matters most: without it, deleting a `ReplaySource`
through a `Source*` runs only the base destructor, and the vector leaks (`-Wnon-virtual-dtor`
warns).

A virtual call costs a few nanoseconds and prevents inlining: nothing per batch, too much per
event (Chapter F6 measures it). Handle a derived object through a reference or pointer; copying it
into a `Source` would **slice** off what the derived class added.

::: box-mistakes
- Calling a virtual function from a constructor or destructor: the derived part does not exist
  yet, or no longer does.
:::

## Templates and the standard library

### The intuition

Almost all of the standard library is **templates**: code written once for any type, which the
compiler instantiates for each type it is used with. `std::vector<Single>` and
`std::vector<double>` are two classes generated from one template, each as fast as hand-written
code.

### Function and class templates

```cpp
template <typename T>
T clamp_to(T value, T lo, T hi) {
  return value < lo ? lo : (hi < value ? hi : value);
}

double e = clamp_to(612.4, 0.0, 600.0);        // T = double
std::int64_t t = clamp_to<std::int64_t>(5, 0, 3);  // T named explicitly
```

The compiler deduces `T` from the arguments and generates `clamp_to<double>`. A class template
works the same way:

```cpp
template <typename T, std::size_t N>
class History {  // the last N values
 public:
  void add(T v) { values_[next_++ % N] = v; }
  [[nodiscard]] const std::array<T, N>& values() const { return values_; }
 private:
  std::array<T, N> values_{};
  std::size_t next_ = 0;
};

History<float, 64> recent_rates;
```

A template's definition must be visible where it is used, so templates live in headers. In a long
template error, the first "required from here" line names your call. C++20's **concepts** shorten
such errors to one line (Chapters 1 and F2).

### The containers you will use

| Container | What it is | Use it for |
|-------------------------------|-----------------------------------------|-------------------------------------|
| `std::array<T, N>` | N values inline, size fixed at compile time | Small fixed tables, a crystal's neighbors |
| `std::vector<T>` | A growable array on the heap, contiguous | Almost everything: batches, histograms |
| `std::string` | A growable array of `char` | Text, file names |
| `std::unordered_map<K, V>` | A hash table | Lookup by key, counts per crystal |
| `std::map<K, V>` | A sorted tree | Lookup in key order, ranges of keys |
| `std::deque<T>` | Blocks of arrays, cheap at both ends | Rarely; a queue without a size limit |

Start with `std::vector`: contiguous elements keep the caches busy, and it beats the "clever"
containers at most sizes (Chapter F7 measures it). Reserve its capacity when you know the size.
Growing it moves the elements, which **invalidates** every pointer, reference and iterator into it.

### Iterators, algorithms and lambdas

An **iterator** is a generalized pointer: `begin()` points at the first element, `end()` one past
the last. `<algorithm>` and `<numeric>` hold over a hundred algorithms on iterators, and
`std::ranges::` versions take the whole container. A **lambda** is an unnamed function object
written in place; its **capture list** names the local variables it may use:

```cpp
float lo = 435.0F, hi = 585.0F;
auto in_window = [lo, hi](const Single& s) { return s.energy_kev >= lo && s.energy_kev <= hi; };
auto n = std::ranges::count_if(batch, in_window);     // how many in the window
std::erase_if(batch, [&](const Single& s) { return !in_window(s); });  // keep only those
```

`[lo, hi]` captures copies. `[&]` captures by reference, which dangles in a lambda that outlives
the scope (a stored callback, a thread). An algorithm's name says what a loop only does. Exercise
F1.3 answers seven questions about a batch this way, in
`exercises/f1/e3_algorithms/solution/singles.hpp`. Two of them:

```{.cpp include="exercises/f1/e3_algorithms/solution/singles.hpp" from="inline std::size_t count_in_window" to="=}"}
```

```{.cpp include="exercises/f1/e3_algorithms/solution/singles.hpp" from="inline bool time_then_crystal" to="inline void sort_by_time"}
```

Note the comparison `time_then_crystal`. Sorting by time alone leaves equal times in an
unspecified order, which another standard library may change. A total order makes the result
reproducible, so a regression test is possible (Chapter 3).

## Errors

### The intuition

A function can fail in three ways, and C++ has a tool for each:

- The input has no answer (the maximum of an empty batch): a normal outcome.
- A request fails for a reason the caller must handle (a file that does not exist).
- Something went wrong that the nearby code cannot handle at all (memory exhausted, a broken
  invariant).

Mix them up, and code either crashes on ordinary inputs or ignores real failures.

### Exceptions

`throw` leaves each function in turn until a `catch` handles it. On the way, the stack is
**unwound**: every automatic object in every scope left is destroyed. So code that holds its
resources in objects is correct when an exception passes through, without a single `try`:

```cpp
void write_run(const std::string& path, std::span<const Single> singles) {
  auto f = File::open(path, "w");
  if (!f) throw std::runtime_error{"cannot open " + path};
  for (const auto& s : singles) {
    if (!f->write(format(s))) throw std::runtime_error{"write failed: " + path};
  }
  if (!f->close()) throw std::runtime_error{"write failed: " + path};  // the final flush
}  // on every other path, f's destructor closes the file
```

Destructors and moves are `noexcept`; an exception escaping one terminates the program.
Exceptions cost nothing until thrown, then microseconds, so Chapter 1 keeps them off the
per-event path.

### Exception safety

When an exception leaves a function, what state are the objects it touched in? There are three
useful promises:

- **No-throw**: the function never throws (destructors, moves, `swap`).
- **Strong**: if it throws, nothing changed (copy and swap gives it).
- **Basic**: if it throws, nothing leaked and every object is still valid, though values may
  have changed.

Every function must give at least the basic guarantee. The opening scene's leak breaks it: *if a
constructor throws, its destructor does not run, but the members already constructed are
destroyed.* A value or `std::unique_ptr` member cleans up; a raw pointer member does not.

```{.cpp include="exercises/f1/e4_audit_leak/starter/run_log.hpp" snippet="leak"}
```

When `new Index{0}` throws, nothing will ever delete the header. The fix, in Exercise F1.4, is to
make both members values: a class with no destructor at all.

### Error codes and `std::optional`

For outcomes the caller must handle, a return value is clearer than an exception: it is in the
signature and costs nothing. `std::optional<T>` holds a `T` or nothing:

```cpp
std::optional<Single> highest_energy(std::span<const Single> s);

if (auto top = highest_energy(batch)) {
  std::printf("highest: %.1f keV\n", top->energy_kev);
}
```

`std::optional` says *that* there is no value but not *why*. When the reason matters, C++23's
`std::expected<T, E>` holds the value or an error of type `E` (Chapters F2 and 1). Older
interfaces return an error code; mark them `[[nodiscard]]` so that ignoring it is a warning.

### Where each belongs

| Situation | Tool | Example |
|-------------------------------------|----------------------------|----------------------------------------|
| No value is a normal outcome | `std::optional` | The maximum of an empty batch |
| A failure the caller handles, with a reason | `std::expected` or an error code | Decoding a malformed word |
| A failure nobody nearby can handle | An exception | A configuration file that cannot be read at start-up |
| A bug: something that must never happen | An assertion, then a fix | An index past the end of an array |

An assertion is for the programmer's mistakes, never for bad input: release builds remove it.
Input from a file, a network or a user is always checked and reported.

::: box-mistakes
- `catch (...) {}`: an error swallowed is an error hidden from the person who must fix it.
- Throwing from a destructor. During unwinding it terminates the program.
- Returning a sentinel value (`-1`, `0.0`) that is also a valid result.
:::

## Worked example: a batch summary, before and after

Consider a function that summarizes one batch of singles: how many fall in the photopeak window,
and their mean energy. A beginner's first version:

```cpp
// Version 1: a loop, a raw array and a sentinel.
double summarize(Single* singles, int n, int* in_window) {
  double* energies = new double[n];
  int k = 0;
  for (int i = 0; i <= n; ++i) {                 // reads one past the end
    if (singles[i].energy_kev >= 435 && singles[i].energy_kev <= 585) energies[k++] = singles[i].energy_kev;
  }
  *in_window = k;
  if (k == 0) return -1;                         // -1 is "no data", or is it?
  double sum = 0;
  for (int i = 0; i < k; ++i) sum += energies[i];
  return sum / k;                                // energies is never deleted
}
```

Count the problems: a read past the end, a leak on every call, a pointer and a count that can
disagree, an output parameter that may be null, a sentinel, and window limits buried in the code.

```cpp
// Version 2: the same, written with this chapter's tools.
struct Window { float lo; float hi; };
struct Summary { std::size_t in_window; double mean_kev; };

std::optional<Summary> summarize(std::span<const Single> singles, Window w) {
  auto in = [w](const Single& s) { return s.energy_kev >= w.lo && s.energy_kev <= w.hi; };
  std::size_t n = 0;
  double sum = 0.0;
  for (const auto& s : singles | std::views::filter(in)) {
    ++n;
    sum += s.energy_kev;
  }
  if (n == 0) return std::nullopt;
  return Summary{n, sum / static_cast<double>(n)};
}
```

`std::span` carries the pointer and the length together, and the range-based `for` cannot run
past the end. Nothing is allocated, so nothing leaks. The window is a parameter, and the result
says "no data" in its type. Chapter F2 explains `std::views::filter`.

## Exercises {.unnumbered}

**Exercise F1.1 (E): A RAII file handle.** *Goal:* turn a `FILE*` wrapper that relies on callers to
call `close()` into an owner: the destructor closes, copies are deleted, moves transfer and move
assignment closes the old file. *Time:* 45 minutes. Files: `exercises/f1/e1_raii_file/`.

**Exercise F1.2 (M): A rule-of-five buffer with a counting test.** *Goal:* write the four missing
special members of a buffer that owns a `new[]` array: deep copies, stealing moves, copy and swap,
`noexcept` moves. *Time:* 60 minutes. Files:
`exercises/f1/e2_rule_of_five/`.

**Exercise F1.3 (E): Algorithms instead of loops on singles.** *Goal:* answer seven questions about
a batch of singles, each with the standard algorithm that names it. *Time:* 45 minutes. Files:
`exercises/f1/e3_algorithms/`.

**Exercise F1.4 (A): A class that leaks on an exception.** *Goal:* audit a recorded change in which
a coding assistant added a run log with two raw owning pointers and said there was no leak. Write
your findings, each with an input that shows it, in `REVIEW.md`, then fix the class. *Time:* 45
minutes. Files: `exercises/f1/e4_audit_leak/`.

## Reading MiniDAQ {.unnumbered}

Read three short files as a reviewer: who owns what, what can fail, what does the compiler check?

1. **`minidaq/include/minidaq/core/single.hpp`**, the record every pipeline stage passes on.
   `Single` has three members and no special member functions at all (rule of zero). Find the
   three `static_assert`s after it. Which would fail if someone added a `std::string` member, and
   what do the others promise code that copies `Single`s as bytes? (Hint: the first one's message
   names a cache line.) Why is the 8-byte member declared first?
2. **`minidaq/include/minidaq/core/quantity.hpp`**, a class template `Quantity<Tag, Rep>` that
   gives a number its unit. Which operators does it define, and which does it deliberately leave
   out? Why is its constructor `explicit`? `Picoseconds` and `KeV` in `units.hpp` are two
   instantiations of it: what happens at compile time, at the linker and at run time when you add
   a `Picoseconds` to a `KeV`?
3. **`minidaq/include/minidaq/format/raw_single.hpp`** and its `.cpp` in `minidaq/src/format/`.
   `parse_single` takes a `std::span<const std::byte>` and returns `Expected<Single, ParseError>`.
   Which of this chapter's three ways of reporting an error is that, and why not an exception?
   List the `ParseError` values, and say for each whether it is bad input or a bug.

Then read the first section of Chapter 1, "Ownership and lifetime". It starts where this chapter
ends.

## Summary {.unnumbered}

- Each `.cpp` file is compiled into an object file, and the linker joins them. "Undefined
  reference" and "multiple definition" are linker errors about the one definition rule.
- An object has a definite place and lifetime, and copies are real copies. References and raw
  pointers observe; values, containers and `std::unique_ptr` own.
- RAII ties each resource to an object's lifetime, so the destructor releases it on every path.
  Follow the rule of zero; write the five only for a class that manages a resource by hand.
- Templates generate type-specific code; the standard containers and algorithms are templates.
  Start with `std::vector` and with the algorithm that names what you do.
- Use `std::optional` when "no value" is normal, `std::expected` or an error code when the caller
  must handle a reason, and exceptions for failures nobody nearby can handle. Every function
  gives at least the basic exception guarantee.

## Further reading {.unnumbered}

- Bjarne Stroustrup, *A Tour of C++*, 3rd edition, Addison-Wesley, 2022. The whole language in
  about 300 pages, by its designer.
- Bjarne Stroustrup, *Programming: Principles and Practice Using C++*, 3rd edition,
  Addison-Wesley, 2024. A full introduction for a reader new to programming in C++.
- The C++ Core Guidelines, <https://isocpp.github.io/CppCoreGuidelines/>, sections C (classes,
  in particular C.20 and C.21 on the special members), R (resource management) and E (errors).
- cppreference, <https://en.cppreference.com>: "Translation phases", "Definitions and ODR",
  "Lifetime", "The rule of three/five/zero", "Exceptions".
