```{=latex}
\setcounter{chapter}{1}
\renewcommand{\thechapter}{F\arabic{chapter}}
\renewcommand{\theHchapter}{F\arabic{chapter}}
```

# Modern C++, from C++11 to C++23 {#chf2}

::: box-why
C++ changes every three years, and a medical device codebase that lives for a decade holds all its
dialects: a loop from 2008 next to a range pipeline from 2022. A teammate's `std::ranges::to`, a
C++23 feature, builds on their machine and fails on the build server with
`'to' is not a member of 'std::ranges'`. Both compile with `-std=c++23`; the standard libraries
differ, GCC 14's against GCC 13's. The fix is a decision, not a patch: which compiler the project
uses, and what the code does where a feature is missing.
:::

**Before you start.** Chapter F1, or the equivalent: classes, RAII, templates, the containers and
lambdas. Reading: about 3 hours. Exercises: 3 to 4 hours. Reading MiniDAQ: 45 minutes.

## The running example, in C++98

Every feature in this chapter was added to make real code shorter, safer or faster, so watch each
replace the code it was made for. The running example is the first thing anyone computes from a
list-mode file: the energy spectrum of the singles in a range, and the fraction in the 511 keV
photopeak.

### Before 2011

```cpp
// C++98: the spectrum of the singles in [lo, hi) with n bins.
std::vector<int> spectrum(const std::vector<Single>& singles, float lo, float hi, int n) {
  std::vector<int> h(n, 0);
  for (std::vector<Single>::const_iterator it = singles.begin(); it != singles.end(); ++it) {
    if (it->energy_kev >= lo && it->energy_kev < hi) {
      int bin = static_cast<int>((it->energy_kev - lo) / (hi - lo) * n);
      if (bin == n) bin = n - 1;
      ++h[bin];
    }
  }
  return h;  // C++98: may copy the whole vector, unless the compiler elides it
}
```

It works, and most C++ was written this way for twenty years. A reviewer must check the iterator
type, the loop bounds, the filter and bin arithmetic mixed in one body, and a return that may
copy. Each standard since has removed one of these.

## C++11 to C++17: the modern baseline

C++11 was so large that "modern C++" means everything since. C++14 and C++17 completed it, and a
reviewer expects these features.

### Move semantics and smart pointers

Chapter F1 showed moves: an rvalue reference `T&&` binds to a temporary or a `std::move`d
object. The practical consequence: returning a vector by value costs nothing.
The compiler builds the result in the caller's variable (**copy elision**, guaranteed since C++17
for a returned temporary) or moves it. Output parameters "to avoid the copy" are a C++98 habit.

`std::unique_ptr<T>` (made with `std::make_unique`, C++14) is a single owner, as cheap as a raw
pointer. `std::shared_ptr<T>` counts its owners atomically, so a copy costs a contended memory
operation and nobody can say when the object dies. Chapter 1 says which to use when.

### `auto`, range-based `for`, lambdas and uniform initialization

```cpp
// C++11/14: the same spectrum.
std::vector<int> spectrum(const std::vector<Single>& singles, float lo, float hi, int n) {
  std::vector<int> h(n, 0);
  auto bin_of = [=](float e) { return std::min(static_cast<int>((e - lo) / (hi - lo) * n), n - 1); };
  for (const auto& s : singles) {
    if (s.energy_kev >= lo && s.energy_kev < hi) ++h[bin_of(s.energy_kev)];
  }
  return h;  // moved, or elided
}
```

`auto` deduces a type from the initializer. Use it where the type is obvious or unspeakable (a
lambda, an iterator); spell the type where it documents something (a unit, a width). Brace
initialization (`Single s{1, 2, 3.0F}`) refuses narrowing conversions, such as a `double` into an
`int`. Its trap: braces prefer a `std::initializer_list` constructor, so `std::vector<int> v{10, 0}`
holds 10 and 0, while `v(10, 0)` holds ten zeros.

### `constexpr`, `static_assert` and `enum class`

`constexpr` marks a function that can run at compile time on constant arguments, and
`static_assert` checks a condition at compile time. An `enum class` neither converts to `int` by
accident nor leaks its names into the surrounding scope. Chapter 1 uses all three.

