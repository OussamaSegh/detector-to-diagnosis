# Notes on the solution (and on the trace)

**What the trace shows.** After the dynamic loader's `openat`/`mmap` of six libraries, the main
thread (28617) installs its crash handlers (`rt_sigaction` of SIGSEGV, SIGBUS, ...), blocks
SIGINT and SIGTERM with `rt_sigprocmask` before starting any thread, so that every thread
inherits the mask, and starts a first thread (`clone3`). It opens the control socket
(`socket`, `setsockopt`, `bind`, `listen` on descriptor 3), creates an `eventfd` (descriptor 4)
and starts the control thread (28619), which `poll`s both descriptors with a 100 ms timeout. The
main thread prints its banner and waits in `rt_sigtimedwait`. When SIGTERM arrives, the main
thread receives it there, writes 8 bytes to the eventfd to wake the control thread at once,
joins the threads (`futex` waits), closes 3 and 4 and exits with status 0.

**Interrupted calls.** With several threads, strace prints a call in two halves when another
thread's line comes between its start and its end. The parser keeps the first half per pid.

**`ERESTART_RESTARTBLOCK`.** A call interrupted by a signal and restarted by the kernel shows
result `?`; it is not a failure.
