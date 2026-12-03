# Notes on the solution

**`fork`, then `exec`, then `waitpid`.** `fork` copies the process; in the child it returns 0,
in the parent the child's pid. `execv` replaces the child's program and returns only when it
failed. `waitpid` collects the child's status; until it is called, a child that has ended stays
in the process table as a zombie.

**Only async-signal-safe calls in the child.** After `fork` in a process with threads, the child
has one thread and copies of locks that other threads may have held. Allocating memory could
wait for such a lock forever. So the argument array is built and `PATH` is searched before
`fork`, and the child calls only `execv`, `write` and `_exit` (not `exit`, which would run the
parent's `atexit` handlers and flush its buffers twice). `execvp` is not on the list of
`signal-safety(7)`: it searches `PATH` itself, and glibc may allocate while it does.
`posix_spawnp` is the other correct answer: the C library does the search and the start safely.

**The close-on-exec pipe.** A successful `exec` closes the pipe's write end, and the parent's
`read` returns end of file. A failed `exec` writes the `errno` first. This is how a supervisor
tells "the program is missing" (do not restart) from "the program ran and failed" (restart).

**Reading the status.** `WIFEXITED` and `WEXITSTATUS`, `WIFSIGNALED` and `WTERMSIG`. The shell
reports a child killed by signal N as status 128 + N; a supervisor must not confuse the two.

**`std::system` is the wrong tool.** It runs `/bin/sh -c` on one string, so arguments are split
and globbed again (Chapter F3), and it ignores SIGINT and SIGQUIT while it waits.
