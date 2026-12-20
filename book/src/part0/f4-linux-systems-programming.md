```{=latex}
\setcounter{chapter}{3}
\renewcommand{\thechapter}{F\arabic{chapter}}
\renewcommand{\theHchapter}{F\arabic{chapter}}
```

# Linux systems programming: the kernel's interface from C++ {#chf4}

::: box-why
An acquisition program spends its life talking to the kernel, and each system call has rules the C++
library hides. After a power cut on a test bench, a run's last list-mode file ended in the middle of
block 790 while the log said "block 812 written". The write function returned success when
`write(2)` had written only part of a block, and nothing called `fsync`, so the "written" blocks
were still in the kernel's page cache when the power went. You will audit that write function in
Exercise F4.4.
:::

**Before you start.** Chapters F1 to F3: classes and RAII, `std::expected`, the shell and `strace`.
Reading: about 4 hours. Exercises: 4 to 5 hours. Reading MiniDAQ: 1 hour.

## Processes

### The intuition

A process is a running program with its own memory, descriptors and process id; if it crashes,
the others go on. A thread runs *inside* a process and shares its memory, so a crash in one thread
ends them all. MiniDAQ is one process with several threads, because its stages share buffers of
millions of events. A supervisor that runs an untrusted decoder would start a process instead.

### `fork`, `exec` and `wait`

Unix makes a new process in two steps. `fork()` copies the calling process, returning 0 in the
child and the child's pid in the parent. `execv(path, argv)` then replaces the child's program,
and returns only if it failed. The parent calls `waitpid` to learn how the child ended.
`run_child()`, in `exercises/f4/e1_supervisor/solution/supervisor.hpp`, searches `PATH` in the
parent, because the child must not (see below), builds the argument array, then forks. The child:

```{.cpp include="exercises/f4/e1_supervisor/solution/supervisor.hpp" from="if (pid == 0) {  // the child" to="=}"}
```

The parent reads the report pipe (empty if `exec` succeeded), then waits:

```{.cpp include="exercises/f4/e1_supervisor/solution/supervisor.hpp" from="int status = 0;" to="WEXITSTATUS(status)"}
```

Three things in those listings are rules, not style:

- **The child does almost nothing between `fork` and `exec`.** Its memory copy includes any lock
  another parent thread held at that moment, never to be released, and allocating may need it. So
  the child calls only *async-signal-safe* functions (`execv`, `write`, `_exit`; see
  `signal-safety(7)`). `execvp` may allocate; `posix_spawnp` searches `PATH` and starts the child
  safely.
- **`_exit`, not `exit`.** `exit` flushes the `stdio` buffers copied from the parent, so the same
  output would be written twice.
- **Every child is waited for.** An ended child stays in the process table as a *zombie* (`Z` in
  `ps`) until its parent reads its status. A supervisor that forgets leaks one per restart.

Macros decode the status: `WIFEXITED(s)` and `WEXITSTATUS(s)` for a normal exit and its value,
`WIFSIGNALED(s)` and `WTERMSIG(s)` for a signal. Read `WEXITSTATUS` only after `WIFEXITED`: a
killed child "exits with 0". The shell reports a child killed by signal 15 as 143 (128 + 15), so a
script cannot tell `kill -TERM` from `exit 143`; a program can.

### Pipes: reading what a child prints

A *pipe* is a pair of descriptors with a kernel buffer between them: bytes written to one end are
read from the other, in order. A read on an empty pipe blocks until something is written or every
write end is closed. A supervisor reads what its child prints this way:

```cpp
int fds[2];                                    // fds[0]: read end, fds[1]: write end
if (::pipe2(fds, O_CLOEXEC) != 0) return std::unexpected{errno};
const pid_t pid = ::fork();
if (pid < 0) { /* ... */ }                     // no child: close both ends, report why
if (pid == 0) {                                // the child
  ::dup2(fds[1], STDOUT_FILENO);               // its standard output is now the pipe
  ::execv(path, argv);                         // O_CLOEXEC closes fds[0] and fds[1] here
  ::_exit(127);
}
::close(fds[1]);                               // the parent keeps only the read end
std::string out;
char buf[4096];
for (;;) {
  const ssize_t n = ::read(fds[0], buf, sizeof buf);
  if (n < 0 && errno == EINTR) continue;
  if (n <= 0) break;                           // 0: every write end is closed, the child is done
  out.append(buf, static_cast<std::size_t>(n));
}
::close(fds[0]);
int status = 0;
::waitpid(pid, &status, 0);
```

