# C++ and Python: the projector behind a binding {#ch29}

::: box-why
Physicists write their algorithms in Python, and they should: corrections, reconstruction loops,
analysis and plots change every week, and NumPy keeps them short. The few loops that take the time
are where C++ earns its place. Moving one across the language boundary is little code and a large
responsibility. At the boundary a wrongly shaped or laid-out array becomes a C++ pointer that reads
the wrong numbers, an exception must become an error the caller can handle, and two implementations
start to drift. This chapter moves Chapter 28's projector into a C++ library, calls it through
pybind11, and runs one set of tests on both sides. You will see a first C++ version no faster than
NumPy, an array the boundary would have read transposed, and a test that passed with a data race.
:::

**A day in the life.** A research group simulates a scan of a CT-derived digital phantom with the
clinical projector, C code called from Python through `ctypes`. The reconstruction shows the hot rod
below the center; the phantom has it to the right. Reconstruction and geometry are both checked and
right. The cause is one line in the phantom script: `.T`, to match the CT's axes. In NumPy that
changes how an array is read, not where its numbers sit in memory. The C code read memory as rows,
so it projected the transpose. Nothing failed: the data were consistent, and the image converged,
plausible and mirrored on the diagonal. The fix is at the boundary. The binding now converts any
layout or refuses it, and a test compares a transposed array with a contiguous one.

**Before you start.** Chapter 3 (threads and data races), Chapter 7 (static analysis and
sanitizers), Chapter 28 (the projector and OSEM). You need the Python headers (`python3-dev`) and
NumPy. Reading: about 2.75 hours. Exercises: 3.75 hours. Milestone: 5 hours. If time is short, do
Exercises 29.1 and 29.3.

## What moves, and what stays

Measure first. In Chapter 28's reconstruction almost all the time goes to the forward projection and
the backprojection. The rest (count ratios, the update, subsets, corrections) is a few array
operations per subset. The numpy projector takes 57 ms forward and 49 ms back for MiniDAQ's 2D
sinogram on the reference machine, and keeps 89 MB of weights for a 128 x 128 image
(`measurements/ch29/projector.txt`). A 3D reconstruction adds the oblique planes, many times the
lines, and its weights would not fit in memory.

So the projector moves, and only the projector. The algorithm stays in Python, where physicists
read, change and test it. The numpy projector stays as the reference: the C++ one must give the same
numbers, and a test checks it on every build (ADR 0024).

There are several ways to call C++ from Python:

- `ctypes` and `cffi` call a C function with raw pointers and lengths; every shape, dtype and layout
  check is hand-written on the Python side, where nothing enforces it.
- Cython is a language of its own; Numba compiles Python loops at run time.
- pybind11 and its smaller successor nanobind generate the conversions between Python objects and
  C++ types from C++ declarations.

MiniDAQ uses pybind11 3.1.0, pinned by commit like every dependency, because the C++ side declares
what it accepts and checks it for every caller.

## The C++ library

### An interface a binding can call

The library, `recon/`, is plain C++23 with no Python in it. Its interface takes spans and sizes,
throws standard exceptions for anything that does not fit, and states its thread guarantees:

```{.cpp include="recon/include/recon/joseph.hpp" snippet="api"}
```

Keeping Python out has three advantages. The library is tested with GoogleTest like the rest of
MiniDAQ, under the sanitizers. A C++ program, such as a future reconstruction server, can call it
without an interpreter. And the binding stays a thin layer with one job: checking and converting.

### Weights on the fly

The numpy projector precomputes its weights because NumPy is fast only on whole arrays. C++ computes
each line's weights as it walks it, and keeps nothing but the lines:

```{.cpp include="recon/src/joseph.cpp" snippet="walk"}
```

`walk` is a template that calls `visit(pixel, weight, t)` for every pixel of a line, with `t` the
step's position along it (Chapter 39's time of flight uses it). Forward gathers with it and back
scatters with it. Both call the same function with the same arguments, so back is the adjoint of
forward by construction. `walk` chooses columns or rows once per view, from the view's mean
direction, as the numpy projector does. Deciding per line would make the two differ near 45 degrees.

### Threads

The lines are independent, so the forward projection gives each thread a contiguous chunk, and
exactly one thread writes each output value. The backprojection is harder: every pixel lies on many
lines, so two threads adding into one image would race. Each thread adds into its own image, and the
images are summed in thread order:

