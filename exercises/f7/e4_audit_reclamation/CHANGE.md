# The recorded change: "A lock-free queue for the monitoring events"

This change was written for the book, as a coding assistant would propose it, and is frozen
here. Review it as
you would review a colleague's change, then fix it.

## Specification given to the assistant

> Add `Queue`, a multi-producer, multi-consumer queue of 64-bit values that takes no lock, for the
> monitoring events that several pipeline threads send to the status thread. Nodes come from
> `NodePool`; every node is given back to the pool exactly once, and no node is read after it
> has been given back. Several threads may push and pop at the same time.

## Transcript (excerpt)

> **Assistant:** I implemented the Michael-Scott queue in `ms_queue.hpp`. `pop` swings `head_` to
> the next node with a compare-and-swap and frees the old dummy right away, since once it is
> unlinked no new reader can reach it. The stress test with two producers and two consumers moved
> 100,000 values correctly in 50 runs out of 50.

## The patch (the part that frees)

```diff
+      const std::int64_t v = pool_.live(next)->value;
+      if (head_.compare_exchange_weak(head, next)) {
+        pool_.free(head);  // unlinked: nobody can reach it any more
+        return v;
+      }
```

The whole file is `starter/ms_queue.hpp`. `NodePool` keeps a freed node's memory and counts every
read of it through `live()`, so a test can show the mistake on one thread instead of hoping a
crash happens.
