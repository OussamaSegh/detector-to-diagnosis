# Exercise F5.1 (E): A race, found with ThreadSanitizer and fixed two ways

**Goal.** Four threads count hits in one counter, and the total is short. Run the tests in the
`tsan` preset first and read the report: it names the two accesses and the two threads. Then fix
`LockedCounter` with a `std::mutex` and `AtomicCounter` with a `std::atomic`.

**Time.** 30 minutes.

**Acceptance tests** (`tests/test_counter.cpp`):
- one thread counts every hit (the code was "tested" this way);
- four threads with 20,000 hits each give 80,000, with either counter;
- under ThreadSanitizer (`cmake --preset tsan -DMINIDAQ_BUILD_STARTERS=ON`, then
  `ctest --preset tsan -L starter -R f5/e1`), the starter reports a data race and the solution
  reports none.

**Hint.** `std::this_thread::yield()` stands for any work between the read and the write. Do
not remove it: make the read and the write one step that no other thread can split.
