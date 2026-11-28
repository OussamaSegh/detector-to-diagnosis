```{=latex}
\setcounter{chapter}{3}
\renewcommand{\thechapter}{F\arabic{chapter}}
\renewcommand{\theHchapter}{F\arabic{chapter}}
```

# Linux systems programming: the kernel's interface from C++ {#chf4}

::: box-why
An acquisition program spends its life talking to the kernel. It reads packets from a socket,
writes list-mode files, waits for a command, a timer and a detector at once, starts helper
processes and stops cleanly when systemd tells it to. Each of these is a system call with rules
that the C++ standard library does not show you: a write that writes only part of the data, a
signal that interrupts a call, a descriptor that leaks into a child. This chapter teaches those
rules, and how to wrap each call so that the rest of the program cannot get them wrong.
:::

**A day in the life.** After a power cut on a test bench, the last list-mode file of a run is
shorter than the log says it should be. The log has "block 812 written" for every block, and the
file ends in the middle of block 790. Two things were wrong. The write function returned success
when `write(2)` had written only part of a block, and nothing called `fsync`, so the blocks that
were "written" were still in the kernel's page cache when the power went. A block on a medical
device is written when it is on the disk, and the program can say so only if it asked the
kernel. You will audit that write function in Exercise F4.4.

## Learning objectives {.unnumbered}

After this chapter you can:

1. Start a process with `fork` and `exec`, wait for it and read how it ended, and explain zombies
   and the difference between a process and a thread.
2. Use file descriptors correctly: `errno`, short reads and writes, `EINTR`, `O_CLOEXEC`, and
   `fsync` for data that must survive a crash.
3. Handle signals safely: masks, async-signal safety, `signalfd`, `SIGPIPE`, and a clean
   shutdown on `SIGTERM`.
4. Write an event loop with `poll` or `epoll` that waits for sockets, timers and other threads,
   and explain level and edge triggering.
5. Share memory between processes with `mmap`, and write a TCP server and client with framing.

## Prerequisites and estimated time {.unnumbered}

Chapters F1 to F3: classes and RAII, `std::expected`, the shell and `strace`. Reading: about 3
hours. Exercises: 4 to 5 hours. Reading MiniDAQ: 1 hour.

## Processes

### The intuition

A process is a running program with its own memory, its own descriptors and its own identity, a
process id. The kernel keeps them apart: one process cannot read another's memory, and if it
crashes, the others go on. A thread is a second line of execution *inside* a process: it shares
the memory and the descriptors, and a crash in one thread ends them all. MiniDAQ runs as one
process with several threads, because its stages share buffers of millions of events. A
supervisor that starts a decoder it does not trust would start a process instead.

### `fork`, `exec` and `wait`

Unix makes a new process in two steps. `fork()` copies the calling process: afterwards there are
two, which differ only in what `fork` returned, 0 in the child and the child's pid in the parent.
`execvp(file, argv)` then replaces the child's program with another one; it returns only if it
failed. The parent calls `waitpid` to learn how the child ended.

```{.cpp include="exercises/f4/e1_supervisor/solution/supervisor.hpp" snippet="run"}
```

Three things in that listing are rules, not style.

- **The child does almost nothing between `fork` and `exec`.** After `fork` the child has a copy
  of the parent's memory, including any lock that another thread of the parent held at that
  moment. That lock is never released in the child. Allocating memory may need it, so the child
  calls only *async-signal-safe* functions (`execvp`, `write`, `_exit`, the list is in
  `signal-safety(7)`) and everything else is prepared before `fork`.
- **`_exit`, not `exit`.** `exit` flushes the `stdio` buffers and runs `atexit` handlers, which
  are copies of the parent's; the same buffered output would be written twice.
- **Every child is waited for.** A child that has ended keeps an entry in the process table, a
  *zombie* (`Z` in `ps`), until its parent reads its status. A supervisor that forgets leaks one
  entry per restart.

