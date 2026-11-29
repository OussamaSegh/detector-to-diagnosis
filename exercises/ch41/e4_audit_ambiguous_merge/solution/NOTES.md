# Exercise 41.4: notes

The starter fails two of the three tests (finding nothing, it cannot be wrong about the corrected
merge): with times from `random.random()`, two singles never share a time, so the search never
meets the input on which the merge is wrong, exactly as the agent's own tests never did.

Design choices:

- **The counterexample comes from the inputs the draft is silent about.** Times are drawn from
  five values, so that equal times within a node and across nodes are the rule, not the
  exception. They are common in a run too: a node that delivers 5 million singles per second
  (a mean gap of 200,000 ps) gives two in the same picosecond about 25 times a second
  (5e6 x 1/200,000).
- **A directed probe and a property, for different findings.** The probe names the cause (an
  equal time released while a node may still repeat it); the property shows the consequence (a
  single missing) and lets the audit check that it is counted.
- **The corrected merge must pass the same search**, or the audit proves nothing: an audit that
  rejects everything is as useless as one that accepts everything.

A review (`REVIEW.md`), for comparison:

- **Draft 1 left open** whether a node that has reached `t` may still send `t` again, and what
  happens to a single that arrives too late. "Reached its time" reads as "at or after".
- **The agent filled it** with "at or after" (`<=`), and then reasoned from its own reading: a
  single at a time already released "can only be a repeat", so it skips it without counting.
  The first wrong reading makes the second look safe. A node that sends two singles in the same
  picosecond loses the second, and nothing says so, which is hazard H-01.
- **Not supported:** "the tests show the output equals the sorted input". The tests use
  `random.random()` times, which never repeat, so they cannot show it for the input that matters.
- **Draft 2** (SRS-MRG-006 as MiniDAQ has it): "The node merge shall subtract each node's
  configured clock offset and merge the nodes' streams into one stream in the pipeline's time
  order, releasing a single only when every node has delivered a later time or ended." With
  SRS-MRG-004 for the late single: count it and drop it. "Later", not "at or after".