Three details come back with every pipe, and `popen` hides them:

- `dup2(a, b)` makes descriptor `b` refer to `a`'s open file, closing what `b` was. The copy
  lacks `O_CLOEXEC`, as the child's standard output should.
- The parent closes its write end *before* it reads. A read returns 0 only when no write end is
  open anywhere, so a parent that keeps its own waits forever.
- The parent reads to the end before `waitpid`. A pipe buffers 64 KiB by default, and a child
  that prints more blocks until someone reads. Waiting first deadlocks the two processes.

### Exit codes are an interface

systemd, a CI job and a supervisor all judge a program by its exit status. Most MiniDAQ tools use
0 for success, 1 when a check found a problem, and 2 for a usage error. A program killed by
`SIGKILL` or `SIGSEGV` has no exit status, which is why Chapter 21 writes a crash report from the
signal handler.

::: box-mistakes
- `system("prog " + arg)`: the argument goes through the shell, is split at spaces and globbed,
  and a `;` in it runs a second command. Use `fork` and `execv`, or `posix_spawnp`, with an
  argument array.
:::

## File descriptors

### Everything is a file, almost

A file descriptor is a small integer that names an open file, pipe, socket, device, timer, event
counter or directory; `open`, `socket`, `pipe`, `eventfd` and `timerfd_create` return one. A
process has a limit (`ulimit -n`, often 1024), and a program that forgets
to close descriptors eventually gets `EMFILE` from `open`.

A failed system call returns -1 and sets the thread-local `errno` (`ENOENT`, `EACCES`,
`EINTR`...). The next call, even a successful `printf`, may change `errno`, so copy it at once:

```cpp
const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
if (fd < 0) {
  const int e = errno;                     // before anything else can change it
  return std::unexpected{std::error_code{e, std::generic_category()}};
}
```

MiniDAQ wraps each call in a function that returns `Expected<T, int>`, or in a class that owns the
descriptor (like Chapter F1's `File`). Nothing above that layer sees an `errno`.

### What a descriptor refers to

The *descriptor* indexes a table of the process. Each entry points to an *open file description*
in the kernel, which holds the offset and the flags, and that points to the *inode*. After `fork`
or `dup`, two descriptors share *one* description and its offset. Two `open` calls on one path
give two offsets, and two writers overwrite each other unless they use `O_APPEND`.

The next `open` reuses a closed number at once, so a second `close` can close a file another
thread just opened. Own every descriptor with a class, and the bug cannot be written:

```cpp
class Fd {
 public:
  explicit Fd(int fd = -1) noexcept : fd_{fd} {}
  Fd(Fd&& other) noexcept : fd_{std::exchange(other.fd_, -1)} {}
  Fd& operator=(Fd&& other) noexcept {
    if (this != &other) { reset(); fd_ = std::exchange(other.fd_, -1); }
    return *this;
  }
  ~Fd() { reset(); }
  int get() const noexcept { return fd_; }
  explicit operator bool() const noexcept { return fd_ >= 0; }
 private:
  void reset() noexcept { if (fd_ >= 0) ::close(fd_); fd_ = -1; }
  int fd_;
};
```

It is move-only, a moved-from `Fd` holds -1, and the destructor closes once.

### Short reads and short writes

`read(fd, buf, n)` returns *up to* `n` bytes: fewer when fewer are waiting, 0 at end of file.
`write(fd, buf, n)` writes *up to* `n` bytes: fewer when a buffer is nearly full, the disk fills,
or a signal arrives mid-copy. A call interrupted before it moved any byte fails with `EINTR`,
which is not an error: try again. The correct write is a loop:

```cpp
while (!data.empty()) {
  const ssize_t n = ::write(fd, data.data(), data.size());
  if (n < 0 && errno == EINTR) continue;          // interrupted: try again
  if (n <= 0) return n < 0 ? errno : EIO;         // a real error, or no progress
  data = data.subspan(static_cast<std::size_t>(n));
}
```

Reading has the mirror-image loop, plus the end of the data:

```cpp
// Fills `buf`, or returns fewer bytes if the file or the peer ends first.
std::expected<std::size_t, int> read_exactly(int fd, std::span<std::byte> buf) {
  std::size_t got = 0;
  while (got < buf.size()) {
    const ssize_t n = ::read(fd, buf.data() + got, buf.size() - got);
    if (n < 0 && errno == EINTR) continue;        // interrupted: try again
    if (n < 0) return std::unexpected{errno};     // a real error
    if (n == 0) break;                            // end of file, or the peer closed
    got += static_cast<std::size_t>(n);
  }
  return got;
}
```

A reader of a 4,096-byte block that gets 4,096 has a block, and 0 is a clean end. 1,300 means the
file was cut mid-block: say so, and do not pass 1,300 bytes on as a block.

Local disks rarely return short writes, so the bug survives every test on a developer's machine.
MiniDAQ's tests inject a disk that takes a few bytes per call (Chapter 18).

### `O_CLOEXEC`

By default a child inherits every descriptor the parent had open: a helper keeps the server's
listening socket, and the port stays busy after the server is gone. Open every descriptor with
`O_CLOEXEC` (`SOCK_CLOEXEC`, `EFD_CLOEXEC`...) at creation; setting it later with `fcntl` leaves a
window in which another thread can `fork`.

### Durable before acknowledged

When `write` returns, the data is in the kernel's page cache; the disk gets it later. `fsync(fd)`
waits until the file's data and metadata are on stable storage. A new file or a rename is a
directory entry, so the directory needs its own `fsync` too.

MiniDAQ's list-mode sink writes `name.part`, calls `fsync` on it, closes it, renames it (failing
rather than replacing a file) and calls `fsync` on the directory. Only then is the file reported as
written (Chapter 12 measures the cost). To check an order, crash at each point in turn and ask what
the next start finds:

