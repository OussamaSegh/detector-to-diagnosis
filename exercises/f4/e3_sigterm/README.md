# Exercise F4.3 (M): A clean shutdown on SIGTERM

**Goal.** `process_until_signal` processes blocks until systemd (or a person at the terminal)
asks it to stop with SIGTERM or SIGINT. It must finish the block it is on, write a summary and
return 0. The starter's signal handler calls `printf` and `exit`: the block in progress is cut in
two, the summary is never written, and SIGINT kills the process.

**Time.** 60 minutes.

**Acceptance tests** (`tests/test_worker.cpp`), each in a child process that the test signals as
soon as the worker says it is ready:
- SIGTERM ends the worker with status 0 and a summary that names the signal;
- every block that began also ended, and the summary counts them;
- SIGINT ends it the same way.

**Hint.** Do no work in a signal handler. Block the two signals with `sigprocmask` before the
work starts, and read them from a `signalfd` between two blocks.