```{.cpp include="recon/src/joseph.cpp" snippet="back"}
```

The cost is one image per thread, 0.5 MB for four threads at 128 x 128. The gain: no thread waits,
there is no lock, and runs with the same thread count give the same result. Between thread counts it
differs only by rounding, since floating-point addition is not associative.
`TheThreadsDoNotChangeTheResult` requires bit-for-bit equality for the forward projection, equal bits
for repeated runs, and 1e-12 between one thread and four for the backprojection. Exercise 29.2 has
you write both halves. Its starter has the two classic mistakes: chunks of `count / threads` that
lose the remainder, and threads sharing one output. The first fails the test every time, the second
only on some runs. ThreadSanitizer reports it on every run, which is why CI runs the library's tests
under the `tsan` preset.

Figure [](#fig-ch29-threads) shows both schemes.

```{.figure #fig-ch29-threads src="book/figures/tikz/ch29/threads.tex" caption="Threads in the projector. The forward projection gives each thread a contiguous chunk of lines; the backprojection gives each thread an image of its own and sums the images in thread order." alt="Left, a bar split into four chunks for threads 0 to 3, with the chunk bounds k times count over threads, so no remainder is lost and each output has one writer. Right, four small images for threads 0 to 3 summed into one, with no lock and the same bits for the same thread count." width="85%"}
```

### Tests in C++

`recon/tests/test_joseph.cpp` tests the library on a geometry small enough to know the answers: the
dot-product test, a disc's chords, an off-center point's sinusoid, the threads, a subset as its
views' rows, and the refusal of every input that does not fit. They run in every preset, including
the sanitizers, where the Python module is not built.

## The binding

### pybind11 in the build

pybind11 is fetched at a pinned commit, like GoogleTest:

```{.cmake include="cmake/Dependencies.cmake" from="if(MINIDAQ_BUILD_RECON_PYTHON)" to="=endif()"}
```

`pybind11_add_module(recon_cpp python/recon_cpp.cpp)` builds a shared object named for the Python
that will load it, `recon_cpp.cpython-313-x86_64-linux-gnu.so` on the reference machine. A module
built for one Python version does not load into another. `MINIDAQ_BUILD_RECON_PYTHON` is on by
default and off in the sanitizer and fuzzing presets, whose instrumented code would load into an
uninstrumented interpreter.

### Arrays at the boundary

A NumPy array is a block of memory with a dtype, a shape and strides: the bytes to step for the next
element along each dimension. Equal values can have different strides. A C-ordered array stores rows
one after another; `a.T` and `np.asfortranarray(a)` store columns; `a[::2, ::3]` skips elements.
Indexing the data pointer as `row * cols + col` is right only for a C-ordered array. That is the day
in the life's mistake, and Exercise 29.1's starter.

Figure [](#fig-ch29-strides) shows the same six values in the two layouts.

```{.figure #fig-ch29-strides src="book/figures/tikz/ch29/strides.tex" caption="Two arrays with the same values and different strides. Indexing the data pointer as row times columns plus column reads the right element only from the C-ordered one." alt="A 2 by 3 array with values a to f. Below it, its memory in C order, a b c d e f, strides 24 and 8, where element 3 is d, right; and in Fortran order, a d b e c f, strides 8 and 16, where element 3 is e, wrong." width="80%"}
```

The module asks pybind11 for exactly what the C++ reads, and checks the rest itself:

```{.cpp include="recon/python/recon_cpp.cpp" snippet="check"}
```

The array type is `py::array_t<double, py::array::c_style | py::array::forcecast>`. pybind11 then
hands the function a C-contiguous float64 array: the caller's own if it is one, otherwise a converted
copy. The shape is checked before anything is read, and the error names the expected and given
shapes, so the caller knows which array was wrong. A list of views becomes a vector, and every view
is checked against the geometry.

### Exceptions and the GIL

The C++ throws `std::invalid_argument` and `std::out_of_range`; pybind11 turns them into Python's
`ValueError` and `IndexError`. A caller's mistake becomes an exception they can catch and read, not
an interpreter crash. The forward projection then releases the GIL:

```{.cpp include="recon/python/recon_cpp.cpp" snippet="forward"}
```

The global interpreter lock lets one thread at a time run Python code. While computing, the
projector holds no Python object and calls no Python function, so it releases the lock and other
Python threads can run, for example one writing the previous image to disk. The arrays it reads stay
alive, because the call holds references. Without the lock the C++ may not touch any Python object:
create, change, or raise. The output array is allocated or checked before the lock is released and
returned after it is retaken.

Figure [](#fig-ch29-boundary) follows one array across the boundary.

```{.figure #fig-ch29-boundary src="book/figures/tikz/ch29/boundary.tex" caption="The binding boundary. pybind11 hands the C++ a C-contiguous float64 array, converting a copy when it must; the module checks the shape, releases the GIL and computes without touching a Python object." alt="Left in a Python band, a NumPy array with dtype, shape and strides, then array_t with c_style and forcecast, which makes a converted copy for another dtype or layout. Right in a C++ band, check ndim and shape, release the GIL, project on threads without Python objects. An arrow back from the shape check says a wrong shape raises a ValueError naming both shapes." width="100%"}
```

## One set of tests for both sides

### The same interface

`tools/recon/project.py` wraps the module in a class with the numpy projector's interface:

```{.python include="tools/recon/project.py" snippet="cpp"}
```

OSEM, the measurements and the tests take either projector. `load_cpp` finds the module in the
directory `MINIDAQ_RECON_CPP` names, which CTest sets to the build directory, so a test never picks
up a stale module elsewhere on the path.

### The same tests

Chapter 28's Python tests define the projector: two angles per view, the adjoint, the chords, the
sinusoid, the likelihood, noiseless data, unmeasured bins, the subsets. `tools/test_recon_cpp.py`
runs them again with the C++ projector:

```{.python include="tools/test_recon_cpp.py" snippet="same-tests"}
```

Each test class of `test_recon.py` builds its projector with `cls.make`, the numpy `Projector` by
default. The subclasses replace it, and unittest runs every inherited test on the C++ projector. A
requirement verified on one implementation is now verified on both, with the same code.

Figure [](#fig-ch29-tests) shows how the three kinds of tests fit together.

```{.figure #fig-ch29-tests src="book/figures/tikz/ch29/tests.tex" caption="One set of tests for both sides. Chapter 28's tests run on each projector, a comparison on random data holds them to the same numbers, and the C++ library has tests of its own under the sanitizers." alt="Chapter 28's projector tests at the top, with arrows to the numpy Projector, the reference, and the CppProjector of the recon_cpp module. A double arrow between them is the comparison on random data with differences of 4.1e-08 forward, 4.9e-09 back and 1.0e-08 for an OSEM image. C++ tests under ASan, UBSan and TSan point to the C++ projector." width="75%"}
```

### The same numbers

Those tests prove each projector right on its own. A third set proves them equal: forward and back
projections of a random image and sinogram on MiniDAQ's geometry, compared line by line, and an OSEM
image from each.

| Quantity | Largest difference, relative to the largest value |
|---|---:|
| forward, random image | 4.1e-08 |
| back, random sinogram | 4.9e-09 |
| back, 1 thread against 4 | 2.5e-15 |
| OSEM image, 4 iterations of 8 subsets | 1.0e-08 |

: The C++ projector against the numpy projector (`measurements/ch29/projector.txt`, section 1).

The differences come from the numpy projector's float32 weights, about seven significant digits; the
C++ one uses double. The tolerance is 1e-6 relative to the largest value: 25 times the largest
difference found, and far below the smallest real mistake. An angle half a view off changes the
projection by more than 10%. Random data matters as much as the tolerance. A centered disc projects
to the same symmetric profile in every view, so it cannot reveal a wrong angle or reversed sign;
Exercise 29.3's starter compares on a disc and accepts both.

The boundary has its own tests. Wrongly shaped arrays and nonexistent views are refused, with the
shapes in the message. Fortran-ordered, transposed, strided and int32 arrays give bit for bit what a
C-ordered float64 one gives. Inputs stay unchanged, and outputs are new arrays unless the caller
gives one.

## Projector speed: C++ against numpy

| Projector | Forward | Back |
|---|---:|---:|
| numpy | 57.1 ms | 48.9 ms |
| C++, 1 thread | 33.8 ms | 35.7 ms |
| C++, 2 threads | 20.8 ms | 27.0 ms |
| C++, 4 threads | 14.4 ms | 15.0 ms |

: One projection of MiniDAQ's 2D sinogram, 128 x 128 pixels, median of 7 runs on the reference
machine with 4 CPUs (`measurements/ch29/projector.txt`, section 2).

Four iterations of 8 subsets take 0.18 s with the C++ projector on 4 threads and 1.17 s with numpy.
The C++ projector keeps no weights, which also saves the 89 MB and the 0.3 to 0.6 s numpy spends
computing them.

The first C++ version was not faster: 66 ms forward on one thread, against numpy's 62
(`measurements/ch29/first-version.txt`). NumPy's loop over precomputed weights is already compiled,
and the first C++ version computed each step's position with two divisions. The position across the
line is linear in the step, `f_k = f_0 + k df`, and computing it so halved the time. The move to C++
made threads and the memory saving possible; a measurement found the arithmetic that mattered. That
C++ is faster is a measurement, not a property of the language.

Figure [](#fig-ch29-speed) puts both versions side by side.

```{.figure #fig-ch29-speed src="book/figures/plots/ch29/speed.py" caption="One projection of MiniDAQ's 2D sinogram, numpy against the C++ projector on 1, 2 and 4 threads. The first C++ version (grey) was slower than numpy on one thread; computing the position as f_0 + k df made it faster." alt="Two panels of horizontal bars, forward and back projection, in milliseconds. Current: numpy 57 and 49, C++ one thread 34 and 36, two threads 21 and 27, four threads 14 and 15. First C++ version in grey: one thread 66 and 66, two threads 34 and 39, four threads 21 and 24." width="100%" inputs="measurements/ch29/projector.txt measurements/ch29/first-version.txt"}
```

## Call overhead between Python and C++, measured

The table above times whole projections. A reconstruction also pays per crossing: the call, any
input conversion, and every output allocation. This section measures each, and the GIL release
(`measurements/ch29/crossing.txt`).

### An output without a copy

An OSEM loop of 8 subsets allocates a new sinogram and image for every subset of every iteration.
The module's `forward` and `back` take an optional `out`: a caller-owned array that receives the
projection and is returned (CR-0034, SRS-REC-009). The C++ writes through the array's data pointer
(the buffer protocol), so the caller's memory is the output, with no copy on either side:

```python
sino = np.empty((192, 227))
image = np.empty((128, 128))
for _ in range(iterations):
    p.forward(x, out=sino)      # the module's Projector, recon_cpp
    p.back(sino, out=image)
```

The rule for an output is the opposite of an input's. An input may be converted, because the copy
has the same values and is only read. An output may not: the projection would go into the copy and
be thrown away, the caller's array would keep its old values, and no error would say so. So `out` is
never converted. It must already be a float64, C-contiguous, writeable NumPy array of the result's
shape; anything else is refused, with the reason, before a value is written. C-contiguous rows of a
larger array, `rows[:32]`, are written in place. A column slice, a Fortran-ordered array, a float32
one and a read-only one are refused. The projector reads its input while writing its output, so an
output that overlaps the input is refused too. Exercise 29.4 builds the same rules into a function of
its own.

### What one crossing costs

| Call | Time per call |
|---|---:|
| a Python function call | 0.08 µs |
| NumPy `x * 2.0` on 4 x 4 | 1.02 µs |
| `forward` of 4 x 4 pixels, 10 lines | 1.30 µs |
| the same with `out=` | 1.25 µs |

: The cost of a call that computes almost nothing, median of 7 runs of 20,000 calls
(`measurements/ch29/crossing.txt`, section 1).

A call costs about a microsecond: parse the arguments, check the array, release and retake the GIL.
That is one small NumPy operation, and about one twenty-thousandth of a projection of MiniDAQ's
sinogram (27 ms on one thread in the same run). The boundary is cheap when each call does a lot of
work. A loop calling the module once per line would add about 50 ms for 43,584 lines to a projection
of 27. So the module takes a whole image and its views, never a line.

| Image | Its conversion alone | Share of one forward projection |
|---|---:|---:|
| C-ordered float64 | 0.1 µs | 0.00% |
| Fortran-ordered float64 | 17.5 µs | 0.06% |
| float32 | 4.5 µs | 0.02% |
| strided view, `big[::2, ::2]` | 6.2 µs | 0.02% |

: The conversion of a 128 x 128 image to C-ordered float64, against one forward projection
(`measurements/ch29/crossing.txt`, section 2).

A conversion copies the image once: a few microseconds at 128 x 128, less than the projection's own
spread, so the table times `np.ascontiguousarray` alone. Here it costs nothing worth avoiding. For a
large volume passed many times, the caller converts once before the loop.

The allocation `out` saves is smaller still. A new 128 x 128 array takes 0.3 µs, and backprojecting
into a new array or an `out` array took 28.8 and 28.4 ms, within the spread (section 3). So `out` is
not there for speed here. It is for the caller who must decide where the result goes: a slice of a
larger array, a buffer shared with another program, memory that must not be allocated during an
acquisition. The measurement says which reason applies; here it is the second.

### The GIL, measured

The code says the projector releases the GIL. A measurement checks it from outside: a second Python
thread counts as fast as it can while the main thread works, and the count shows whether that work
held the lock.

| While the main thread | Counts per second, median of 5 | Against sleeping |
|---|---:|---:|
| sleeps | 29.5 million | 100% |
| runs 10 forward projections | 26.8 million | 91% |
| runs a Python loop as long | 13.7 million | 46% |

: A Python thread's speed while the main thread sleeps, projects or loops in Python
(`measurements/ch29/crossing.txt`, section 4).

During the projections the other thread runs almost as fast as during sleep: its five runs, 25.0 to
29.4 million, overlap the sleeping ones, 27.7 to 30.1. During a Python loop it runs at under half
speed, because the threads take turns with the lock. A module that forgot `py::gil_scoped_release`
would put the second row next to the third.

### The module as a wheel

The module is built for the build directory's Python, and `MINIDAQ_RECON_CPP` points the tests at
it. A physicist's machine needs it installed, for the Python and NumPy it will run with. Chapter 32
builds a wheel from the same CMake project with scikit-build-core. The test `recon.wheel`
(SRS-BLD-003) installs it into an empty directory and runs `tools/test_recon_cpp.py` against the
installed module, `out` and its refusals included, with nothing of the build tree on the path. The
build-directory tests prove the code; the wheel test proves what is delivered.

## What the boundary costs

Two implementations of one algorithm must be kept the same. Every change goes into both, until a
decision retires the numpy one and makes the C++ one the reference; until then the comparison test
is the contract. The build needs the Python headers and pybind11, and the module is built for the
Python of the machine that runs the reconstruction. The sanitizer builds test the library, not the
module; the module's own checks are tested from Python.

::: box-regulated
- **pybind11 is SOUP.** It is pinned by commit in `cmake/Dependencies.cmake`, listed in section 2
  of the SOUP list (version 11) and in the SBOM's known dependencies, and recorded as a tool of
  class T3 (TL-32): the conversions it generates sit between the physicists' arrays and the
  projector of every image. The boundary tests are the evidence that its conversions do what the
  binding declares.
- **A second implementation is a change to the tool.** TL-31 now names both projectors, its
  evidence includes the comparison and the C++ tests, and H-13 gains a cause and a control
  (RC-43): the two implementations differ, an array is read in the wrong layout, or lines are lost
  between threads.
- **Requirements for a boundary.** SRS-REC-004 to SRS-REC-006 state what can be checked: the same
  numbers as the reference, the refusal and conversion of arrays, the independence from the
  number of threads. SRS-REC-009 (CR-0034) adds the output the caller gives: written in place,
  or refused before anything is written.
- **The reference is a decision.** Which implementation defines the right answer, and when that
  changes, belongs in an ADR and a change request, not in a commit message (assumption: confirm
  with team how your organization records a change of reference implementation).
:::

::: box-mistakes
- **Indexing the data pointer of any array.** Only a C-ordered array has its rows in a row. Ask
  for `c_style | forcecast`, or index with strides.
- **Reading `shape(1)` before checking `ndim()`.** The error is about your code, not the call.
- **Writing into an input.** It changes some callers' data and not others', depending on whether
  pybind11 had to copy.
- **Converting an output.** The result goes into the converted copy and is lost, without an
  error. Accept only an output that can be written as it is, and refuse the rest.
- **An output that overlaps the input.** The projector reads values it has already overwritten.
- **Touching Python objects without the GIL.** Allocate before releasing it, return after taking
  it back.
- **Chunks of `count / threads`.** The remainder is lost. Use `count * k / threads`.
- **Threads sharing one output.** A data race that passes most test runs. Give each thread its own
  and run the tests under ThreadSanitizer.
- **Comparing two implementations on a symmetric object.** A centered disc cannot see an angle or
  a sign. Use random data, both directions, and a tolerance from the precision you expect.
- **Assuming C++ is faster.** The first version was not. Measure.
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
*Time:* 60 minutes. The starter, the acceptance tests and the hints are in
`exercises/ch29/e1_boundary/`.

**Exercise 29.2 (M): Work shared between threads.** *Goal:* share a loop between threads so that
every index is processed exactly once, and add many contributions into one output from several
threads without a data race and with a reproducible result. *Time:* 60 minutes. The starter, the
acceptance tests and the hints are in `exercises/ch29/e2_threads/`.

**Exercise 29.3 (E): Is the second implementation the same?** *Goal:* write the check that a second
implementation of a projector does what the reference does. *Time:* 45 minutes. The starter, the
acceptance tests and the hints are in `exercises/ch29/e3_equivalence/`.

**Exercise 29.4 (M): Write into the caller's array, without a copy and without the GIL.** *Goal:*
add into an array the Python caller owns, in place, while other Python threads run, and refuse every
output the C++ could only write by converting it. *Time:* 45 minutes. The starter, the acceptance
tests and the hints are in `exercises/ch29/e4_in_place/`.

## MiniDAQ milestone: the projector in C++ {.unnumbered}

::: box-milestone
**Goal.** The reconstruction runs with a C++ projector called from Python, which passes the
numpy projector's tests, agrees with it line by line, refuses and converts arrays at the boundary,
and is measured. **Start:** tag `ch28`. **End:** tag `ch29`.
:::

1. Write change request CR-0015 and ADR 0024; add SRS-REC-004 to SRS-REC-006 (SRS version 18),
   RC-43 under H-13, pybind11 to the SOUP list (version 11), the SBOM's known dependencies and the
   tool list (TL-32), and extend TL-31; update the architecture description (version 15).
2. Add `recon/` with `recon::JosephProjector` and its GoogleTest tests; add it to the static
   analysis.
3. Fetch pybind11, add the option `MINIDAQ_BUILD_RECON_PYTHON` and the module `recon_cpp`;
   install `python3-dev` in CI.
4. Add `project.CppProjector`, `tools/test_recon_cpp.py` and the test `tools.recon_cpp`.
5. Add `measurements/ch29/projector.py` and Exercises 29.1 to 29.4, with the CMake function
   `minidaq_pybind_exercise`.
6. Write CR-0034 and add `out` to `forward` and `back`, SRS-REC-009 (SRS version 38) and its two
   tests; extend RC-43, TL-31 and TL-32; add `measurements/ch29/crossing.py`.

**Definition of done.** `ci/run_all.sh` is green on all six presets, the library's tests pass
under ThreadSanitizer, and static analysis reports nothing; the trace matrix shows SRS-REC-004 to
SRS-REC-006 verified; the C++ projector agrees with the numpy one to 1e-6 and is faster on four
threads; every starter of the chapter fails. Tag `ch29`.

## Summary {.unnumbered}

- Measure before moving code: the projector took nearly all of the reconstruction's time, so it
  moved, and the algorithm stayed in Python.
- `recon/` is a C++23 library with no Python, its own tests, and weights computed on the fly. Its
  forward and back call the same `walk`, so they are adjoint by construction.
- The threads share the lines; the backprojection adds into an image per thread and sums them in
  a fixed order: no race, no lock, reproducible bits for a given number of threads.
- The pybind11 module checks every array's shape, converts other dtypes and layouts with
  `c_style | forcecast`, translates C++ exceptions into Python ones, returns new arrays and
  releases the GIL while it computes.
- The numpy projector's tests run on the C++ projector, and the two agree to 4e-8 forward and
  5e-9 back; the tolerance is 1e-6, on random data.
- On one thread the first C++ version was as slow as NumPy; without the division per step it took
  34 ms against 57, and 14 ms on four threads. A reconstruction of 4 iterations of 8 subsets went
  from 1.17 s to 0.18 s.
- `out` writes a projection into the caller's own array through the buffer protocol. It is never
  converted, and an output that is not already a writeable, C-contiguous float64 array of the
  right shape, or that overlaps the input, is refused before a value is written.
- A call into the module costs about a microsecond, a conversion of a 128 x 128 image a few, and
  an allocation less than one, against 27 ms for a projection: the boundary is cheap because each
  call does a whole projection. A Python thread runs at 91% of its speed while the projector
  computes and at 46% while a Python loop runs.
- pybind11 3.1.0 is SOUP and tool TL-32; SRS-REC-004 to SRS-REC-006, SRS-REC-009 and RC-43 cover
  the second implementation and its boundary.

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

