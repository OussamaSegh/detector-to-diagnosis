# Notes on the solution

**The link error.** The library was built from `calib.cpp` only. A shared library may be linked
with undefined symbols (the dynamic linker might find them in another library at load time), so
`libcalib.so` itself links; the error appears when `calibrate` is linked against it, as
"undefined reference to `gain_for(int)`" in `libcalib.so`. `nm -C` shows `U gain_for(int)` in
`calib.cpp.o` and no file in the library with a `T` for it. Adding `src/gain.cpp` fixes it.

**Visibility.** By default GCC exports every function with external linkage from a shared
library. Everything exported is part of the library's binary interface: a program may come to
depend on it, its name can clash with another library's, and the dynamic linker must resolve it
at load time. `CXX_VISIBILITY_PRESET hidden` compiles with `-fvisibility=hidden`, and the
`CALIB_API` attribute marks the names that are the interface. `VISIBILITY_INLINES_HIDDEN` does
the same for inline functions defined in headers.

**How the program finds the library.** `ldd` shows the path the dynamic linker chose. CMake puts
the build directory in the executable's `RUNPATH` (`readelf -d calibrate`), so it runs from the
build tree; `cmake --install` rewrites it. Without a run path, the loader searches
`LD_LIBRARY_PATH`, the cache of `ldconfig` and the system directories.
