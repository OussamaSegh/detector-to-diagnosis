# C++ and Python: the projector behind a binding {#ch29}

::: box-why
An image shows the hot rod below the center; the phantom has it to the right. The phantom script
used `.T`, which in NumPy changes how an array is read, not where its numbers sit, and the C code
called through `ctypes` read memory as rows. The image was mirrored on the diagonal. This chapter
moves Chapter 28's projector into C++ behind pybind11, tested on both sides: a first C++ version no
faster than NumPy, an array read transposed, and a test that passed with a data race.
:::

**Before you start.** Chapter 3 (threads and data races), Chapter 7 (static analysis and
sanitizers) and Chapter 28 (the projector and OSEM). You need the Python headers (`python3-dev`) and
NumPy. Reading: about 2.75 hours. Exercises: 3.75 hours. Milestone: 5 hours. If time is short, do
Exercises 29.1 and 29.3.

## What moves, and what stays

Measure first. Almost all of Chapter 28's time goes to projection: 57 ms forward and 49 ms back,
with 89 MB of weights for a 128 x 128 image (`measurements/ch29/projector.txt`). In 3D the weights
would not fit in memory. So the projector moves, and only it. The algorithm stays in Python, and the
numpy projector stays as the reference that a test compares on every build (ADR 0024). The ways to
call C++ from Python:

- `ctypes` and `cffi` pass raw pointers; every shape, dtype and layout check is hand-written in
  Python, where nothing enforces it.
- Cython is a language of its own; Numba compiles Python loops at run time.
- pybind11 and its smaller successor nanobind generate the conversions between Python objects and
  C++ types from C++ declarations.

MiniDAQ uses pybind11 3.1.0, pinned by commit, because the C++ side declares what it accepts and
checks it for every caller.

