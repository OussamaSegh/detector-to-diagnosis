# Exercise F3.2 (M): A shared library, built, loaded and fixed

**Goal.** `libcalib.so` converts ADC counts to keV, and the program `calibrate` uses it. The
starter's build fails when it links `calibrate`. Read the linker's message, find the cause with
`nm`, and fix the library's target. Then make the library export only its interface: today every
function in it is visible to every program that loads it, including the internal `gain_for`.

**Time.** 45 minutes.

**Acceptance tests** (`tests/test_shared_library.py`; they configure and build the project in a
scratch directory):
- the project builds, and `calibrate` prints `511.0 keV`;
- `libcalib.so` is a shared library that `ldd calibrate` resolves;
- `nm -DC --defined-only libcalib.so` lists `calib_energy(int)` and not `gain_for(int)`.

**Hint.** The linker names the symbol it could not find, and the file that needed it. `nm -C`
on the object files under `CMakeFiles/` shows which file defines what (`T`) and which only uses
it (`U`). For the second part, look up the target properties `CXX_VISIBILITY_PRESET` and
`VISIBILITY_INLINES_HIDDEN`, and read what `CALIB_API` expands to.
