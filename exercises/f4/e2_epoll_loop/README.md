# Exercise F4.2 (M): An epoll loop with two sockets and a timer

**Goal.** `EventLoop` waits for many things at once with one `epoll_wait`: sockets that have
data, a periodic timer, and work posted by another thread. The starter serves sockets, but has
no timer and nothing that wakes the loop when another thread posts work. Add a `timerfd` and an
`eventfd`.

**Time.** 90 minutes.

**Acceptance tests** (`tests/test_event_loop.cpp`):
- two sockets are served by one loop on one thread;
- watching a bad descriptor fails;
- a timer ticks three times while a socket is served;
- a function posted from another thread runs without waiting for a socket event;
- `stop()` from another thread ends `run()`.

**Hint.** Every source of events is a descriptor: `timerfd_create` gives one that becomes readable
when the timer expires, `eventfd` one that becomes readable when somebody writes to it. Read
each one when it is reported, or a level-triggered loop reports it again at once.