| The power fails after | On the disk at the next start | What the program had reported |
|---|---|---|
| some `write` calls to `name.part` | a `.part` of unknown length, perhaps empty | nothing |
| `fsync` of `name.part` | a complete `.part` | nothing |
| `rename` to `name` | `name` or `name.part`: the rename may not have reached the disk | nothing |
| `fsync` of the directory | `name`, complete | nothing yet |
| the report "written" | `name`, complete | written |

No row has a report without a complete file under its final name. Report before the directory's
`fsync`, and the operator can be told "written" while the next start finds a `.part`. This table
is the review of any code that claims durability.

::: box-regulated
"The data is saved" is a claim that a hazard analysis relies on: a run whose data was lost must be
repeated, and a repeat often means a second injection of tracer and a second dose, when the first
has decayed or the patient has left the scanner. IEC 62304 asks that such a claim be
verified. MiniDAQ's requirement SRS-OUT-003 names the order of the calls, and SRS-CTL-013 says
that a run the sink cannot make durable ends in the fault state. The unit tests fill a fake disk
at a chosen block and check that the run is never reported as a clean stop.
:::

## Signals

### What a signal is

A signal is the kernel's way to interrupt a process: `SIGTERM` asks it to stop (systemd, `kill`),
`SIGINT` is Ctrl-C, `SIGSEGV` an invalid memory access, `SIGPIPE` a write to a pipe or socket
whose reader is gone, `SIGCHLD` a child's end. `SIGKILL` cannot be caught. Most default actions
end the process; a program can ignore, catch or *block* most signals.

### What a handler may do

A handler runs between two instructions of whatever the program was doing, perhaps inside
`malloc` while it holds its lock. So only async-signal-safe functions are allowed; `printf`,
`exit`, `new`, `std::mutex` and every logging library are not. A correct handler does one of two
things:

- it sets a flag, `volatile std::sig_atomic_t` or a lock-free `std::atomic<bool>`, that the main
  loop tests;
- it writes one byte to a pipe that the event loop watches (the "self-pipe trick").

The program then does the work in normal code. Chapter 21's crash handler is the exception: after
`SIGSEGV` the process dies anyway, and the handler writes its report with `write` and fixed
buffers only.

