# Exercise F5.2 (M): A bounded blocking queue

**Goal.** `BoundedQueue<T>` connects a producer thread and a consumer thread, as the stages of
MiniDAQ's pipeline are connected. The starter has a mutex but neither waits nor has a bound: a
consumer that finds the queue empty gives up, and a fast producer fills memory. Add two condition
variables so that `push` waits while the queue is full, `pop` waits while it is empty, and
`close` wakes every waiting thread.

**Time.** 60 minutes.

**Acceptance tests** (`tests/test_bounded_queue.cpp`):
- order is kept, and `try_push` refuses an item when the queue is full;
- `pop` waits for a `push` from another thread;
- `close` wakes a waiting consumer, refuses new items and still delivers what is left;
- four producers and four consumers move 40,000 numbers through a queue of 8: every number
  arrives once, and the queue never holds more than 8.

**Hint.** Always wait with a predicate, `cv.wait(lock, [&] { return ...; })`: a condition
variable may wake without a notification, and another consumer may have taken the item first.
