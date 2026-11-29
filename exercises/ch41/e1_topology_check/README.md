# Exercise 41.1 (E): A topology no one can misread

**Goal.** Write the check of a configuration's topology (schema 3.0, CR-0045) so that every rule
of its specification is a rule of the code: the readout nodes together read every detector block
exactly once, each node has a unique name of the allowed form, and nothing is left to a default.

**Time.** 1 hour.

**What to write** (`topology.py`): `check(topology, blocks=72)` returns a list of
`(path, message)`, one per problem, empty for a valid topology. The paths are JSON Pointers
(`/nodes/1/name`). The rules:
- `nodes` is a list of 1 to 8 nodes;
- a node's `name` is 1 to 32 characters of `a-z`, `0-9` and `-` (the whole name, checked with
  `re.fullmatch`), and unique;
- a node's `blocks` is a non-empty list of block numbers and `[first, last]` ranges, both ends
  included, `first <= last`, every number an integer from 0 to `blocks - 1` (`True` is not
  an integer here);
- no block is read twice, by the same node or by two (the problem is reported at the second);
- every block is read (one problem at `/nodes`, naming the first unread block);
- `clock_offset_ps`, if given, is an integer from -1,000,000 to 1,000,000;
- with `udp` endpoints, no two nodes share an address and port.

**Starter.** `starter/topology.py` checks the name with `re.match`, finds a block listed twice
only within one node, and never asks whether every block is read.

**Acceptance** (`tests/test_topology.py`): the valid topologies pass, and each rule's violation
is reported at its path.
