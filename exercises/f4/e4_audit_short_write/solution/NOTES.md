# Notes on the solution (and the review)

**Finding 1, the severe one: a short write is reported as success.** `write` may write fewer
bytes than asked: to a pipe or a socket whose buffer is nearly full, to a file when the disk
fills, or when a signal arrives after part of the data was copied. The function returns 0 and
the sink acknowledges a block whose end is missing. Input: a pipe to a slow reader, or a fake
that takes 3 bytes per call. Fix: loop, and write the rest.

**Finding 2: `EINTR` is reported as a failure.** A signal that arrives before any byte is written
makes `write` return -1 with `errno` set to `EINTR`. That is not an error; try again.

**Finding 3: a write of 0 bytes.** It is not an error number, but a loop that retries it forever
hangs. Stop and report it.

**Finding 4: the evidence.** One write of 70 kB to a regular file in `/tmp`, which in practice
completes in one call. It is the one case where the claim holds. The specification names pipes
and sockets.

**What the test fakes give.** The write call is a parameter, so a test can produce in a
millisecond what a real disk produces once a month. MiniDAQ does the same with `FileOps` in the
list-mode sink (Chapter 18 shows how its tests use it).