The status that `waitpid` returns is decoded with macros. `WIFEXITED(s)` is true for a normal
exit, and `WEXITSTATUS(s)` is the value given to `exit` (0 to 255). `WIFSIGNALED(s)` is true when
a signal ended the child, and `WTERMSIG(s)` is the signal. The shell reports a child killed by
signal 15 as status 143 (128 + 15), so a script cannot tell `kill -TERM` from `exit 143`; a
program that reads the status can.

### Exit codes are an interface

systemd, a CI job and a supervisor all judge a program by its exit status. Most of MiniDAQ's
tools follow a common convention: 0 for success, 1 when the work found a problem (a check
failed), 2 for a usage error. A program that prints an error and exits 0 tells every caller that
it worked. A program killed by `SIGKILL` or `SIGSEGV` exits with no status at all, which is why
Chapter 21 writes a crash report from the signal handler before the process dies.

::: box-mistakes
- `system("prog " + arg)`: the argument goes through the shell, is split at spaces and globbed,
  and a `;` in it runs a second command. Use `fork` and `execvp`, or `posix_spawn`, with an
  argument array.
- Reading `WEXITSTATUS` without checking `WIFEXITED` first: a killed child "exits with 0".
- `fork` in a program with threads, then calling `printf`, `malloc` or a logger in the child.
:::

## File descriptors

### Everything is a file, almost

A file descriptor is a small integer that names an open file, a pipe, a socket, a device, a
timer, an event counter or a directory. `open`, `socket`, `pipe`, `eventfd` and `timerfd_create`
return one; `read`, `write` and `close` take one. Descriptors 0, 1 and 2 are standard input,
output and error. A process has a limit (`ulimit -n`, often 1024), and a program that forgets to
close them runs out after enough runs, with `EMFILE` from the next `open`.

Every system call reports failure the same way: it returns -1 and sets the thread-local `errno`
to a code (`ENOENT`, `EACCES`, `EINTR`...). `errno` is valid only immediately after the failing
call; the next call, even a successful `printf`, may change it. Copy it first:

```cpp
const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
if (fd < 0) {
  const int e = errno;                     // before anything else can change it
  return std::unexpected{std::error_code{e, std::generic_category()}};
}
```