### C++17: structured bindings, `optional`, `variant`, `string_view`

C++17 added the vocabulary types that let an interface say what it means:

```cpp
std::optional<std::size_t> find_crystal(const std::vector<Single>& s, std::uint32_t crystal);

std::map<std::uint32_t, std::size_t> counts = count_per_crystal(batch);
for (const auto& [crystal, n] : counts) {          // structured bindings: name the parts
  std::printf("%u: %zu\n", crystal, n);
}

if (auto pos = find_crystal(batch, 17); pos) {     // if with an initializer
  use(batch[*pos]);
}
```

`std::variant<A, B, C>` is a type-safe union; `std::visit` calls the function for the type it
holds (Chapter F6). `std::string_view` is a pointer and a length into characters someone else
owns: cheap to pass, and able to dangle (Exercise F2.4). `if constexpr` picks a branch at compile
time. **Class template argument deduction** allows `std::vector v{1, 2, 3}` without the template
arguments.

::: box-mistakes
- `std::move` on a `const` object: it cannot move, so it silently copies.
- `return std::move(local);`: it disables copy elision and is never faster.
- A `std::string_view` member or return value that points into a temporary string.
:::

## C++20: the second modernization

C++20 is as large a change as C++11. Concepts, ranges, `std::span` and `std::format` change
everyday code; coroutines and modules change how code can be structured.

### Concepts

A template accepts any type until its body fails to compile, with an error deep inside the
instantiation. A **concept** names the requirement and checks it at the call:

```cpp
template <typename P>
concept SingleProcessor = requires(P p, const Single& s) {
  { p.process(s) } -> std::same_as<bool>;   // must have process(Single) returning bool
};

template <SingleProcessor P>
std::size_t run(P& p, std::span<const Single> batch) {
  return static_cast<std::size_t>(std::ranges::count_if(batch, [&](const Single& s) { return p.process(s); }));
}
```

A type without a `process` member now fails at the call, with an error that names `SingleProcessor`. The
library defines the common concepts (`std::integral`, `std::invocable`, `std::ranges::range`),
and `void f(std::integral auto x)` constrains an `auto` parameter. Chapter 1 constrains MiniDAQ's
event processors this way.

### Ranges and views

A **range** is anything with a `begin` and an `end`. The `std::ranges` algorithms take the whole
range (`std::ranges::sort(v)`), and accept a **projection**, a function applied before the
comparison:

```cpp
std::ranges::sort(batch, {}, &Single::time_ps);                  // sort by time
auto top = std::ranges::max_element(batch, {}, &Single::energy_kev);  // highest energy
```

A **view** is a range that computes its elements lazily from another range, without copying it.
Views compose with `|` into a pipeline that reads in the order the data flows:

```{.cpp include="exercises/f2/e1_ranges_spectrum/solution/spectrum.hpp" snippet="spectrum"}
```

Nothing is computed when the pipeline is built: each element flows through `transform`, `filter`
and `transform` as the `for` loop asks for it. C++23 adds `zip`, `enumerate`, `chunk`, `slide`
and `stride` to the standard views.

Views have two traps. A view that outlives its source dangles. And some views keep state: a
`filter_view` caches its first position on the first `begin()`, so a `const` one cannot be
iterated, and a second pass after changing the elements surprises. Build views where you use them,
use them once, and do not store them.

### `std::span`

`std::span<T>` is a pointer and a length over any contiguous sequence. It replaces the pair
`(const T* data, std::size_t n)` in every interface that uses elements without owning them:

```cpp
std::size_t decode(std::span<const std::byte> in, std::span<Single> out);
```

The caller passes a vector, an array or a `subspan`, and the length travels with the pointer. The
span does not check an index: `operator[]` past the end is undefined behavior (C++26 adds `at()`),
so check an index computed from data against `size()`.

### `std::format`, and comparison with `<=>`

`std::format` (C++20; GCC 13) is type-safe formatting with Python-like replacement fields:

```cpp
std::string line = std::format("run {:>6}: {:10.3f} kcps, {} lost", run, rate_kcps, lost);
```

It checks the format string at compile time and cannot overflow a buffer like `sprintf`. The
**three-way comparison** `<=>` with `= default` writes all six comparisons from the members:

