# Exercise 41.2 (M): A merge that waits for every node

**Goal.** Merge the time-ordered streams of several readout nodes into one time-ordered stream,
releasing a single only when no node can still send an earlier one (SRS-MRG-006), and check it
against the single-node oracle: the same singles sorted as one stream.

**Time.** 2 hours.

**What to write** (`merge.py`), a class `Merge(nodes)`:
- `push(node, singles)`: a chunk of that node's singles, each a `(time, crystal)` pair, in
  non-decreasing time order within the node (equal times are allowed);
- `advance(node, t)`: a time marker, the node's promise that nothing earlier than `t` follows;
- `end(node)`: the node sends nothing more;
- `drain()`: the singles that can be released now, in time order, as a list.

A node's **watermark** is the latest time it pushed or promised, or no time before it has done
either, or infinity once it ended. Release exactly the singles whose time is **strictly earlier**
than the smallest watermark: a node whose watermark equals a single's time may still send another
single at that time. Equal times from different nodes come out in node order, equal times from
one node in the order it sent them. A single earlier than its own node's watermark at the time it
is pushed is a broken promise: count it in `late` and drop it.

**Starter.** `starter/merge.py` releases up to the largest watermark, with `<=`.

**Acceptance** (`tests/test_merge.py`): random divisions of a run among one to eight nodes, cut
into random chunks with random markers, give exactly the oracle's stream; nothing is released
while a node has said nothing; equal times are released only when it is safe and in node order;
a broken promise is counted.