MiniDAQ wraps each call it uses in a function that returns `Expected<T, int>` or a class that
owns the descriptor (Chapter F1's `File`, with `close` in the destructor). Nothing above that
layer sees an `errno`.

### Short reads and short writes

`read(fd, buf, n)` returns *up to* `n` bytes: fewer when fewer are waiting on a pipe or a socket,
0 at end of file. `write(fd, buf, n)` writes *up to* `n` bytes: fewer when a pipe or a socket
buffer is nearly full, when the disk fills, or when a signal arrives after part of the data was
copied. A call that is interrupted by a signal before it moved any byte fails with `EINTR`; that
is not an error, the call is simply tried again. The correct write is therefore a loop:

```cpp
while (!data.empty()) {
  const ssize_t n = ::write(fd, data.data(), data.size());
  if (n < 0 && errno == EINTR) continue;          // interrupted: try again
  if (n <= 0) return n < 0 ? errno : EIO;         // a real error, or no progress
  data = data.subspan(static_cast<std::size_t>(n));
}
```

Regular files on a local disk rarely return short writes, which is why the bug survives every
test on a developer's machine. MiniDAQ's `FileOps` interface says so in its contract ("possibly
fewer bytes than asked"), and its tests inject a disk that takes a few bytes per call
(Chapter 18).

### `O_CLOEXEC`

By default a descriptor survives `exec`: the child program inherits every descriptor the parent
had open, including sockets and files it knows nothing about. A server that starts a helper
passes it its listening socket, and the port stays busy after the server is gone. Open every
descriptor with `O_CLOEXEC` (`SOCK_CLOEXEC`, `EFD_CLOEXEC`, `TFD_CLOEXEC`...) unless the child is
meant to have it. The flag must be given at creation: setting it later with `fcntl` leaves a
window in which another thread can `fork`.

### Durable before acknowledged

`write` returning means the kernel has the data, in its page cache. The disk gets it later, when
the kernel decides. If the power goes in between, the data is lost, and a program that told the
operator "run saved" was wrong. `fsync(fd)` waits until the file's data and metadata are on
stable storage. A new file, or a rename, is an entry in a directory, so the directory needs its
own `fsync` too.

MiniDAQ's list-mode sink writes a finished file as `name.part`, calls `fsync` on it, closes it,
renames it to its final name (failing instead of replacing an existing file) and calls `fsync` on
the directory. Only then is the file reported as written. A crash at any step leaves either no
file or a `.part` that the next start recognizes, never a file that looks complete and is not.
Chapter 12 measures what this costs, and why the sink calls `fsync` every N blocks instead of
after each one.

::: box-regulated
"The data is saved" is a claim that a hazard analysis relies on: a run whose data was lost must be
repeated, and the patient receives a second dose of tracer. IEC 62304 asks that such a claim be
verified. MiniDAQ's requirement SRS-OUT-003 names the order of the calls, and SRS-CTL-013 says
that a run the sink cannot make durable ends in the fault state. The unit tests fill a fake disk
at a chosen block and check that the run is never reported as a clean stop.
:::

## Signals

### What a signal is

A signal is the kernel's way to interrupt a process: `SIGTERM` (please stop, sent by systemd and
`kill`), `SIGINT` (Ctrl-C), `SIGSEGV` (an invalid memory access), `SIGPIPE` (a write to a pipe or
socket whose reader is gone), `SIGCHLD` (a child ended), `SIGKILL` (stop now, cannot be caught).
Each signal has a default action, usually to end the process. A program can ignore most of them,
catch them with a handler, or *block* them.

### What a handler may do

A handler runs between two instructions of whatever the program was doing, also in the middle of
`malloc` while it holds its lock, or of `printf` while its buffer is half updated. If the handler
calls `malloc` or `printf` itself, it may deadlock or corrupt their state. Only the
async-signal-safe functions may be called from a handler; `printf`, `exit`, `new`, a
`std::mutex` and every logging library are not among them. The handler that is always correct
does one of two things:

- it sets a flag, `volatile std::sig_atomic_t` or a lock-free `std::atomic<bool>`, that the main
  loop tests;
- it writes one byte to a pipe that the event loop watches (the "self-pipe trick").

The program then does the work in normal code. Chapter 21's crash handler is the exception that
proves the rule: when `SIGSEGV` arrives, the process is going to die anyway, and the handler
writes its report with `write` and fixed buffers only.

### Masks, `sigwait` and `signalfd`

Every thread has a *signal mask*, the set of signals it does not want delivered now. A blocked
signal stays pending until it is unblocked or until the thread asks for it with `sigwait`. A new
thread inherits the mask of the thread that created it. This gives the cleanest design for a
program with threads: block `SIGTERM` and `SIGINT` in `main` before any thread exists, so that no
thread is ever interrupted by them, and let one thread wait for them. MiniDAQ's server does
exactly that: `pthread_sigmask` at the top of `main`, `sigwait` at the end, and a shutdown in
normal code.

On Linux, `signalfd` turns pending signals into a descriptor that can be read like a pipe and
watched by `poll` or `epoll`. A worker that processes blocks checks it between two blocks:

```{.cpp include="exercises/f4/e3_sigterm/solution/worker.hpp" snippet="worker"}
```

### `SIGPIPE`

A write to a socket whose peer has closed it raises `SIGPIPE`, whose default action ends the
process. A server must not die because one client went away. Block or ignore `SIGPIPE`, or send
with `MSG_NOSIGNAL`, and handle the `EPIPE` that the write then returns. MiniDAQ's control server
blocks it in its thread, because OpenSSL writes to the socket with `write`.

::: box-mistakes
- A handler that logs, allocates or locks a mutex.
- `signal()` instead of `sigaction()`: its behavior after the first signal differs between
  systems.
- Blocking signals after the threads have started: some thread still receives them.
- Forgetting `SIGPIPE` until the first client disconnects in the middle of a reply.
:::

## Waiting for many things

### Blocking, and why one thread cannot block on two things

A `read` on a socket blocks until data arrives. A server with two clients, a timer and a command
queue cannot block on any one of them, or it misses the others. One answer is a thread per
source; the other is to ask the kernel to wait for all of them at once and say which is ready.

### `poll` and `epoll`

`poll` takes an array of descriptors with the events wanted (`POLLIN`, `POLLOUT`) and a timeout,
and returns when at least one is ready. It is simple and portable, and each call passes the whole
array, so its cost grows with the number of descriptors. MiniDAQ's control server uses it for a
handful of connections.

`epoll` keeps the set in the kernel. `epoll_ctl` adds or removes a descriptor once, and
`epoll_wait` returns only the ready ones, so the cost of a wait does not grow with the number of
idle connections. It is how servers with thousands of connections work.

Two descriptors make everything an event. A `timerfd` becomes readable when a timer expires;
reading it returns the number of expirations since the last read. An `eventfd` is a counter that
becomes readable when someone writes to it, which is how another thread wakes a loop that is
blocked in `epoll_wait`:

```{.cpp include="exercises/f4/e2_epoll_loop/solution/event_loop.hpp" snippet="run"}
```

### Level and edge triggering

By default `epoll` is *level-triggered*: a descriptor is reported on every wait as long as data
is waiting. A handler can read part of the data and be called again. With `EPOLLET` it is
*edge-triggered*: reported once per arrival of new data. Edge triggering saves wake-ups, and in
exchange every handler must read until `EAGAIN` on a non-blocking descriptor, or the rest of the
data waits for an arrival that may never come. Start with level triggering; switch when a
measurement says so.

::: box-mistakes
- Not reading a ready `timerfd` or `eventfd`: a level-triggered loop spins at 100 % CPU.
- A loop that wakes "every 10 ms to check": latency of up to 10 ms, and a wake-up a hundred
  times a second while idle. Wake on the event.
- Destroying a handler while it runs (a callback that unwatches itself).
:::

## Sharing memory between processes

`mmap` maps a file into the address space: reading memory reads the file, and the kernel loads
pages on demand. Two processes that map the same file with `MAP_SHARED` see each other's writes.
`shm_open` and `memfd_create` give a file that lives only in memory, for the same purpose without
a disk. This is the fastest way to pass large data between processes, a sinogram of 100 MB for
example, because nothing is copied.

What sharing does not give is synchronization. Two processes writing the same bytes race exactly
as two threads do (Chapter F5), and a reader can see half of a write. The memory needs a protocol:
a lock-free ring buffer with atomic indices, a process-shared mutex (set up with
`pthread_mutexattr_setpshared`), or a pipe that says "block 7 is ready". It also needs a plan
for a writer that crashes in the middle, which a mutex inside the shared memory does not survive
without `PTHREAD_MUTEX_ROBUST`.

## Sockets, the first step

A TCP connection is a byte stream: what one side writes in two calls may arrive in one read, or in
three. A protocol on top of it needs *framing*, a way to know where one message ends. MiniDAQ's
control protocol uses one JSON object per line, ended by `\n`; a binary protocol puts the length
first. The server side is a sequence of calls, each of which can fail:

```text
socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC)   a descriptor for a TCP endpoint
setsockopt(SO_REUSEADDR)                      restart without waiting for TIME_WAIT
bind(127.0.0.1:7000)                          the address and port
listen(8)                                     accept connections, 8 may wait
accept4(..., SOCK_CLOEXEC | SOCK_NONBLOCK)    one descriptor per client
read / write                                  until read returns 0: the client closed
```

The client calls `socket` and `connect`. Each side reads into a buffer, cuts complete messages
out of it at each `\n`, and keeps the rest for the next read. Chapter 17 adds limits on message
length, a deadline per connection and TLS to MiniDAQ's control protocol, and Chapter 23 moves
detector data at full rate. Bind to
`127.0.0.1` until the protocol has authentication; `0.0.0.0` accepts connections from the whole
hospital network.

::: box-askteam
Ask which signals the team's services handle and how they stop: what `systemctl stop` sends, how
long systemd waits before `SIGKILL` (`TimeoutStopSec`), and what a run in progress does in that
time. Ask too whether any process in the system shares memory with another, and what happens to
the reader when the writer crashes.
:::

## Worked example: the shutdown that loses the last block

A worker writes blocks to a file. Its first version stops like this:

```cpp
void on_term(int) { std::printf("stopping\n"); std::exit(0); }
int main() { std::signal(SIGTERM, on_term); for (;;) process_block(); }
```

1. **Run it and stop it.** `systemctl stop` sends `SIGTERM`. The handler runs wherever the
   program is: in the middle of `process_block`, between the line "block 42 begin" and "block 42
   end". `exit` runs the static destructors while the block's buffers are half filled. The log
   shows a block that began and never ended, and the summary is never written.
2. **Name the rules it breaks.** `printf` and `exit` are not async-signal-safe. The work of
   stopping is done inside the handler. And `SIGINT` is not handled at all, so Ctrl-C at a
   terminal kills the process at once.
3. **Move the work out of the handler.** Block `SIGTERM` and `SIGINT` at the start of `main`,
   create a `signalfd` for them, and read it, without blocking, between two blocks.
4. **Make the start safe.** A signal that arrives before the mask is set still kills the process.
   The worker reports "ready" only after the mask is set, so a supervisor never signals too early.
5. **Verify.** The test starts the worker in a child process, waits for the ready byte (no sleep),
   sends the signal and checks the exit status, the summary and that every block that began also
   ended. That is Exercise F4.3.

## Exercises {.unnumbered}

**Exercise F4.1 (E): A child process supervisor.** *Goal:* replace `std::system` with `fork`,
`execvp` and `waitpid`, report how a child ended (exit status, signal, or could not start), and
restart a failing child a limited number of times. *Starter:* `exercises/f4/e1_supervisor/`.
*Acceptance:* `tests/test_supervisor.cpp`, including an argument with a space, a child killed by
`SIGKILL`, a missing program and no zombies. *Time:* 45 minutes.

**Exercise F4.2 (M): An epoll loop with two sockets and a timer.** *Goal:* add a `timerfd` and an
`eventfd` to an event loop, so that it serves two sockets and a timer on one thread and wakes at
once when another thread posts work. *Starter:* `exercises/f4/e2_epoll_loop/`. *Acceptance:*
`tests/test_event_loop.cpp`. *Time:* 90 minutes.

**Exercise F4.3 (M): A clean shutdown on SIGTERM.** *Goal:* make a worker finish the block it is
on, write a summary and exit 0 on `SIGTERM` or `SIGINT`, with no code in a signal handler.
*Starter:* `exercises/f4/e3_sigterm/`. *Acceptance:* `tests/test_worker.cpp` runs the worker in
a child process and signals it. *Time:* 60 minutes.

**Exercise F4.4 (A): A write loop that loses data.** *Goal:* audit a recorded change whose
`write_all` calls `write(2)` once and reports success, write the findings in `REVIEW.md`, and
fix it. *Starter:* `exercises/f4/e4_audit_short_write/` (`CHANGE.md` holds the change).
*Acceptance:* `tests/test_write_all.cpp`, with an injected disk that takes 3 bytes per call, is
interrupted, fills up, or writes nothing. *Time:* 45 minutes.

## Reading MiniDAQ {.unnumbered}

1. **The control server's loop, `minidaq/src/control/control_server.cpp`.** Find the `poll` call.
   Which descriptors are in its array, in which order, and why does the loop wake at least every
   100 ms even when nothing happens? Find the `eventfd`: who writes to it, and what would `stop()`
   have to wait for without it? Why is `SIGPIPE` blocked in this thread and not in `main`?
2. **The server's signals, `minidaq/apps/minidaq_server.cpp`.** Find where `SIGINT` and `SIGTERM`
   are blocked and where the server waits for them. List what happens between `sigwait`
   returning and `main` returning. Compare with the strace of Chapter F3's Exercise F3.3, which
   shows the same steps as system calls.
3. **The list-mode sink, `minidaq/src/control/listmode_sink.cpp`.** Read `write_durably` and
   write down the order of its calls. For each, say what is on the disk if the power fails just
   before it. Then read `write_bytes`: how does it handle a short write, and what does it do
   with a write that returns 0?
4. **`minidaq/include/minidaq/control/file_ops.hpp`.** Which sentence of its contract would the
   change of Exercise F4.4 have broken?

Then read Chapter 4's section on threads and their priorities, and Chapter 12's measurement of
`fsync`.

## Check yourself {.unnumbered}

1. What does `fork` return in the parent and in the child?
2. Why may the child call only async-signal-safe functions between `fork` and `exec`?
3. What is a zombie, and how does a process get rid of its zombies?
4. How do you tell a child that exited with status 143 from one killed by `SIGTERM`?
5. When does `write` return fewer bytes than asked, and what must the caller do?
6. What does `EINTR` mean, and is it an error?
7. Why should every descriptor be opened with `O_CLOEXEC`?
8. After `write` returned, is the data on the disk? What makes it so, for a new file?
9. What may a signal handler do, and why so little?
10. Why does MiniDAQ's server block `SIGTERM` before it starts any thread?
11. What does an `eventfd` do in an event loop?
12. What is the difference between level- and edge-triggered `epoll`?
13. Two processes share memory with `mmap`. What do they still need?
14. Why does a TCP protocol need framing?

## Summary {.unnumbered}

- A process is started with `fork` and `exec`, and every child is waited for. The status says
  whether it exited, with which value, or which signal ended it.
- A system call fails with -1 and `errno`; copy `errno` at once and wrap each call in a function
  that returns `std::expected` or a class that owns the descriptor.
- `read` and `write` may move fewer bytes than asked, and `EINTR` means "try again": loop.
- Open descriptors with `O_CLOEXEC`. Data is durable after `fsync` of the file and of its
  directory, not after `write`.
- A signal handler only sets a flag or writes a byte. Better, block the signals before any
  thread starts and read them with `sigwait` or `signalfd`. Handle `SIGPIPE`.
- One thread waits for many things with `poll` or `epoll`; `timerfd` and `eventfd` make timers and
  other threads into descriptors.
- Shared memory needs a protocol, and TCP needs framing.

## Further reading {.unnumbered}

- Michael Kerrisk, *The Linux Programming Interface*, No Starch Press, 2010. The reference for
  everything in this chapter, with the reasons behind each rule.
- W. Richard Stevens and Stephen A. Rago, *Advanced Programming in the UNIX Environment*, 3rd
  edition, Addison-Wesley, 2013.
- The manual pages: `fork(2)`, `execve(2)`, `waitpid(2)`, `write(2)`, `fsync(2)`, `signal(7)`,
  `signal-safety(7)`, `signalfd(2)`, `epoll(7)`, `timerfd_create(2)`, `eventfd(2)`, `mmap(2)`,
  `socket(7)`, `tcp(7)`.
- Brian "Beej" Hall, *Beej's Guide to Network Programming*, <https://beej.us/guide/bgnet/>. Sockets
  from the first call.

```{=latex}
\setcounter{chapter}{0}
\renewcommand{\thechapter}{\arabic{chapter}}
\renewcommand{\theHchapter}{\arabic{chapter}}
```
