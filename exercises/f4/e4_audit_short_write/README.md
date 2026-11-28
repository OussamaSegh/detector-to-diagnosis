# Exercise F4.4 (A): A write loop that loses data

**Goal.** Audit the recorded change in `CHANGE.md`: a coding assistant wrote `write_all` and said
that `write(2)` always writes the whole buffer. Find what is wrong before you run anything, write
your findings in `REVIEW.md` (each finding: what, where, the input that shows it, the fix), then
fix `starter/write_all.hpp` until the acceptance tests pass.

**Time.** 45 minutes.

**Acceptance tests** (`tests/test_write_all.cpp`), with a fake disk injected as the write call:
- a disk that takes 3 bytes per call receives all 1000 bytes;
- a call interrupted by a signal (`EINTR`) is retried;
- a full disk after a partial write is reported as `ENOSPC`;
- a call that writes nothing ends the loop instead of spinning;
- a real 70 kB file is written and read back.

The starter passes the last test only, which is the test the transcript ran.

**What to look for.** Read `man 2 write`, section RETURN VALUE, and ask what the list-mode sink
acknowledges when the call returns a number smaller than the size.