::: {.box-steps #steps-ch29 title="On the job: move a hot loop from Python to C++"}
1. **Measure first**, and move only what costs.
2. **Write a C++ library without Python**, tested under GoogleTest and the sanitizers.
3. **Bind it with pybind11**, checking every array ("Arrays at the boundary").
4. **Release the GIL** while computing ("Exceptions and the GIL").
5. **Run the same tests on both sides**, against the reference ("One set of tests for both
   sides").
:::

## The C++ library

### An interface a binding can call

The library, `recon/`, is C++23 without Python: spans and sizes in, standard exceptions for
anything that does not fit, stated thread guarantees. Its two projections are below; the
constructors above them in `recon/include/recon/joseph.hpp` throw `std::invalid_argument` for sizes
that do not match:

```{.cpp include="recon/include/recon/joseph.hpp" from="// out[k * bins + b] = the line integral" to="std::span<double> image, unsigned threads = 0) const;"}
```

Without Python it runs under GoogleTest and the sanitizers, serves C++ callers without an
interpreter, and leaves the binding one job: checking and converting.

### Weights on the fly

NumPy needed precomputed weights; C++ computes each line's weights as it walks it. The loop of
`walk` in `recon/src/joseph.cpp` is below; the lines before it turn the line into `f0` and `df`:

```{.cpp include="recon/src/joseph.cpp" from="for (std::ptrdiff_t k = 0; k < size; ++k) {" to="=}"}
```

`walk` calls `visit(pixel, weight, t)` for every pixel of a line, `t` being the position along it
(Chapter 39's time of flight uses it). Forward gathers and back scatters through the same call, so
back is the adjoint by construction. Columns or rows are chosen once per view, as in numpy;
deciding per line would make the two differ near 45 degrees.

### Threads

Forward gives each thread a contiguous chunk of lines, one writer per output. In the
backprojection every pixel lies on many lines, so threads would race (Chapter 3); each adds into its
own image, summed in thread order at the end of `back` in `recon/src/joseph.cpp`:

```{.cpp include="recon/src/joseph.cpp" from="// Two lines write to the same pixel" to="mine[p] += w * y[0]; });"}
```

It costs 0.5 MB for four threads; nothing waits, and the same thread count gives the same bits.
`TheThreadsDoNotChangeTheResult` requires bit-for-bit equality forward and for repeated runs, and
agreement to 1e-12 between one thread and four in the backprojection. Exercise 29.2's starter has chunks of `count / threads`,
which lose the remainder and fail every time. It also has a shared output, which fails only on some
runs, but under ThreadSanitizer on every run. CI runs the `tsan` preset for this. Figure [](#fig-ch29-threads)
shows both schemes.

```{.figure #fig-ch29-threads src="book/figures/tikz/ch29/threads.tex" caption="Threads in the projector. The forward projection gives each thread a contiguous chunk of lines; the backprojection gives each thread an image of its own and sums the images in thread order." alt="Left, a bar split into four chunks for threads 0 to 3, with the chunk bounds k times count over threads, so no remainder is lost and each output has one writer. Right, four small images for threads 0 to 3 summed into one, with no lock and the same bits for the same thread count." width="85%"}
```

### Tests in C++

`recon/tests/test_joseph.cpp` tests a small geometry: adjoint, chords, sinusoid, threads, subsets
and refusals, in every preset, including the sanitizers, where the Python module is not built.

## The binding

### pybind11 in the build

pybind11 is fetched at a pinned commit, like GoogleTest:

```{.cmake include="cmake/Dependencies.cmake" from="if(MINIDAQ_BUILD_RECON_PYTHON)" to="=endif()"}
```

`pybind11_add_module(recon_cpp python/recon_cpp.cpp)` builds
`recon_cpp.cpython-313-x86_64-linux-gnu.so`, which loads only into that Python version.
`MINIDAQ_BUILD_RECON_PYTHON` is off in the sanitizer and fuzzing presets, whose instrumented code
would load into an uninstrumented interpreter.

### Arrays at the boundary

A NumPy array is memory with a dtype, a shape and strides, the bytes to the next element along each
dimension. C order stores rows; `a.T` and `np.asfortranarray(a)` store columns; `a[::2, ::3]` skips
elements. Indexing as `row * cols + col` is right only for C order: the opening's mistake,
and Exercise 29.1's starter. Figure [](#fig-ch29-strides) shows both layouts.

```{.figure #fig-ch29-strides src="book/figures/tikz/ch29/strides.tex" caption="Two arrays with the same values and different strides. Indexing the data pointer as row times columns plus column reads the right element only from the C-ordered one." alt="A 2 by 3 array with values a to f. Below it, its memory in C order, a b c d e f, strides 24 and 8, where element 3 is d, right; and in Fortran order, a d b e c f, strides 8 and 16, where element 3 is e, wrong." width="80%"}
```

The module asks pybind11 for exactly what the C++ reads, and checks the rest itself;
`require_shape3` and `view_list` in `recon/python/recon_cpp.cpp` do the same for 3-D arrays and
views:

```{.cpp include="recon/python/recon_cpp.cpp" from="void require_shape(const Array& a" to="=}"}
```

With `py::array_t<double, py::array::c_style | py::array::forcecast>`, pybind11 hands over a
C-contiguous float64 array, converting a copy if needed. The shape is checked before anything is
read, and the error names the expected and the given shapes. Every view is checked against the geometry.

### Exceptions and the GIL

pybind11 turns `std::invalid_argument` and `std::out_of_range` into `ValueError` and `IndexError`,
not a crash. The forward projection then releases the GIL:

```{.cpp include="recon/python/recon_cpp.cpp" snippet="forward"}
```

The global interpreter lock lets one thread at a time run Python. The projector touches no Python
object while computing, so it releases the lock and other Python threads run, say one writing the
previous image. The output is allocated before the release and returned after the lock is retaken.
Figure [](#fig-ch29-boundary) follows one array across the boundary.

```{.figure #fig-ch29-boundary src="book/figures/tikz/ch29/boundary.tex" caption="The binding boundary. pybind11 hands the C++ a C-contiguous float64 array, converting a copy when it must; the module checks the shape, releases the GIL and computes without touching a Python object." alt="Left in a Python band, a NumPy array with dtype, shape and strides, then array_t with c_style and forcecast, which makes a converted copy for another dtype or layout. Right in a C++ band, check ndim and shape, release the GIL, project on threads without Python objects. An arrow back from the shape check says a wrong shape raises a ValueError naming both shapes." width="100%"}
```

## One set of tests for both sides

### The same interface

`tools/recon/project.py` wraps the module in a class with the numpy projector's interface:

```{.python include="tools/recon/project.py" from="class CppProjector:" to="return self._p.back("}
```

OSEM and the tests take either. `load_cpp` finds the module in `MINIDAQ_RECON_CPP`, set by CTest to
the build directory, never a stale one on the path.

### The same tests

`tools/test_recon_cpp.py` runs Chapter 28's tests again with the C++ projector:

```{.python include="tools/test_recon_cpp.py" snippet="same-tests"}
```

Each test class builds its projector with `cls.make`; the subclasses replace it, so every
requirement is verified on both with the same code. Figure [](#fig-ch29-tests) shows how the tests
fit together.

```{.figure #fig-ch29-tests src="book/figures/tikz/ch29/tests.tex" caption="One set of tests for both sides. Chapter 28's tests run on each projector, a comparison on random data holds them to the same numbers, and the C++ library has tests of its own under the sanitizers." alt="Chapter 28's projector tests at the top, with arrows to the numpy Projector, the reference, and the CppProjector of the recon_cpp module. A double arrow between them is the comparison on random data with differences of 4.1e-08 forward, 4.9e-09 back and 1.0e-08 for an OSEM image. C++ tests under ASan, UBSan and TSan point to the C++ projector." width="75%"}
```

### The same numbers

A third set proves them equal on a random image and sinogram, and on an OSEM image:

| Quantity | Largest difference, relative to the largest value |
|---|---:|
| forward, random image | 4.1e-08 |
| back, random sinogram | 4.9e-09 |
| back, 1 thread against 4 | 2.5e-15 |
| OSEM image, 4 iterations of 8 subsets | 1.0e-08 |

: The C++ projector against the numpy projector (`measurements/ch29/projector.txt`, section 1).

The differences come from numpy's float32 weights. The tolerance, 1e-6 of the largest value, is 25
times the largest difference and far below a real mistake: half a view off changes the projection
by about 10%. Random data matters as much: a centered disc cannot reveal a reversed sign and barely
shows a wrong angle, and Exercise 29.3's starter accepts a reversed `s`.

The boundary tests refuse wrong shapes and views, and require Fortran-ordered, transposed, strided
and int32 arrays to give bit for bit what C-ordered float64 gives, with inputs unchanged.

## Projector speed: C++ against numpy

| Projector | Forward | Back |
|---|---:|---:|
| numpy | 57.1 ms | 48.9 ms |
| C++, 1 thread | 33.8 ms | 35.7 ms |
| C++, 2 threads | 20.8 ms | 27.0 ms |
| C++, 4 threads | 14.4 ms | 15.0 ms |

: One projection of MiniDAQ's 2D sinogram, 128 x 128 pixels, median of 7 runs on the reference
machine with 4 CPUs (`measurements/ch29/projector.txt`, section 2).

Four iterations of 8 subsets take 0.18 s on 4 threads against 1.17 s with numpy, without the
89 MB of weights or the 0.5 s to compute them.

The first C++ version was not faster: 66 ms forward against numpy's 62
(`measurements/ch29/first-version.txt`). NumPy's loop is already compiled, and the C++ computed each
step's position with two divisions. Computing it as `f_k = f_0 + k df` halved the time. That C++ is
faster is a measurement, not a property of the language. Figure [](#fig-ch29-speed) shows both
versions.

```{.figure #fig-ch29-speed src="book/figures/plots/ch29/speed.py" caption="One projection of MiniDAQ's 2D sinogram, numpy against the C++ projector on 1, 2 and 4 threads. The first C++ version (grey) was slower than numpy on one thread; computing the position as f_0 + k df made it faster." alt="Two panels of horizontal bars, forward and back projection, in milliseconds. Current: numpy 57 and 49, C++ one thread 34 and 36, two threads 21 and 27, four threads 14 and 15. First C++ version in grey: one thread 66 and 66, two threads 34 and 39, four threads 21 and 24." width="100%" inputs="measurements/ch29/projector.txt measurements/ch29/first-version.txt"}
```

## Call overhead between Python and C++, measured

A reconstruction also pays per crossing: the call, input conversion and output allocation
(`measurements/ch29/crossing.txt`).

### An output without a copy

An OSEM loop allocates a sinogram and an image per subset. `forward` and `back` take an optional
`out`, a caller-owned array written through the buffer protocol without a copy (CR-0034,
SRS-REC-009):

```python
sino = np.empty((192, 227))
image = np.empty((128, 128))
for _ in range(iterations):
    p.forward(x, out=sino)      # the module's Projector, recon_cpp
    p.back(sino, out=image)
```

An output follows the opposite rule from an input. A converted output would receive the result in a
copy that is thrown away, silently. So `out` must already be a float64, C-contiguous, writeable
array of the right shape, or it is refused before a value is written. `rows[:32]` of a larger array
is written in place; a column slice, Fortran order, float32 or read-only is refused, and so is an
output overlapping the input. Exercise 29.4 builds the same rules.

### What one crossing costs

| Call | Time per call |
|---|---:|
| a Python function call | 0.08 µs |
| NumPy `x * 2.0` on 4 x 4 | 1.02 µs |
| `forward` of 4 x 4 pixels, 10 lines | 1.30 µs |
| the same with `out=` | 1.25 µs |

: The cost of a call that computes almost nothing, median of 7 runs of 20,000 calls
(`measurements/ch29/crossing.txt`, section 1).

A call costs about a microsecond, as much as one small NumPy operation, a twenty-thousandth of a 27 ms
projection. Calling once per line would add about 50 ms for 43,584 lines, so the module takes a
whole image, never a line.

| Image | Its conversion alone | Share of one forward projection |
|---|---:|---:|
| C-ordered float64 | 0.1 µs | 0.00% |
| Fortran-ordered float64 | 17.5 µs | 0.06% |
| float32 | 4.5 µs | 0.02% |
| strided view, `big[::2, ::2]` | 6.2 µs | 0.02% |

: The conversion of a 128 x 128 image to C-ordered float64, against one forward projection
(`measurements/ch29/crossing.txt`, section 2).

A conversion costs a few microseconds at 128 x 128 (`np.ascontiguousarray` timed alone); for a
large volume passed many times, convert once before the loop. A new 128 x 128 array takes 0.3 µs,
and backprojecting into a new or an `out` array took 28.8 and 28.4 ms, within the spread
(section 3). So `out` is not for speed here but for a caller who decides where the result goes: a
slice of a larger array, a shared buffer, memory not to be allocated during an acquisition.

### The GIL, measured

A measurement checks the GIL release from outside: a second Python thread counts as fast as it can
while the main thread works.

| While the main thread | Counts per second, median of 5 | Against sleeping |
|---|---:|---:|
| sleeps | 29.5 million | 100% |
| runs 10 forward projections | 26.8 million | 91% |
| runs a Python loop as long | 13.7 million | 46% |

: A Python thread's speed while the main thread sleeps, projects or loops in Python
(`measurements/ch29/crossing.txt`, section 4).

During projections its five runs, 25.0 to 29.4 million, overlap the sleeping ones, 27.7 to 30.1;
during a Python loop it runs at under half speed. Forgetting `py::gil_scoped_release` would put the
second row next to the third.

### The module as a wheel

A physicist's machine needs the module installed for its own Python. Chapter 32 builds a wheel with
scikit-build-core, and `recon.wheel` (SRS-BLD-003) runs `tools/test_recon_cpp.py` against it in an
empty directory. The build tests prove the code; the wheel test proves what is delivered.

## What the boundary costs

Every change goes into both implementations until a decision retires one; until then the
comparison test is the contract. The build needs the Python headers and pybind11, and the sanitizer
builds test the library, not the module, whose checks are tested from Python.

::: box-regulated
- **pybind11 is SOUP.** It is pinned in `cmake/Dependencies.cmake`, in the SOUP list (version 11)
  and the SBOM, and it is a class T3 tool (TL-32); the boundary tests are the evidence for its
  conversions.
- **A second implementation is a change to the tool.** TL-31 now names both projectors, its
  evidence includes the comparison and the C++ tests, and H-13 gains a cause and a control
  (RC-43): the two implementations differ, an array is read in the wrong layout, or lines are lost
  between threads.
- **Requirements for a boundary.** SRS-REC-004 to SRS-REC-006 state what can be checked: the same
  numbers as the reference, the refusal and conversion of arrays, the independence from the
  number of threads. SRS-REC-009 (CR-0034) adds the output the caller gives: written in place,
  or refused before anything is written.
- **The reference is a decision.** Which implementation defines the right answer, and when that
  changes, belongs in an ADR and a change request, not in a commit message (ask your
  team how your organization records a change of reference implementation).
:::

::: box-mistakes
- **Reading `shape(1)` before checking `ndim()`.** The error is about your code, not the call.
- **Writing into an input.** It changes some callers' data and not others', depending on whether
  pybind11 had to copy.
:::

::: box-askteam
1. Which parts of the reconstruction are in C++ or on a GPU, and which in Python? Who decided,
   from which measurements?
2. Which implementation is the reference, and how are the others compared with it?
3. How do the bindings check arrays: shape, dtype, layout? What happens to a Fortran-ordered
   array?
4. Which Python versions is the module built for, and how is it delivered to the machines that
   run it?
5. Do the C++ parts run under the sanitizers in CI? Are the threads tested for reproducibility?
6. Is the binding library on the SOUP list, and who reviews its updates?
:::

## Exercises {.unnumbered}

**Exercise 29.1 (M): A Python boundary that checks what it is given.** *Goal:* write a C++ function
that Python calls through pybind11, and make the boundary safe for any array a caller passes.
*Time:* 60 minutes. Files:
`exercises/ch29/e1_boundary/`.

**Exercise 29.2 (M): Work shared between threads.** *Goal:* share a loop between threads so that
every index is processed exactly once, and add many contributions into one output from several
threads without a data race and with a reproducible result. *Time:* 60 minutes. Files:
`exercises/ch29/e2_threads/`.

**Exercise 29.3 (E): Is the second implementation the same?** *Goal:* write the check that a second
implementation of a projector does what the reference does. *Time:* 45 minutes. Files:
`exercises/ch29/e3_equivalence/`.

**Exercise 29.4 (M): Write into the caller's array, without a copy and without the GIL.** *Goal:*
add into an array the Python caller owns, in place, while other Python threads run, and refuse every
output the C++ could only write by converting it. *Time:* 45 minutes. Files:
`exercises/ch29/e4_in_place/`.

## MiniDAQ milestone: the projector in C++ {.unnumbered}

::: box-milestone
**Goal.** The reconstruction runs with a C++ projector called from Python, which passes the
numpy projector's tests, agrees with it line by line, refuses and converts arrays at the boundary,
and is measured. **Start:** tag `ch28`. **End:** tag `ch29`.
:::

1. Write CR-0015 and ADR 0024. Add three requirements (SRS version
   18) and a risk control under the reconstruction hazard. Add pybind11 to the SOUP list (version
   11), the SBOM's known dependencies and the tool list, and extend the reconstruction tool's
   entry. Update the architecture description (version 15).
2. Add `recon/` with `recon::JosephProjector` and its GoogleTest tests; add it to the static
   analysis.
3. Fetch pybind11, add the option `MINIDAQ_BUILD_RECON_PYTHON` and the module `recon_cpp`;
   install `python3-dev` in CI.
4. Add `project.CppProjector`, `tools/test_recon_cpp.py` and the test `tools.recon_cpp`.
5. Add `measurements/ch29/projector.py` and Exercises 29.1 to 29.4, with the CMake function
   `minidaq_pybind_exercise`.
6. Write the output-array change (CR-0034), add `out` to `forward` and `back`, its
   requirement (SRS version 38) and its two tests. Extend the risk control and the two tool
   entries, and add `measurements/ch29/crossing.py`.

**Definition of done.** `ci/run_all.sh` is green on all six presets, the library's tests pass
under ThreadSanitizer, and static analysis reports nothing. The trace matrix shows SRS-REC-004 to
SRS-REC-006 verified. The C++ projector agrees with the numpy one to 1e-6 and is faster on four
threads, and every starter of the chapter fails. Tag `ch29`.

## Summary {.unnumbered}

- Measure before moving code; move only what takes the time, and keep the old version as the
  reference.
- Forward and back share one `walk`, so they are adjoint by construction; one image per thread
  gives reproducible bits.
- The binding converts inputs with `c_style | forcecast`, checks shapes, and releases the GIL; an
  output is never converted.
- One set of tests runs on both sides, plus a comparison on random data.
- A crossing costs about a microsecond, so each call does a whole projection.

## Further reading {.unnumbered}

- The pybind11 documentation, <https://pybind11.readthedocs.io>: the chapters on NumPy arrays
  (`array_t`, its flags and `unchecked`), exception translation, and the GIL; read the version of
  the documentation that matches the pinned release.
- The NumPy documentation on the memory layout of arrays (strides, C and Fortran order) and on
  the C API, <https://numpy.org/doc/stable/>.
- The nanobind documentation, <https://nanobind.readthedocs.io>, for the alternative and its
  differences from pybind11, and the requirements of its current version.
- The Python documentation on extending and embedding the interpreter, and on the global
  interpreter lock, <https://docs.python.org/3/>.

