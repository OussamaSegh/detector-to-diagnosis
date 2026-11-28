# Notes on the solution

**One wait for everything.** `epoll_wait` returns the descriptors that are ready. A socket, a
timer and a wake-up are all descriptors, so one thread waits for all of them without a timeout
and without spinning. This is the reactor pattern (Chapter F6); MiniDAQ's control server is one,
with `poll` instead of `epoll`.

**Level-triggered.** `EPOLLIN` without `EPOLLET` reports a descriptor as long as data waits. The
handler may read part of it, and the loop calls it again. With `EPOLLET` (edge-triggered) the
descriptor is reported once per arrival, and a handler that does not read until `EAGAIN` never
hears of the rest.

**The timerfd.** Reading it returns the number of expirations since the last read, 8 bytes. A
loop that was busy for three periods learns that it missed two ticks.

**The eventfd.** `post` and `stop` may be called from any thread. Writing 1 to the eventfd makes
it readable and wakes `epoll_wait`; the loop reads it back to 0 and runs the posted functions.
The queue itself is protected by a mutex, and the functions run outside the lock.

**A copy of the handler.** A handler may unwatch its own descriptor, which destroys the
`std::function` it is running in. Calling a copy keeps the object alive until it returns.
