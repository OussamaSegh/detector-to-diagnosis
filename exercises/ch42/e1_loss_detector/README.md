# Exercise 42.1 (E): When is a silent node lost?

**Goal.** Write the loss detection of the node merge (SRS-MRG-008) on its own: a node is lost
when nothing has arrived from it for the loss timeout while another node has delivered within
that time, and never while every node is silent.

**Time.** 1 hour.

**What to write** (`loss.py`), a class `LossDetector(nodes, timeout_ns)`. Times are the
reader's steady clock in nanoseconds, never the data's times:
- `arrived(node, now)`: something (a single or a marker) arrived from the node at `now`;
- `end(node)`: the node ended; an ended node is never lost;
- `check(now)`: the nodes newly declared lost, in node order; and `state(node)`, one of
  `"delivering"`, `"silent"`, `"lost"`, `"ended"`.

The rules, in order: every node's clock starts at the first call (of either kind); a node is
**quiet** when `now - last arrival >= timeout_ns`; if no open node (neither lost nor ended) is
delivering, every quiet node is `"silent"` and its clock is reset to `now`, because silence
counts only while another node delivers; otherwise a quiet node is `"lost"`, declared once, and
stays lost whatever arrives later.

**Starter.** `starter/loss.py` declares every quiet node lost, also while every node is silent.

**Acceptance** (`tests/test_loss.py`): lost after the timeout and not before; none lost while all
are silent; after the run resumes, the silence of the others counts from then; ended nodes are
never lost; declared once.
