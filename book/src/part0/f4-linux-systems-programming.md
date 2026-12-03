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

Chapters F1 to F3: classes and RAII, `std::expected`, the shell and `strace`. Reading: about 4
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
`execv(path, argv)` then replaces the child's program with another one; it returns only if it
failed. The parent calls `waitpid` to learn how the child ended. `execvp(file, argv)` also searches
`PATH` for `file`, but that search is the one step the child must not do, so the listing searches
`PATH` itself, in the parent.

```{.cpp include="exercises/f4/e1_supervisor/solution/supervisor.hpp" snippet="run"}
```

Three things in that listing are rules, not style.

- **The child does almost nothing between `fork` and `exec`.** After `fork` the child has a copy
  of the parent's memory, including any lock that another thread of the parent held at that
  moment. That lock is never released in the child. Allocating memory may need it, so the child
  calls only *async-signal-safe* functions (`execv`, `write`, `_exit`, the list is in
  `signal-safety(7)`) and everything else is prepared before `fork`, the path of the program
  included. `execvp` is not on that list: it searches `PATH` and may allocate while it does.
  `posix_spawnp` is the alternative that searches `PATH` and starts the child safely.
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

### Pipes: reading what a child prints

A supervisor often wants more than the exit status: it wants what the child printed. A *pipe*
is a pair of descriptors with a kernel buffer between them: what is written to one end is read
from the other, in order, and a read on an empty pipe blocks until something is written or every
write end is closed. The shell's `a | b` is a pipe whose write end is `a`'s standard output and
whose read end is `b`'s standard input. A program makes the same arrangement by hand:

```cpp
int fds[2];                                    // fds[0]: read end, fds[1]: write end
if (::pipe2(fds, O_CLOEXEC) != 0) return std::unexpected{errno};
const pid_t pid = ::fork();
if (pid < 0) {                                 // no child: close both ends, report why
  const int e = errno;
  ::close(fds[0]);
  ::close(fds[1]);
  return std::unexpected{e};
}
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

Read it for three details. `dup2(a, b)` makes descriptor `b` refer to the same open file as
`a`, closing what `b` was; the copy does not have `O_CLOEXEC`, which is exactly what is wanted
for the child's standard output. The parent closes its copy of the write end *before* it reads:
a read returns 0 only when no write end is open anywhere, so a parent that keeps its own would
wait forever for an end of file it prevents itself. And the parent reads until the end before
it calls `waitpid`: a pipe's buffer is 64 KiB by default, and a child that prints more than
that blocks in `write` until someone reads, so waiting first is a deadlock between two
processes. The same three details come back with every pair of pipes, and they are what
`popen` and the process libraries of other languages hide.

### Exit codes are an interface

systemd, a CI job and a supervisor all judge a program by its exit status. Most of MiniDAQ's
tools follow a common convention: 0 for success, 1 when the work found a problem (a check
failed), 2 for a usage error. A program that prints an error and exits 0 tells every caller that
it worked. A program killed by `SIGKILL` or `SIGSEGV` exits with no status at all, which is why
Chapter 21 writes a crash report from the signal handler before the process dies.

::: box-mistakes
- `system("prog " + arg)`: the argument goes through the shell, is split at spaces and globbed,
  and a `;` in it runs a second command. Use `fork` and `execv`, or `posix_spawnp`, with an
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

### What a descriptor refers to

It helps to know the three levels behind the small integer. The *descriptor* is an index into
a table that belongs to the process. Each entry points to an *open file description* in the
kernel, which holds the current offset and the flags given to `open`. That in turn points to the
file itself, the *inode*. Two things follow that surprise people.

- After `fork`, and after `dup`, two descriptors point to *one* open file description. They share
  the offset: what the child writes moves the parent's position. That is why a parent and a child
  can both append to one log without overwriting each other, and why the pipe example above
  works.
- Two separate `open` calls on one path give two open file descriptions with two offsets. Two
  processes that each open a file and write will overwrite each other's bytes unless they open
  with `O_APPEND`, which makes every write go to the end.

`close` removes the table entry; the open file description goes when its last descriptor does.
A descriptor's number is reused at once by the next `open`, so a `close` of the wrong number, or
a second `close` of the same one, can close a file that another thread opened in between. Own
every descriptor with a class, and the problem cannot be written:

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

It is move-only (declaring the move operations removes the copies), a moved-from `Fd` holds -1,
and the destructor closes once. This is Chapter F1's rule of five on the smallest useful example,
and every descriptor in this chapter's exercises lives in one.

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

Reading has the mirror-image loop, with one more case, the end of the data:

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

The caller compares the result with what it asked for. A reader of a 4,096-byte block that gets
4,096 has a block; one that gets 0 has reached a clean end; one that gets 1,300 has found a file
that was cut in the middle of a block, and must say so and not pass 1,300 bytes on as a block.
Those three outcomes are three different lines in MiniDAQ's readers, and the third is the one
the chapter's opening story lacked.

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

The order matters at every step, and the way to check an order is to crash at each point in
turn and ask what the next start finds:

| The power fails after | On the disk at the next start | What the program had reported |
|---|---|---|
| some `write` calls to `name.part` | a `.part` of unknown length, perhaps empty | nothing |
| `fsync` of `name.part` | a complete `.part` | nothing |
| `rename` to `name` | `name` or `name.part`: the rename may not have reached the disk | nothing |
| `fsync` of the directory | `name`, complete | nothing yet |
| the report "written" | `name`, complete | written |

No row has a report without a complete file under its final name. Change the order, for example
the report before the directory's `fsync`, and the table gets a row in which the operator was
told "written" and the next start finds a `.part`. Writing this table is ten minutes of work, and
it is the review of any code that claims durability.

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

The handler does one store. Everything a shutdown needs happens after the loop, on the main
thread, where every function may be called. The design has one weakness, and it is worth seeing
because it explains the next section. If the loop blocks in a system call, such as a `read` from
a socket on which nothing arrives, the signal interrupts the call, the call fails with `EINTR`
(because `SA_RESTART` is not set), and the loop sees the flag. But if the signal arrives just
*before* the loop enters `read`, after it tested the flag, the handler runs, sets the flag, and
the `read` then blocks with nobody left to interrupt it. It is the check-then-act gap of
Chapter F5 between a program and its own handler. A flag is enough when the loop never blocks
for long. A loop that waits needs the signal as something it can wait *for*, together with its
other work, which is what a descriptor gives.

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

### A loop with `poll`, line by line

Here is a complete loop that waits for a listening socket, one client and a stop request at the
same time, and blocks on none of them:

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

The order matters. The client is served first, while its `revents` still belong to it; a client
accepted in this pass is polled only from the next call. Accepting first would overwrite a
connected client's descriptor, which leaks it, and then read stale `revents` for the new one.

`events` is what you ask about and `revents` is what the kernel answers, filled in again by
every call. `POLLIN` on a listening socket means that `accept` will not block; on a connection it
means that `read` will not block, which includes the case that the peer has closed and `read`
returns 0. `POLLHUP` and `POLLERR` are reported whether asked for or not, and a loop that ignores
them spins. An entry whose `fd` is negative is skipped, which is the simplest way to have an
optional member in the set. The return value is the number of entries with something in
`revents`, 0 after the timeout.

The loop is correct only if nothing inside it blocks. `serve` must read what is there and
return, not wait for a whole message, or one slow client stops the service for all the others.
That is what `O_NONBLOCK` is for: on a non-blocking descriptor, a `read` with nothing to read
fails at once with `EAGAIN` instead of waiting, so a handler can read *until* `EAGAIN` and know
that it has taken everything without ever being stuck. The rule for an event loop is one
sentence: the only call that waits is the `poll` at the top.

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

The cutting of messages out of the stream is where most first servers go wrong, so here it is in
full. The connection keeps a buffer across reads:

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

Suppose a client sends `{"cmd":"status"}\n{"cmd":"stop"}\n`. It may arrive as one read with both
lines, and the loop calls `on_line` twice. It may arrive as `{"cmd":"sta` and then the rest, and
the first call finds no newline and keeps eleven bytes for the next. A server that treats each
`read` as one message passes every test on the loopback interface, where small writes usually
arrive whole, and fails on a real network. The limit at the end matters as much: without it, a
client that never sends a newline makes the server store whatever it sends.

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
`execv` and `waitpid`, report how a child ended (exit status, signal, or could not start), and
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
15. A parent reads a child's output through a pipe. Why must it close its own write end, and
    why must it read to the end before it calls `waitpid`?
16. After `fork`, the parent and the child write to the same descriptor. Why do they not
    overwrite each other?
17. A loop tests a stop flag and then blocks in `read`. When is a signal lost, and what fixes it?
18. In an event loop, which call may wait, and what does `O_NONBLOCK` do for the others?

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