```cpp
struct Version {
  int major, minor, patch;
  friend auto operator<=>(const Version&, const Version&) = default;
};  // Version{2, 3, 0} < Version{3, 0, 0} is true
```

`consteval` (a function that must run at compile time) and `constinit` (a static variable that
must be initialized at compile time) complete C++20's compile-time tools.

### Coroutines: the idea

A **coroutine** is a function that can pause and resume, keeping its locals in a frame of its own;
any function containing `co_yield`, `co_await` or `co_return` is one. C++20 gives only the
machinery. The most common library type is a generator, which produces values as the caller asks.

```{.cpp include="exercises/f2/e3_generator/solution/listmode.hpp" snippet="singles"}
```

Each `co_yield` hands one single to the caller's loop and pauses until the loop's next turn. A
caller that stops after three singles has decoded three records, whatever the file's size. C++23
adds `std::generator<T>` (GCC 14). Exercise F2.3 writes a small `Generator<T>` to show what it
hides. Its core is the **promise type** the compiler talks to:

```{.cpp include="exercises/f2/e3_generator/solution/generator.hpp" snippet="promise"}
```

`initial_suspend` returning `std::suspend_always` makes the generator lazy, `yield_value` stores
the value and pauses, and the iterator's `++` resumes the coroutine. You will rarely write a
promise type, but a debugger will show you one. MiniDAQ does its asynchronous I/O with threads and
an event loop, not coroutines (Chapters F4 and 6).

### Modules: the promise, and why MiniDAQ waits

A **module** replaces the text pasting of `#include` with a compiled interface, read once instead
of re-parsed in every translation unit: faster builds and no macro leakage. But the compiler, the
build system and every dependency must agree on how interfaces are built. CMake 3.28 with Ninja,
GCC 15 and Clang 21 compile named modules, yet `import std;` is still experimental in GCC 15 and in
Ubuntu 26.04's CMake 4.2. So ADR 0046 keeps modules out of MiniDAQ; revisit it with each change of
compiler.

## C++23: finishing C++20

C++23 is smaller and completes C++20. About a third of its library features arrived in GCC 14 or later.
The book's compilers, GCC 15 and Clang 21 with libstdc++ 15 on Ubuntu 26.04, have all of what
follows except `std::mdspan`. The last section says how to check.

### `std::expected` and its monadic operations

