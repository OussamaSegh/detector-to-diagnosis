# Notes on the solution

**Why ABA happens.** A compare-and-swap compares values, not histories. The outer `pop` checks
"is the head still 2?", and it is, but the 2 it sees is a later 2, whose successor is now 0. With
indices, ABA needs no memory reuse at all: a free list hands the same index out again at once.
With pointers, the same happens when memory is freed and allocated again at the same address.

**The tag.** The head word is (tag, index); every successful swap writes tag + 1. The outer
compare-and-swap then compares (t, 2) with (t + 3, 2) and fails; the retry reads the current head
and its current successor. A 32-bit tag repeats after 2^32 changes of the head; for ABA to slip
through, one thread would have to stop between its read and its swap for exactly a multiple of
four billion operations of the others. That is accepted in practice, and a 64-bit pointer with a
16-bit tag (in the unused high bits) is the riskier variant.

**`next_` is atomic.** A popped node's `next_` can be written by its new owner's `push` while a
slow `pop` still reads it. The value that slow pop reads is never used (its swap fails), but the
read and the write are a data race unless the slot is atomic. Relaxed is enough: the swap that
publishes the node orders it.

**The alternatives.** A double-width compare-and-swap (`cmpxchg16b`) for a pointer and a 64-bit
tag; load-linked/store-conditional on Arm, which detects any write in between; or memory
reclamation (hazard pointers, epochs) that never lets a node come back while someone may hold it,
which Exercise F7.4 takes up.

**MiniDAQ.** Its pipeline has no Treiber stack: the stages are connected by a single-producer
single-consumer ring and a bounded multi-producer queue with sequence numbers per slot, which have
no ABA problem because each slot's sequence number only grows.
