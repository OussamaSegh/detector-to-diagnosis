# Notes on the solution

**The bug.** Unlinking a node stops *new* readers; it does nothing about a reader that loaded the
pointer before the unlink. In the starter, thread A loads `head`, thread B pops and frees that
node, and A reads `head->next` from freed memory. With `delete`, that read can return garbage, and
A's next compare-and-swap can install it; with memory that the allocator has handed out again,
it is also ABA. Fifty clean stress runs say that the window is small, not that it is closed.

**Hazard pointers** (Maged Michael, 2004). Before a pop reads a node, it publishes the node's
address in a slot of its own and checks that the node is still the head; from that moment, the
node is not freed while the slot holds it. A pop that unlinks a node retires it; every
`kRetireBatch` retirements, the retired nodes that no slot holds are freed. The number of nodes
waiting is bounded by the batch plus the number of slots.

**What the solution does not do.** Retiring takes a mutex, so `pop` is lock-free up to its
retire and not after; a production version keeps one retire list per thread. The slots are
claimed per operation with a compare-and-swap, which costs a few atomic operations per call; a
production version gives each thread its slots once.

**The alternatives.** *Epoch-based reclamation* (RCU, `crossbeam-epoch`) frees a node when every
thread has passed a quiescent point since it was retired: cheaper per read, but one stalled thread
stops all freeing. *Reference counting* on every node is simple and slow. C++26 adds
`std::hazard_pointer` and `std::rcu_domain` to the standard library (P2530, P2545); check what
your compiler ships before relying on them. GCC 13 and Clang 18, the compilers of this book, do
not.

**MiniDAQ.** Its pipeline needs none of this: its queues are bounded rings of fixed slots,
allocated once, so no slot is ever freed while the pipeline runs.
