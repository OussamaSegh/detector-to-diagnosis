# Notes on the solution

**What a handler may do.** A signal interrupts the program between any two instructions, also
inside `malloc` or `printf` while they hold a lock. A handler that calls them can deadlock or
corrupt their state. POSIX lists the async-signal-safe functions (`signal-safety(7)`); `printf`,
`exit` and `operator new` are not on the list. The classic safe handler sets a
`volatile std::sig_atomic_t` flag or writes one byte to a pipe, and the program does the work.

**`signalfd` instead of a handler.** With the signals blocked, they stay pending, and the
`signalfd` reads them as data. Nothing runs asynchronously at all, and the check happens where
the program chooses: between two blocks.

**Block before anything else.** A signal that arrives before the mask is set still kills the
process. The worker writes its "ready" byte after the mask is set, so the test (or a supervisor)
never signals too early. In a program with threads, block the signals in `main` before the
first thread starts, so that every thread inherits the mask (MiniDAQ's server does this, then
waits in `sigwait`).

**Exit status 0.** systemd counts a service that exits 0 after SIGTERM as stopped cleanly; one
killed by the signal counts as failed unless the unit says otherwise.
