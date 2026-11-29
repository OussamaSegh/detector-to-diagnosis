# Task: the node merge (first draft of the specification)

Several readout nodes each send a time-ordered stream of singles, `(time, crystal)` pairs, and
time markers. Write `Merge(nodes)` with `push(node, singles)`, `advance(node, t)`, `end(node)`
and `drain()`, in `merge.py`, with its tests.

Requirement (draft 1): **The node merge shall merge the nodes' streams into one stream in time
order, releasing a single once every node has reached its time.**

A node reaches a time by sending a single or a marker at that time, and has reached every time
once it ended. Keep the merge small; it runs on the hot path.
