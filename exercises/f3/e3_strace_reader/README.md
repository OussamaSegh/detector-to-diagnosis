# Exercise F3.3 (M): An strace of the server, read line by line

**Goal.** `tests/server.strace` is a recorded `strace -f -tt` of `minidaq_server`, from its start
to the SIGTERM that stopped it. Read it first, by eye, with Chapter F3 open: find the socket, the
`eventfd`, the threads, the `poll` loop and the signal. Then write `strace_reader.py`, which
answers the same questions for any trace: the calls (joining the halves that another thread
interrupted), their counts, the failures, the threads, the signals, the exit codes and the file
descriptors that are open.

**Time.** 90 minutes, of which 30 for reading the trace.

**Acceptance tests** (`tests/test_strace_reader.py`): parsing of complete, failed, interrupted
and non-returning calls; on the server's trace: three threads, the control thread's `poll` on
descriptors 3 and 4, a socket on 3 and an eventfd on 4 that are closed before the exit, the
expected failures, the SIGTERM taken by `rt_sigtimedwait` in the main thread, and exit status 0
everywhere.

**Hint.** Match whole lines with `re.fullmatch`, never `match` with `^...$` (MiniDAQ's coding
standard, rule 3.6). Keep the first half of an unfinished call per pid until its resumed half
arrives.