`std::expected<T, E>` holds a value or an error, for a failure the caller should handle
(Chapter 1 builds MiniDAQ's error handling on it):

```cpp
enum class ParseError { truncated, negative_time, crystal_out_of_range };

std::expected<Single, ParseError> parse_single(std::span<const std::byte> bytes);

auto r = parse_single(rec);
if (!r) {
  ++errors[std::to_underlying(r.error())];   // count, do not throw
  return;
}
use(*r);
```

The **monadic operations** (`and_then`, `transform`, `or_else`, `transform_error`; GCC 13)
chain steps that can each fail, without an `if` after every step:

```cpp
auto e = parse_single(rec)
             .and_then(check_crystal)                         // another step that can fail
             .transform([](const Single& s) { return s.energy_kev; });  // a step that cannot
```

The first failure skips the rest, and its error comes out at the end. `std::optional` gained the
same operations in C++23.

### Explicit object parameters ("deducing `this`")

A member function can name its object as an explicit first parameter, `this Self&& self`. The
classic use removes the duplicated `const` and non-`const` overloads of an accessor:

```cpp
class Run {
 public:
  template <typename Self>
  auto&& singles(this Self&& self) { return std::forward<Self>(self).singles_; }
 private:
  std::vector<Single> singles_;
};  // one function serves const Run&, Run& and Run&&
```

It also replaces many uses of the curiously recurring template pattern (Chapter F6). MiniDAQ uses
it where it removes a twin, in `Batch<T>::view()`, not as a style rule.

### `std::print` and `std::ranges::to`

`std::print` and `std::println` (GCC 14) write `std::format` output straight to standard output
or a `FILE*`, without a string of your own in between:

```cpp
std::println("run {}: {} singles, {:.1f}% in the photopeak", run, n, 100.0 * fraction);
```

The format string is checked at compile time. One difference from `printf` matters: `std::print`
throws `std::system_error` when it cannot write, so a program's last defence against an exception
must not itself call it.

`std::ranges::to<C>` (GCC 14) collects a range into a container, where C++20 needed a loop:

```cpp
auto energies = batch | std::views::filter(in_peak) | std::views::transform(&Single::energy_kev)
                      | std::ranges::to<std::vector>();
```

Exercise F2.1 uses it where the library has it, and falls back where it does not:

```{.cpp include="exercises/f2/e1_ranges_spectrum/solution/spectrum.hpp" snippet="to"}
```

### `std::mdspan` and the multidimensional subscript

An image or a sinogram is a multidimensional array in one flat buffer. In C++23 `operator[]` may
take several parameters, so `sino[angle, bin]` is valid, and `std::mdspan` views a flat buffer as
an array of any rank:

```cpp
std::vector<float> data(n_angles * n_bins);
std::mdspan sino{data.data(), n_angles, n_bins};   // row-major by default (layout_right)
sino[12, 40] += 1.0F;
```

`std::mdspan` is not in libstdc++ up to GCC 15, the book's compiler. Exercise F2.2 writes the
two-dimensional case by hand: a pointer, the extents and an index formula. A test compares the
two where the library has `<mdspan>`:

```{.cpp include="exercises/f2/e2_sinogram_view/solution/sinogram_view.hpp" snippet="view"}
```

### `std::flat_map` and the small utilities

`std::flat_map<K, V>` (GCC 15) is a sorted map in two vectors: binary search on contiguous
memory, faster than a tree for small maps, with linear-time insertion (Chapter F7 measures it).
Each small addition below replaces a helper every project used to write:

| Feature | What it does |
|-------------------------------|----------------------------------------------------------------|
| `std::to_underlying(e)` | The integer value of an `enum class` value, without a cast that names the type |
| `std::unreachable()` | Tells the compiler a point cannot be reached; reaching it is undefined behavior |
| `std::byteswap(x)` | Reverses the bytes of an integer, for formats in the other byte order |
| `std::move_only_function` | A `std::function` that can hold a move-only callable, such as a lambda owning a `unique_ptr` |
| `if consteval` | Takes one branch when evaluated at compile time, the other at run time |
| `static operator()` | A function object without a `this` pointer, slightly cheaper to call |

MiniDAQ's coding standard warns about `std::unreachable` (rule 1). For a value from a register, a
file or a datagram, "this cannot happen" is a belief, and undefined behavior turns a wrong belief
into anything at all. Keep a defined fallback.

::: box-mistakes
- Ending every `std::expected` chain in `.value()`, which throws on an error and defeats the
  point; handle the error.
- A coroutine that takes a parameter by reference to a temporary: the frame outlives the
  temporary.
- Using a C++23 feature because one compiler accepts it, without checking the project's others.
:::

## What your compiler supports

### Standards ship in pieces

A standard is published once, but compilers implement it over several releases. The compiler and
the library (libstdc++, libc++) are separate projects, and Clang on Linux uses GCC's libstdc++. So
"Clang 21" has Clang 21's *language* features and the installed libstdc++'s *library* features.
The table gives each feature's first release (cppreference, at the time of writing) and what
MiniDAQ's older (GCC 13) and current (Ubuntu 26.04) platforms report:

| Feature | Standard | First GCC (libstdc++) | First Clang (libc++) | GCC 13 | Ubuntu 26.04 |
|---------------------------------|-------|-----------|------------------|-------|-------|
| `std::format` | C++20 | 13 | libc++ 17 | yes | yes |
| Coroutines (language) | C++20 | 10 | all but Windows | yes | yes |
| Modules | C++20 | partial | partial | partial | partial |
| `std::expected` | C++23 | 12 | libc++ 16 | yes | yes |
| Monadic `std::expected` | C++23 | 13 | libc++ 17 | yes | yes |
| Multidimensional `operator[]` | C++23 | 12 | 15 | yes | yes |
| `if consteval` | C++23 | 12 | 14 | yes | yes |
| `std::to_underlying`, `std::byteswap`, `std::unreachable` | C++23 | 11 to 12 | libc++ 13 to 15 | yes | yes |
| `std::move_only_function` | C++23 | 12 | not yet | yes | yes |
| Explicit object parameters | C++23 | 14 | 18 | no | yes |
| `std::print` | C++23 | 14 | libc++ 18 | no | yes |
| `std::ranges::to` | C++23 | 14 | libc++ 17 | no | yes |
| `std::generator` | C++23 | 14 | not yet | no | yes |
| `std::flat_map` | C++23 | 15 | libc++ 20 | no | yes |
| `std::mdspan` | C++23 | 16 | libc++ 18 | no | no |

The last two columns were checked with the feature-test macros of the next section (GCC 15.2
and Clang 21.1 gave the same answers).

One combination caught MiniDAQ up to 2.3: **Clang 18 with libstdc++ 13 has no
`std::expected`**, although both "support" it. libstdc++ enables `<expected>` only when the
compiler reports final C++20 concepts (`__cpp_concepts >= 202002L`), and Clang 18 reports an
earlier level. The header is there, and empty. Clang 21 closes the gap.

### Feature-test macros

Every feature has a macro, defined by `<version>` (library) or by the compiler (language). Its
value is the date of the feature's last change. Test the macro, not the compiler's version:

```cpp
#include <version>

#if defined(__cpp_lib_expected) && __cpp_lib_expected >= 202202L
#include <expected>
template <typename T, typename E> using Expected = std::expected<T, E>;
#else
// a small implementation with the same interface
#endif
```

The macros for this chapter are `__cpp_lib_format`, `__cpp_lib_expected`,
`__cpp_lib_ranges_to_container`, `__cpp_lib_print`, `__cpp_lib_generator`, `__cpp_lib_mdspan`,
`__cpp_lib_flat_map`, `__cpp_explicit_this_parameter` and `__cpp_multidimensional_subscript`.
The box turns this into steps for the question "does our compiler have X?".

::: {.box-steps #steps-f2 title="On the job: check whether the compiler has a feature"}
1. Find the feature's macro: `<version>` defines it for a library feature, the compiler for a
   language feature.
2. Write a program that prints the macros you need.
3. Run it on the build server itself, with the compiler and library that build the product.
4. In the code, test the macro, not the compiler's version, as the listing above does.
:::

### A policy, not a preference

The oldest compiler you must build with sets the limit, and every shim for a missing feature is
code to test and later delete. MiniDAQ's ADR 0035 set the rule for 2.x: a C++23 feature only where
GCC 13 and Clang 18 with libstdc++ 13 both had it and it replaced hand-made code. On the move to
Ubuntu 26.04 in 3.0, ADR 0046 kept the rule with GCC 15 and Clang 21. The same change deleted the
`Expected` shim: the header now refuses a library without `std::expected`.

::: box-regulated
In regulated software the compiler is part of the verified toolchain. A new compiler or standard
library changes every binary, so it is recorded and verified like any other change. The presets,
the warnings and the full test suite run on it before the first line uses a new feature
(Chapters 14 and 32).
:::

## Worked example: the spectrum in C++23

The running example once more, with this chapter's features where they help and nowhere else:

```cpp
struct Binning { float lo; float hi; std::size_t bins; };

[[nodiscard]] std::expected<std::vector<std::size_t>, std::string>
spectrum(std::span<const Single> singles, Binning b) {
  if (b.bins == 0 || !(b.lo < b.hi)) return std::unexpected{std::format("bad binning [{}, {})", b.lo, b.hi)};
  const float width = (b.hi - b.lo) / static_cast<float>(b.bins);
  std::vector<std::size_t> h(b.bins, 0);
  for (float e : singles | std::views::transform(&Single::energy_kev)
                         | std::views::filter([b](float e) { return e >= b.lo && e < b.hi; })) {
    ++h[std::min(static_cast<std::size_t>((e - b.lo) / width), b.bins - 1)];
  }
  return h;
}

// The caller:
if (auto h = spectrum(batch, {0.0F, 800.0F, 80})) {
  std::println("{} singles in range", std::ranges::fold_left(*h, std::size_t{0}, std::plus{}));
} else {
  std::println(stderr, "spectrum: {}", h.error());
}
```

Compare it with the C++98 version. The input is a span. The binning is a named type, and a bad
one is reported with its reason instead of dividing by zero. The filter and the bin arithmetic are
separate. The result is returned, never copied. (`std::ranges::fold_left` is C++23 too.)

## Exercises {.unnumbered}

**Exercise F2.1 (E): The spectrum with ranges and std::ranges::to.** *Goal:* the energies in a
window, an energy histogram and the photopeak fraction, written with views, with a `to_vector` that
uses `std::ranges::to` where the library has it. *Time:* 45 minutes. Files:
`exercises/f2/e1_ranges_spectrum/`.

**Exercise F2.2 (M): A sinogram view in the shape of std::mdspan.** *Goal:* a non-owning
two-dimensional view with C++23's `v[angle, bin]`, a checked `at`, and `row` as a span. *Time:* 60
minutes. Files: `exercises/f2/e2_sinogram_view/`.

**Exercise F2.3 (M): A generator over a list-mode file.** *Goal:* rewrite an eager reader and an
eager filter as coroutines that `co_yield` one single at a time. *Time:* 60 minutes. Files:
`exercises/f2/e3_generator/`.

**Exercise F2.4 (A): A view that dangles.** *Goal:* audit a recorded change that returns a
`std::span` and a `std::string_view` "because they do not copy". Write your findings in `REVIEW.md`
and fix the class. *Time:* 30 minutes. Files:
`exercises/f2/e4_audit_dangling_view/`.

## Reading MiniDAQ {.unnumbered}

Ask of every modern feature: what does it replace, and does it work on every compiler the project
builds with?

1. **`minidaq/include/minidaq/core/expected.hpp`.** Read the comment at the top, then the
   `#if`. What happens on a standard library without `std::expected`, and why is that better
   for MiniDAQ 3.0 than the small implementation the header held until then? Then read ADR 0035
   (`docs/adr/0035-cpp23-baseline.md`) and ADR 0046
   (`docs/adr/0046-ubuntu-2604-and-cpp23-without-the-shim.md`), and list the C++23 features each
   allows and the ones it leaves out, with the reason for each. What had to be true of the
   project's compilers before the shim could be deleted?
2. **`minidaq/include/minidaq/core/quantity.hpp` and `byte_io.hpp`.** Both constrain a template
   with a `requires` clause. What does each accept, and what error would a caller see without
   the constraint? Compare them with the event-processor concepts of Exercise 1.6
   (`exercises/ch01/e6_event_concepts/`).
3. **Any decoder in `minidaq/src/format/`.** Find a place that takes a `std::span` of bytes and
   a place that returns `Expected`. Would a monadic chain (`and_then`, `transform`) make one of
   them clearer? Would it make the error path harder to read?

Then read Chapter 1's section "What C++23 adds, and what it replaces", which states the rules the
production code follows.

## Summary {.unnumbered}

- C++11 to C++17 are the modern baseline. Return values instead of output parameters.
- C++20 changes everyday code with concepts, ranges, `span` and `format`. A view is lazy,
  non-owning and can dangle.
- C++23 completes C++20. Standards ship in pieces: GCC 15 and Clang 21 with libstdc++ 15, the
  book's compilers, have all of this chapter but `mdspan`; GCC 13 lacked `print` and `ranges::to`.
- Test features with the macros of `<version>`, write the shim once, and delete it when the
  project's oldest compiler has the feature. Which features a project uses is a recorded decision.

## Further reading {.unnumbered}

- cppreference, "Compiler support for C++20" and "Compiler support for C++23",
  <https://en.cppreference.com/w/cpp/compiler_support>, and "Feature testing",
  <https://en.cppreference.com/w/cpp/feature_test>.
- The libstdc++ manual, "Implementation Status", <https://gcc.gnu.org/onlinedocs/libstdc++/>,
  and the GCC C++ status page, <https://gcc.gnu.org/projects/cxx-status.html>.
- Scott Meyers, *Effective Modern C++*, O'Reilly, 2014. The C++11 and C++14 features, item by
  item, with their traps.
- Rainer Grimm, *C++20: Get the Details*, Leanpub, 2021. Concepts, ranges, coroutines and
  modules in depth.