### A first handler, and the loop that tests its flag

The smallest correct program that stops on Ctrl-C or `SIGTERM`:

```cpp
#include <atomic>
#include <csignal>

std::atomic<bool> stop_requested{false};           // lock-free: safe to set in a handler
extern "C" void on_stop(int) { stop_requested.store(true); }

int main() {
  struct sigaction sa{};
  sa.sa_handler = on_stop;                         // sa_flags stays 0: no SA_RESTART
  ::sigemptyset(&sa.sa_mask);
  ::sigaction(SIGINT, &sa, nullptr);
  ::sigaction(SIGTERM, &sa, nullptr);

  while (!stop_requested.load()) {
    process_one_block();                           // finishes the block it has started
  }
  flush_and_close();                               // normal code: may lock, log and allocate
}
```

The handler does one store; the shutdown happens after the loop, where every function may be
called. One weakness remains. A signal during `read` interrupts it with `EINTR` (`SA_RESTART` is
not set). But a signal just *before* `read`, after the flag test, sets the flag, and `read` then
blocks with nobody to interrupt it: Chapter F5's check-then-act gap. A loop that waits needs the
signal as a descriptor it can wait *for*.

### Masks, `sigwait` and `signalfd`

Every thread has a *signal mask*, the signals it does not want delivered now; a blocked signal
stays pending until taken with `sigwait`. A new thread inherits its creator's mask. So block
`SIGTERM` and `SIGINT` in `main` before any thread exists, and let one thread wait for them, as
MiniDAQ's server does with `pthread_sigmask` and `sigwait`.

On Linux, `signalfd` turns pending signals into a descriptor that `poll` or `epoll` can watch. A
worker checks it between two blocks. From `process_until_signal()` in
`exercises/f4/e3_sigterm/solution/worker.hpp`, which then writes its summary:

```{.cpp include="exercises/f4/e3_sigterm/solution/worker.hpp" from="sigset_t stop_signals;" to="::close(sfd);"}
```

### `SIGPIPE`

A write to a socket whose peer has closed raises `SIGPIPE`, which by default ends the process. A
server must not die because a client left: block or ignore it, or send with `MSG_NOSIGNAL`, and
handle `EPIPE`. MiniDAQ's control server blocks it in its thread, because OpenSSL calls `write`.

::: box-mistakes
- `signal()` instead of `sigaction()`: its behavior after the first signal differs between
  systems.
:::

## Waiting for many things

### Blocking, and why one thread cannot block on two things

A server with two clients, a timer and a command queue cannot block on any one of them. Either
run a thread per source, or ask the kernel to wait for all of them and say which is ready.

### `poll` and `epoll`

`poll` takes an array of descriptors with the events wanted and a timeout, and returns when one is
ready. Each call passes the whole array, so its cost grows with the count; MiniDAQ's control server
uses it for a handful of connections. `epoll` keeps the set in the kernel (`epoll_ctl` adds a
descriptor once) and returns only the ready ones, so idle connections cost nothing.

Two descriptors make everything an event. A `timerfd` becomes readable when a timer expires, and
reading it returns the expirations since the last read. An `eventfd` is a counter that becomes
readable when written, which is how another thread wakes a loop blocked in `epoll_wait`.
`EventLoop::run()`, in `exercises/f4/e2_epoll_loop/solution/event_loop.hpp`, calls `epoll_wait`,
waits again after `EINTR`, then handles each ready descriptor:

```{.cpp include="exercises/f4/e2_epoll_loop/solution/event_loop.hpp" from="for (int i = 0; i < n && !stop_.load" to="=}"}
```

### A loop with `poll`, line by line

A complete loop that waits for a listening socket, one client and a stop request at once, and
blocks on none of them:

