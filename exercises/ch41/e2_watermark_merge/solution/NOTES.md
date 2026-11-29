# Exercise 41.2: notes

The starter fails every test: it releases up to the largest watermark, so the slowest node's
singles arrive after later ones were released; and with `<=` it releases a time that a node at
exactly that time may still repeat.

Design choices:

- **Strictly earlier.** The specification's one hard sentence. A node whose watermark is `t` has
  promised nothing earlier than `t`; it has not promised nothing *at* `t`. A merge that releases
  `t` when every node is at `t` is right for every input without equal times, and wrong for the
  first run with two singles in the same picosecond on one node, which a 38-bit counter of 1 ps
  produces at high rates. Exercise 41.4 is that mistake, made by an agent from a draft that did
  not say it.
- **No time before a node has said anything.** A node that has delivered nothing has no
  watermark; treating it as minus infinity is the same rule, written as data.
- **The order of equal times** is part of the output, so it is specified (node, then send
  order) and the heap's key carries it. Without it the oracle comparison would fail at random,
  and someone would weaken it to a comparison of sorted multisets, which hides misorders.
- The oracle is the definition of the output, not a second implementation of the merge: every
  single, sorted. That is why it can judge any merge.
