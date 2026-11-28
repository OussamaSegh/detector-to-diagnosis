# Notes on the solution

**Why increments are lost.** `value_ = value_ + 1` is three steps: read, add, write. Two threads
that both read 41 both write 42, and one hit is gone. The `yield` makes the window wide, but the
window exists without it: on a multicore machine the loss shows within a few thousand
increments.

**Why it is undefined behavior, not just a wrong number.** Two threads accessing the same
non-atomic object, one of them writing, without synchronization, is a data race, and the
standard says the whole program's behavior is undefined. The compiler may keep `value_` in a
register for the whole loop, and write it once at the end.

**Two fixes.** A mutex makes the read, the pause and the write a critical section: one thread at
a time. An atomic makes the read-modify-write itself indivisible (`fetch_add` compiles to one
`lock xadd` on x86). The atomic is faster and cannot deadlock; the mutex is the tool when more
than one value must change together.

**`memory_order_relaxed`.** Enough for a counter that nobody uses to decide what other memory to
read. Chapter 3 explains when acquire and release are needed.

**ThreadSanitizer.** It instruments every memory access and reports two accesses from different
threads that are not ordered by any synchronization. It finds the race even in a run where the
total happens to be right.