```cpp
std::array<pollfd, 3> fds{{
    {.fd = stop_fd, .events = POLLIN, .revents = 0},     // a signalfd or an eventfd
    {.fd = listen_fd, .events = POLLIN, .revents = 0},   // readable: a client is waiting
    {.fd = client_fd, .events = POLLIN, .revents = 0},   // -1 while there is no client
}};
for (;;) {
  const int ready = ::poll(fds.data(), fds.size(), 1000);   // at most 1,000 ms
  if (ready < 0 && errno == EINTR) continue;
  if (ready < 0) return std::unexpected{errno};
  if (ready == 0) { on_idle(); continue; }                  // the timeout: nothing happened
  if (fds[0].revents & POLLIN) break;                       // asked to stop
  if (fds[2].revents & (POLLIN | POLLHUP | POLLERR)) {
    if (!serve(fds[2].fd)) { ::close(fds[2].fd); fds[2].fd = -1; }
  }
  if (fds[1].revents & POLLIN) {
    const int fd = accept_client(listen_fd);
    if (fds[2].fd < 0) fds[2].fd = fd;                      // polled from the next call on
    else ::close(fd);                                       // one client at a time
  }
}
```

The order matters. The client is served first, while its `revents` still belong to it. Accepting
first would overwrite the connected client's descriptor, leak it, and read stale `revents` for
the new one.

`events` is what you ask about, and `revents` is the kernel's answer. `POLLIN` means `accept` or
`read` will not block, including when the peer has closed and `read` returns 0. `POLLHUP` and
`POLLERR` are always reported, and a loop that ignores them spins. An entry with a negative `fd`
is skipped.

The loop is correct only if nothing inside it blocks, or one slow client stops the service for
all. With `O_NONBLOCK`, `read` fails at once with `EAGAIN`, so a handler reads *until* `EAGAIN`.
The rule for an event loop: the only call that waits is the `poll` at the top.

### Level and edge triggering

By default `epoll` is *level-triggered*: a descriptor is reported on every wait while data is
waiting, so a handler may read part of it. With `EPOLLET` it is *edge-triggered*: reported once
per arrival, so every handler must read until `EAGAIN`, or the rest waits for an arrival that may
never come. Start with level triggering.

::: box-mistakes
- Not reading a ready `timerfd` or `eventfd`: a level-triggered loop spins at 100 % CPU.
- A loop that wakes "every 10 ms to check": latency of up to 10 ms, and a wake-up a hundred
  times a second while idle. Wake on the event.
- Destroying a handler while it runs (a callback that unwatches itself).
:::

## Sharing memory between processes

`mmap` maps a file into the address space. Two processes that map one file with `MAP_SHARED` see
each other's writes, and `shm_open` and `memfd_create` give a file that lives only in memory.
Nothing is copied: the fastest way to pass a 100 MB sinogram between processes.

Sharing gives no synchronization, so the memory needs a protocol: a lock-free ring buffer, a
process-shared mutex (`pthread_mutexattr_setpshared`), or a pipe that says "block 7 is ready". It
also needs a plan for a writer that crashes mid-write, which a shared mutex survives only with
`PTHREAD_MUTEX_ROBUST`.

## Sockets, the first step

A TCP connection is a byte stream: two writes may arrive in one read, or in three. A protocol needs
*framing*: MiniDAQ's control protocol sends one JSON object per line, and a binary protocol puts
the length first. The server side is a sequence of calls, each of which can fail:

```text
socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC)   a descriptor for a TCP endpoint
setsockopt(SO_REUSEADDR)                      restart without waiting for TIME_WAIT
bind(127.0.0.1:7000)                          the address and port
listen(8)                                     accept connections, 8 may wait
accept4(..., SOCK_CLOEXEC | SOCK_NONBLOCK)    one descriptor per client
read / write                                  until read returns 0: the client closed
```

The client calls `socket` and `connect`. Bind to `127.0.0.1` until the protocol has
authentication (Chapter 17); `0.0.0.0` accepts the whole hospital network. Most first servers go
wrong cutting messages out of the stream. The connection keeps a buffer across reads, cuts
complete lines out of it, and keeps the rest:

```cpp
// Appends what arrived and calls on_line once for each complete line. Returns false when the
// peer has closed, on an error, or when a line is longer than the protocol allows.
bool Connection::on_readable() {
  char chunk[4096];
  const ssize_t n = ::read(fd_.get(), chunk, sizeof chunk);
  if (n < 0) return errno == EINTR || errno == EAGAIN;      // nothing now: not an error
  if (n == 0) return false;                                 // the client closed
  pending_.append(chunk, static_cast<std::size_t>(n));
  for (;;) {
    const std::size_t end = pending_.find('\n');
    if (end == std::string::npos) break;                    // an incomplete line: keep it
    on_line(std::string_view{pending_}.substr(0, end));
    pending_.erase(0, end + 1);
  }
  return pending_.size() <= max_line;                       // a limit: untrusted input
}
```

