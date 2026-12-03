# Exercise F4.1 (E): A child process supervisor

**Goal.** `run_child` starts a program and says how it ended: it exited with a status, a signal
killed it, or it could not be started at all. The starter runs the command through
`std::system`, which joins the arguments into one shell line and reports only an exit status.
Rewrite it with `fork`, `execv` and `waitpid`, then make `supervise` restart a failing child a
limited number of times.

**Time.** 45 minutes.

**Acceptance tests** (`tests/test_supervisor.cpp`):
- the exit status is reported, and no child is left as a zombie;
- an argument with a space reaches the child as one argument;
- a child killed by SIGTERM or SIGKILL is reported as killed, with the signal;
- a program that does not exist is reported as `exec_failed` with `ENOENT`, unlike a program
  that exits with 127;
- `supervise` stops after the first success, gives up after its limit, and does not restart a
  program that cannot start.

**Hint.** Build the `char*` array and search `PATH` for the program before `fork`: between `fork`
and `exec` the child may only call async-signal-safe functions, and `execvp`, which searches
`PATH` itself, is not one (`signal-safety(7)` lists `execv` and `execve`). To tell "exec failed" from "exited 127", give the child a pipe
opened with `O_CLOEXEC` and let it write its `errno` there when `exec` returns.