Suppose a client sends `{"cmd":"status"}\n{"cmd":"stop"}\n`. In one read, the loop calls `on_line`
twice. As `{"cmd":"sta` and then the rest, the first pass keeps eleven bytes. A server that treats
each `read` as a message passes every loopback test and fails on a real network. The limit at the
end stops a client that never sends a newline.

### Which mechanism for which job

| You want to | Use | Because |
|---|---|---|
| read a helper's output, or feed its input | a pipe | ordered bytes, ends when the writer closes |
| talk to a process that may be on another machine | a TCP socket with framing | the same code works locally and remotely |
| talk to a process on the same machine only | a Unix domain socket | no network exposure, file permissions apply |
| pass large data without a copy | shared memory, with a protocol beside it | nothing is copied; nothing is synchronized either |
| ask a process to stop or reload | a signal, turned into a descriptor | it is what `systemd` and `kill` send |
| wake a thread's event loop | an `eventfd` | one more descriptor in the set it already waits on |
| keep data across a restart | a file, with `fsync` and a rename | the only one of these that survives a power cut |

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

1. **Run it and stop it.** `systemctl stop` sends `SIGTERM`, and the handler runs mid-block,
   between "block 42 begin" and "block 42 end". `exit` runs the static destructors on half-filled
   buffers. The log shows a block that never ended, and no summary.
2. **Name the rules it breaks.** `printf` and `exit` are not async-signal-safe. The work of
   stopping is done inside the handler. And `SIGINT` is not handled at all, so Ctrl-C at a
   terminal kills the process at once.
3. **Move the work out of the handler.** Block `SIGTERM` and `SIGINT` at the start of `main`,
   and read a `signalfd` for them, without blocking, between two blocks.
4. **Make the start safe.** A signal before the mask is set still kills the process, so the worker
   reports "ready" only after setting it.
5. **Verify.** The test starts the worker as a child, waits for the ready byte (no sleep), sends
   the signal, and checks the exit status, the summary and that every block that began also
   ended. That is Exercise F4.3.

## Exercises {.unnumbered}

**Exercise F4.1 (E): A child process supervisor.** *Goal:* replace `std::system` with `fork`,
`execv` and `waitpid`, report how a child ended (exit status, signal, or could not start), and
restart a failing child a limited number of times. *Time:* 45 minutes. Files:
`exercises/f4/e1_supervisor/`.

**Exercise F4.2 (M): An epoll loop with two sockets and a timer.** *Goal:* add a `timerfd` and an
`eventfd` to an event loop, so that it serves two sockets and a timer on one thread and wakes at
once when another thread posts work. *Time:* 90 minutes. Files: `exercises/f4/e2_epoll_loop/`.

**Exercise F4.3 (M): A clean shutdown on SIGTERM.** *Goal:* make a worker finish the block it is on,
write a summary and exit 0 on `SIGTERM` or `SIGINT`, with no code in a signal handler. *Time:* 60
minutes. Files: `exercises/f4/e3_sigterm/`.

**Exercise F4.4 (A): A write loop that loses data.** *Goal:* audit a recorded change whose
`write_all` calls `write(2)` once and reports success, write the findings in `REVIEW.md`, and fix
it. *Time:* 45 minutes. Files:
`exercises/f4/e4_audit_short_write/`.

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

## Summary {.unnumbered}

- Wrap each system call in a function that returns `std::expected`, or a class that owns the
  descriptor; open descriptors with `O_CLOEXEC`.
- `read` and `write` may move fewer bytes than asked, and `EINTR` means "try again": loop.
- Data is durable after `fsync` of the file and of its directory, not after `write`.
- Block the signals before any thread starts and read them with `sigwait` or `signalfd`.
- One thread waits for many things with `poll` or `epoll`; shared memory needs a protocol, and
  TCP needs framing.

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
