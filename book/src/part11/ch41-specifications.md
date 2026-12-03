# Specifications an agent cannot misread {#ch41}

::: box-why
An agent implements what a specification says, and where the specification says nothing it
implements what seems most likely. A person does the same, but a person usually asks, and an agent
usually does not: it fills the gap, writes tests that agree with how it filled it, and reports that
every test passes. The cure is not a longer specification. It is a specification in which every
word that changes the result has one meaning, and an acceptance test that the person writes, that
a wrong implementation fails, and that does not depend on how anyone reads the words. This chapter
builds the first piece of a scanner read out by several PCs and uses it to teach that skill: where
to divide the work, what the merge of the nodes' streams must promise, and how the single-node
sorter becomes the oracle that judges every division.
:::

**A day in the life.** A larger scanner is planned, and one acquisition PC will not read all of
its blocks. An engineer writes the first requirement of the merge in a sentence: the merge shall
merge the nodes' streams into one stream in time order, releasing a single once every node has
reached its time. An agent implements it in an afternoon. Its tests split a simulated run between
two nodes, merge it, and compare the result with the sorted input; they pass, and the agent says
so. The next week a count-rate measurement at 5 million singles per second shows a sensitivity a
few parts per million lower with two nodes than with one. Nobody would see it on an image, and
nothing in the run record says that anything was lost. It takes a day to find. "Reached its time"
had been read as "at or after", so a single at a time that another node had already reached was
released; a later single at the same picosecond from the slower node arrived after it, looked like
a repeat to the agent's code, and was dropped without a count. Every word of the agent's code was a
faithful reading of the sentence. The sentence was the defect.

## Learning objectives {.unnumbered}

After this chapter you can:

1. Explain why the coincidence search of a scanner read by several PCs cannot be divided by
   node, and where it can be divided instead.
2. Specify a merge of time-ordered streams so that its release rule, its equal times and its late
   inputs each have one meaning.
3. Find the words of a requirement that an implementer has to fill in, and replace each with a
   statement that a test can check.
4. Use a trusted single-stream implementation as the oracle of a property test over every division
   of the work.
5. State where a partition's boundary may lie as a requirement, derived from the window that must
   not cross it.
6. Make an interface refuse what it cannot be sure of: a configuration without a topology, a
   record without its nodes.
7. Give a specification and its acceptance tests to an agent so that its result is judged by the
   tests you wrote, not the tests it wrote.

## Prerequisites and estimated time {.unnumbered}

Chapter 10 (the coincidence sorter), Chapter 12 (the list-mode format), Chapter 14 (testable
requirements), Chapter 18 (property-based tests), Chapter 37 (an assistant in the repository) and
Chapter 6 (architecture decisions). Python as in Part VII. Reading: about 3 hours. Exercises: 7
hours. Milestone: 3 hours. If time is short, do Exercises 41.2 and 41.4.

## The scanner as several readout nodes

MiniDAQ's scanner has 72 detector blocks. Until release 2.2 one acquisition PC read all of them:
the front-end boards sent their packets to one network interface, one reader decoded them, and one
pipeline sorted the singles and searched them for coincidences (Chapters 9 to 11). A larger
scanner, or the same scanner at a higher rate, needs more than one PC to read its blocks. Each such
PC is a **readout node**: it reads some of the blocks, decodes their singles, and sends them on as
one time-ordered stream stamped with its own clock.

Three things follow, and each became a part of release 3.0:

- **Which PC reads which blocks is part of what a run is.** A run read by two nodes that each read
  half of the blocks is a different run from one in which one node read everything and the other
  nothing, even if both produce files. Schema 3.0 of the acquisition configuration therefore has a
  required `topology` (CR-0045, ADR 0048), and a 2.x file without one is refused, not read with an
  assumed division.
- **Each node has its own clock.** The clocks are distributed (Chapter 38), but each node's time
  stamps carry the offset of its own path; the topology gives each node a `clock_offset_ps`,
  measured and bounded to 1 µs either way.
- **A coincidence can have its two singles in two nodes.** This is the fact the rest of the
  chapter turns on.

The configuration's types state the topology as the reader sees it:

```{.cpp include="minidaq/include/minidaq/config/acquisition_config.hpp" snippet="topology"}
```

A file for two PCs, each reading half of the ring:

```json
"topology": {
  "loss_timeout_ms": 200,
  "nodes": [
    {"name": "east", "blocks": [[0, 35]], "udp": {"address": "192.0.2.10", "port": 7701}},
    {"name": "west", "blocks": [[36, 71]], "clock_offset_ps": -1200,
     "udp": {"address": "192.0.2.11", "port": 7701}}
  ]
}
```

A file for one PC says so: one node, `node-0`, with `"blocks": [[0, 71]]`. Nothing is implied by
the absence of a key. The loss timeout is Chapter 42's subject.

## Where to divide the work

Dividing a computation among workers is a decision about where the work's dependencies are not.
Two divisions suggest themselves here, and only one survives a look at the physics.

**By node.** Each node could search its own singles for coincidences and send coincidences
instead of singles. That would divide the search as the detector is divided, and it would lose most
of the coincidences. The two photons of an annihilation leave in opposite directions (Chapter 8),
so the two singles of a true coincidence are, for most lines of response, in blocks on opposite
sides of the ring. With the blocks divided into two contiguous halves, as above, a line of response
through the centre of the field of view always has one end in each half. A search per node would
find only the coincidences whose lines lie within one half: the edge of the field of view, and
scatter.

**By time.** Each worker could take a slice of the run's time and search all of the blocks' singles
in it. Every coincidence has both of its singles within one window of each other, so a slice that
holds all of a window's singles finds all of its coincidences. The dependency that remains is at
the slices' boundaries: a window that opens near the end of one slice holds singles from the next.

MiniDAQ's acquisition does neither, for now: it **merges** the nodes' streams into one
time-ordered stream and gives that to the one coincidence sorter it already had. The merge is
cheap compared with the search (a heap of eight heads), the sorter is the most tested code in the
product, and the division by node happens where it costs nothing, in the reading of the blocks.
The division by time is what a faster search would need next, and Exercise 41.3 specifies it.

Both choices have the same shape as a specification problem. Each division is correct only under
a condition the division itself does not show: the merge only if it never releases a single that
another node can still precede; the time slices only if their boundaries lie where no window can
cross them. Each condition is a requirement, and each is the kind of requirement that an
implementer fills in by guessing.

## The merge, specified twice

The node merge takes the nodes' streams, subtracts each node's clock offset, and releases singles
in time order. It cannot release a single just because it is the earliest it holds: a node that has
sent nothing for a while may still send something earlier. It can release a single at time *t* only
when every node has shown that it will send nothing earlier than *t*. A node shows that by sending
a single or a **time marker**, a word that carries only a time and promises that nothing earlier
follows from that node (the time marker of the MDQ-P1 format, Chapter 24). The
smallest of the nodes' promised times is the **watermark**: everything earlier can be released.

That is the idea. The first draft of the requirement, the one in the day in the life, was:

> The node merge shall merge the nodes' streams into one stream in time order, releasing a single
> once every node has reached its time.

It reads well, and it leaves four questions open. Each has two reasonable answers, and an
implementer who does not ask picks one:

| The words | The question they leave | The answer an agent filled in | What the merge must do |
|---|---|---|---|
| "reached its time" | May a node that has reached *t* still send another single at *t*? | No: release at the watermark itself (`<=`) | Yes: release only times strictly earlier than the watermark |
| (nothing) | What happens to a single earlier than one already released? | It must be a repeat: skip it | Count it and drop it, as a loss |
| "in time order" | In what order are equal times from different nodes released? | Whatever order the heap gives | By time, then by node: the same input gives the same stream |
| "its time" | The node's clock, or the true time? | The node's clock | The true time: subtract the node's offset first |

The first two answers together are the defect of the day in the life, and they are worth looking
at as a pair. The first reading (`<=`) is a plausible reading of "reached". The second reading is
not a reading of anything, since the draft says nothing about late singles; the agent derived it
from the first. If a single at *t* is released only when every node has passed *t*, then a later
single at *t* can only be a duplicate. One wrong reading made a second wrong decision look safe,
and the second one hid the first: a single that should have been counted as lost was skipped as a
repeat, so no counter moved. Equal time stamps are not rare. A node that delivers 5 million singles
per second has a mean gap of 200,000 ps, so two singles in the same picosecond happen about 25 times
a second. MiniDAQ had defects of exactly this kind before (MDQ-PR-017 and MDQ-PR-027, both about
singles with equal times), which is why the second draft is explicit about them.

The second draft is what the SRS holds (SRS-MRG-006, with SRS-MRG-004 for the late single and
SRS-MRG-005 for the order of ties):

> The node merge shall subtract each node's configured clock offset and merge the nodes' streams
> into one stream in the pipeline's time order, releasing a single only when every node has
> delivered a later time or ended.

"A later time", not "its time". "Delivered", which a marker does, not "reached", which could mean
anything. "Or ended", so that a node that has finished does not hold the run back for ever.
"The pipeline's time order", which Chapter 10 defined, including ties. Each of these words answers
one question of the table, and each can be tested. The code follows the sentence. A node's push
corrects its clock and counts what it delivers:

```{.cpp include="minidaq/src/processing/node_merge.cpp" snippet="push"}
```

The merger underneath releases only what is strictly earlier than the limit, which for the node
merge is the watermark of every node:

```{.cpp include="minidaq/src/processing/stream_merger.cpp" snippet="release"}
```

The test that the agent's tests lacked takes four lines: two nodes, a single at 100 ps from each,
the first node's marker at 100 ps, and nothing released until the second node has said something
later than 100 ps. Exercise 41.2 builds the merge with that test among its acceptance tests;
Exercise 41.4 is the audit of the agent's version.

## What makes a requirement hard to misread

The second draft was not found by thinking harder about the sentence. It was found by listing, for
each word that changes the result, the inputs on which two readings differ, and then writing the
answer as a statement about those inputs. That list is the same for most requirements of a data
path, and it is worth keeping as a checklist:

- **The boundary.** Every comparison has a strict and an inclusive reading. Write which:
  "earlier than", "at or before". In MiniDAQ, every window, timeout and limit says which.
- **The unit and the clock.** "200" is milliseconds or microseconds; "the time" is the node's clock,
  the true time or the reader's steady clock. Name the unit at the number and the clock at the time.
  Chapter 42's audit is a timeout written in the wrong unit.
- **The empty and the silent.** What the component does with no input, with one input silent while
  others deliver, with every input silent. These are the cases a quick test never builds.
- **The late, the duplicate and the out of order.** What happens to an input that breaks the
  promise the component relies on. The answer is almost always "count it", because a component
  that drops something silently turns a defect into a data loss nobody sees (hazard H-01).
- **Ties.** Two inputs equal in what the component orders by. Say what decides between them, so
  the output is a function of the input and not of the timing.
- **The quantity that shows it.** Each loss has a counter, and the requirement names it. A
  requirement that says "shall not lose" cannot be tested; one that says "shall count every single
  it drops in `late`" can.
- **The oracle.** Name the simpler thing whose output the component's output must equal. If there
  is none, say what property the output has instead.

The checklist does not make a requirement longer by much. SRS-MRG-006 has 37 words. It makes each
word carry a decision, and it gives the person who writes the acceptance tests the list of tests to
write: one per item, at the boundary.

There is a second use for the list. When an agent is given a specification, a useful first step is
to ask it, before it writes any code, which of these questions the specification leaves open. It
will usually find some. What it should not be asked to do is answer them: each answer is a
decision about the product, and the person who owns the requirement makes it.

## The oracle as the acceptance test

A property test (Chapter 18) checks a statement over many generated inputs instead of a few chosen
ones. Its hardest part is the statement. For a merge of several nodes' streams there is an
unusually good one, because MiniDAQ already had a trusted way to process the same singles: as one
stream, read by one PC, sorted by the sorter of Chapter 10. That gives the requirement its oracle
(SRS-MRG-007):

> For any division of the blocks among nodes and any clock offsets within the bound, the
> coincidences of the merged run shall equal, coincidence for coincidence, those of the same
> singles sorted as one stream.

The test generates a run, divides its blocks among one to eight nodes at random (contiguous ranges
or any assignment), gives each node a random clock offset within the bound, cuts each node's stream
into chunks of random sizes with random markers, merges them, and compares the coincidences with
those of the undivided run:

```{.cpp include="minidaq/tests/unit/test_readout_nodes.cpp" snippet="oracle"}
```

Four decisions make it a test that a wrong merge fails:

- **It compares coincidences, not singles.** Two merges can release the same singles and still
  differ in the order of equal times, which changes which single opens a window and therefore which
  pairs form. The coincidences are what the product delivers; the singles are the means.
- **It compares with the undivided run, not with a sorted copy of the merged output.** A test that
  sorts the merge's output and compares it with the output would pass a merge that reorders
  nothing and drops a single.
- **Its inputs are drawn where the defects are.** Rates from 5 to 44 million singles per second, so
  that equal times happen; offsets up to the bound, so that a node's corrected times interleave
  with another's; chunks cut anywhere, so that a tie can fall across two pushes.
- **It also asks that nothing was counted as late or out of order.** An oracle comparison alone
  would accept a merge that drops and counts; the counters say whether the merge kept its promise.

The single-node oracle has a limit that should be stated where it is used: it judges the merge's
logic, not its timing. A merge that is correct and too slow, or correct and holds memory without
bound when a node falls silent, passes it. Those are measured (Chapter 42 measures the silent node).

## The boundary as a requirement

The division by time is not in MiniDAQ's acquisition, but it is the division a reconstruction tool
or a faster search would use, and it shows the other half of the skill: a requirement that states
where a partition's boundary may lie.

The coincidence search opens a window at a single that no earlier window holds, and the window
holds every single up to `window_ps` later (Chapter 10). A slice that ends while a window is open
cuts it in two: the slice's search sees a window missing its last singles, and the next slice's
search opens a window at a single that should have been inside the previous one. Both change which
coincidences form. With the delayed window for randoms, a window also opens a second window
`delay_ps` later, so the dependency reaches `window_ps + delay_ps` past a window's opener. That sum
is 104 ns with MiniDAQ's defaults, the same quantity whose neglect was MDQ-PR-007, a sorter that
held its last 104 ns of singles.

There are two obvious ways to state the division. Only one of them is correct, and whichever is
chosen is a requirement, not an implementation detail:

- **Overlap.** Each slice reads a margin of the next slice's singles, at least the window plus the
  delay, and reports only the coincidences whose opening single lies in its own slice. This looks
  safe and is not. The margin repairs the end of a slice but not its start. The next slice begins
  its search fresh at its first single, and when the previous slice's last window was still open
  at the boundary, that single belonged to the previous window. The fresh search opens a window at
  it, the opener lies in the new slice's range, so the rule of ownership keeps the window, and
  every later window of the slice can shift until the next gap. Reading a margin backwards does not
  help either: which single opens a window at the boundary depends on every window before it, back
  to the last gap longer than the window, so no fixed margin is enough on a dense run. A
  simulation of random runs shows it quickly: wherever a window straddles a boundary, the overlap
  rule's coincidences differ from the whole run's.
- **Boundaries at gaps.** A slice begins at the first single after the nominal boundary that
  follows a gap longer than the window (and the delay, if there is a delayed window). No window
  can cross such a gap, so the slices' searches are independent. Its requirement names the gap.

Exercise 41.3 takes the second, because it is correct, and because it can be checked with no
knowledge of the search's internals: the slices' coincidences together must equal the whole run's
search, which is the same oracle as the merge's. A test that cuts at the nominal boundaries passes on most runs, since most
boundaries fall in a gap; it fails only when a window straddles one, which at a high rate is often
enough to matter and rare enough to escape a test of a few cases. The acceptance test therefore
places windows across nominal boundaries on purpose.

The general lesson is that a partition is specified by its boundary. "Divide the work" names the
goal; the requirement is the sentence that says where the work may be cut and why nothing crosses
the cut.

## The format names the node

A merged run is one stream of singles, and the coincidence sorter needs nothing more. The run's
readers need one more thing: which node each single came from. Chapter 42's partial scan is the
reason. A run that lost a node is complete up to a time and incomplete after it, and only the
lost node's blocks are affected; a reader that cannot tell which coincidences involved that node's
blocks cannot use the run in part, and a verifier cannot check that the merge assigned singles to
the right nodes.

So the list-mode format changed (CR-0046, ADR 0049). An MDQ-L2 record is 20 bytes: the 16 bytes of
the MDQ-L1 record of Chapter 12, then `node_a` and `node_b`, the readout nodes of its two singles,
and a reserved 16-bit word. The major version is 2. Each single's node is the node that reads its
crystal in the run's topology (SRS-LMF-010), and the metadata states the topology, so a file can be
checked on its own: `minidaq_listmode verify` reads the topology from the metadata, as untrusted
input, and counts every record whose nodes are not the nodes that read its crystals
(SRS-LMF-011).

A format change is the kind of interface decision Chapter 43 is about, and two of its choices
belong here because they are specification choices:

- **The record size follows the major version, and nothing else.** A reader takes 16 bytes for
  major version 1 and 20 for major version 2, and refuses a file whose stated record size is not
  its version's (SRS-LMF-003, SRS-LMF-009). A reader that took the record size from the header
  alone would read a damaged header's records at the wrong stride, and every field after the first
  record would be garbage that looks like data.
- **An old file's nodes are unknown, not zero.** MDQ-L1 records are read with both nodes `0xFF`.
  Reading them as node 0 would be a guess that looks like a fact, and a later analysis by node
  would put every single of an old run in the first node.

## The configuration refuses what it cannot be sure of

The topology is required, and a 2.x file is refused. That was a choice, and ADR 0048 records the
option that was not taken: an optional topology, defaulting to one node that reads every block.
It would have read every old file as before. It would also have read a new file whose author forgot
the topology as a one-PC run, without a word, on a scanner with two PCs: the second PC's blocks
would simply be missing, which is the partial scan of Chapter 42 caused by a default.

The refusal points to the way out. The reader's version check names the migration note, and the
tool converts the file and says what it changed:

```text
tools/migrate_config.py old.json -o new.json
tools/migrate_config.py new.json --check
```

A 2.x file for one PC becomes one node that reads every block; a 2.2 file with `source.nodes`
becomes that many named nodes with the contiguous blocks and offsets 2.2 gave them. Every other key
keeps its name, its place and its meaning, so a converted file gives the same run;
`docs/migration-3.0.md` lists every change and the reason for each.

The topology's own check is a small specification exercise (Exercise 41.1): every block read by
exactly one node; names of the allowed form, matched whole (coding standard rule 3.6), and unique;
each problem reported at its JSON Pointer. The rule that is easiest to leave out is the one the
reader most needs: that every block is read by some node. A check that looks only at what is
listed cannot see what is missing.

## Giving the specification to an agent

With the requirement written and the acceptance tests in place, the implementation can go to an
agent, and its result can be judged without trusting its account of it. The order of the work is
the point:

1. **The person writes the requirement and the acceptance tests first,** and commits them. The
   tests fail, since nothing implements them yet. For the merge, they are the oracle property test
   and the directed tests of the checklist: the boundary, a silent node, a late single, ties.
2. **The task names the files the agent may change** and the tests it must not change. A test
   file the agent may edit is a test file it may weaken, and an agent under pressure to make a test
   pass will sometimes change the test (Chapter 37).
3. **The agent is asked first for the questions the specification leaves open.** The answers are
   the person's, and each one changes the requirement and adds a test, before any code.
4. **The agent implements, and adds its own tests.** Its tests are welcome and are not evidence:
   they encode its reading.
5. **The review starts with the tests' diff,** then the acceptance tests' result, then the code.
   A change that touches a test it was told not to touch is returned without reading further.

The recorded session of Exercise 41.4 shows the first draft given to an agent without steps 1 and
3: no acceptance test of the person's, no question asked. The agent's code and its tests agree, and
both disagree with what the product needed. The audit's method is the one this chapter built:
generate inputs where the specification was silent (equal times, a late single), run the agent's
merge and a merge written from the second draft, and compare both with the oracle.

The recorded sessions in this Part were written for the book, to show a pattern clearly; they are
not logs of a particular agent or model. The pattern itself is common, and Chapter 45 shows how the
project's workflow records the sessions it actually uses.

::: box-mistakes
- **A requirement that says what, not when.** "Release in time order" without "only when every
  node has delivered a later time" is satisfied by a merge that releases too early.
- **"At or after" left to the reader.** Every comparison of a requirement names its boundary.
- **A silent drop.** Every input a component refuses is counted, and the counter is named in the
  requirement.
- **A test that compares a component's output with itself,** such as a sorted copy of the merged
  stream. Compare with an independent oracle: the undivided run.
- **Random inputs that never repeat.** Times from a continuous distribution never tie; the defects
  of a merge are at ties. Draw inputs where the specification is silent.
- **Dividing the search by node.** A coincidence's singles are on opposite sides of the ring.
- **A partition without a boundary rule.** Say where a slice may begin, derived from the window it
  must hold.
- **A default for a structure that defines the run,** such as a topology. Refuse the file and
  convert it with a tool that says what it changed.
- **Letting the agent change the acceptance tests.**
:::

## What this leaves out

The clock offsets' measurement and their drift during a run, which Chapter 38 covers for boards and
which a node adds a path to; a merge over the network with retransmission, which MiniDAQ does not
do (a lost datagram is a counted loss, Chapter 23); load balancing among nodes, since the topology
is fixed for a run; formal specification languages such as TLA+, which state such a merge exactly
and check it exhaustively for small cases, and which a team with a larger protocol should know;
and the division of the reconstruction, which Part XII parallelizes over the data instead.

::: box-regulated
- **Requirements.** SRS-MRG-006 and SRS-MRG-007 (CR-0037, release 2.2), SRS-CFG-018 (CR-0045),
  SRS-LMF-003, SRS-LMF-004 and SRS-LMF-008 to SRS-LMF-011 (CR-0046). Each names its boundary, its
  counter or its oracle.
- **Risk.** A merge that drops singles is a cause of H-01, data loss; a topology read with a
  default is a cause of H-04, a configuration that changes the run without a word. The required
  topology and the refusal of 2.x files are the controls; CR-0045 records the analysis.
- **Interfaces.** Schema 3.0 and MDQ-L2 are interface changes, each with an approved change request
  before the code and an ADR (0048, 0049), and each refuses the old form with a message that names
  `docs/migration-3.0.md`.
- **Verification.** The oracle property test is the verification of SRS-MRG-007; the directed tests
  of each boundary are in the trace matrix with their requirements.
- **Records of this chapter.** `docs/regulatory/changes/CR-0045-configuration-schema-3-topology.md`,
  `docs/regulatory/changes/CR-0046-list-mode-format-mdq-l2.md`, `docs/adr/0048-a-topology-of-named-readout-nodes.md`,
  `docs/adr/0049-each-record-names-the-readout-node-of-each-single.md`, `docs/migration-3.0.md`.
:::

::: box-askteam
1. Which of our components has a trusted, simpler version that could be its oracle?
2. For each comparison in our requirements, does the text say whether the boundary is included?
3. Which of our components drop inputs, and which counter shows each drop?
4. How do our tests generate equal values, silent inputs and late inputs, or do they?
5. When an agent implements one of our requirements, who writes the acceptance tests, and may the
   agent change them?
6. Which of our configuration keys have a default that changes what a run is?
7. Where we divide work among threads, processes or machines, where is the boundary rule written?
:::

## Exercises {.unnumbered}

**Exercise 41.1 (E): A topology check with every rule.** *Goal:* check a schema 3.0 topology so
that every block is read by exactly one node, every name is of the allowed form and unique, and
each problem is reported at its JSON Pointer. *Starter:*
`exercises/ch41/e1_topology_check/starter/topology.py`, which matches names with `re.match`, finds
a block listed twice only within one node, and never asks whether every block is read.
*Acceptance:* `tests/test_topology.py` passes: the valid topologies pass and each rule's violation
is reported at its path. *Time:* 1 hour.

**Exercise 41.2 (M): A watermark merge against the oracle.** *Goal:* merge several nodes' streams,
releasing a single only when every node has delivered a later time or ended, ties by node, late
singles counted. *Starter:* `exercises/ch41/e2_watermark_merge/starter/merge.py`, which releases up
to the largest watermark, with `<=`. *Acceptance:* `tests/test_merge.py` passes: random divisions
among one to eight nodes, in random chunks with random markers, give exactly the oracle's stream;
nothing is released while a node has said nothing; equal times are released only when safe and in
node order; a broken promise is counted. *Time:* 2 hours.

**Exercise 41.3 (M): Slices that no window crosses.** *Goal:* specify where a slice of a run may
begin so that the slices' coincidences together equal the whole run's, and implement it.
*Starter:* `exercises/ch41/e3_sliced_search/starter/slices.py`, which cuts at every multiple of the
slice length. *Acceptance:* `tests/test_slices.py` passes: for random runs, slice lengths and
windows the sliced search equals the whole search, including windows that straddle a nominal
boundary, and every boundary is at a gap longer than the window. *Time:* 2 hours.

**Exercise 41.4 (A): A merge written from an ambiguous draft.** *Goal:* audit a recorded agent
merge written from the first draft of the requirement; find the input that shows its defect, name
what it does wrong and write the second draft. *Starter:*
`exercises/ch41/e4_audit_ambiguous_merge/starter/audit.py`, which searches with times that never
repeat. *Acceptance:* `tests/test_audit.py` passes: a valid counterexample that the corrected merge
gets right, none for the corrected merge, and the findings. Then write the review. *Time:* 2 hours.

## MiniDAQ milestone: a scanner read by several PCs, specified {.unnumbered}

::: box-milestone
**Goal.** The readout nodes are part of what a run is: a required topology, a merge whose release
rule, ties and late singles are specified and tested against the single-node oracle, and records
that name each single's node.
**Start:** tag `ch40`. **End:** tag `ch41`.
:::

1. Draft CR-0045 (schema 3.0) and CR-0046 (MDQ-L2) with every impact section filled, and ADRs 0048
   and 0049; have them approved before the code.
2. Add the topology to the configuration reader and `tools/migrate_config.py`'s conversion from
   2.x, with the refusal of 2.x and 1.x files naming `docs/migration-3.0.md`.
3. Add MDQ-L2 to the codec, the sink, the readers in C++, Python and the reconstruction tool, and
   the node check to `minidaq_listmode verify`.
4. Keep the node merge's oracle test (`NodeMerge.MergedCoincidencesEqualTheSingleNodeOracle`) and
   add the directed tests of the boundary, the ties and the late single.
5. Write `docs/migration-3.0.md` and add Exercises 41.1 to 41.4.

**Definition of done.** The oracle test, the codec's and the configuration's tests and
`tools.migrate_config` pass; a 2.x file is refused with the migration note and converted by the
tool; an MDQ-L1 file is still read; every starter of the chapter fails; the trace matrix lists the
new requirements; the gate passes. Tag `ch41`.

## Check yourself {.unnumbered}

1. Why can the coincidence search not be divided by readout node?
2. What is a watermark, and why may a merge release only times strictly earlier than it?
3. Which two decisions of the agent in the day in the life made the loss invisible, and how did the
   first lead to the second?
4. Name the items of the checklist for a requirement of a data path.
5. Why does the oracle test compare coincidences rather than singles, and with the undivided run
   rather than a sorted copy of the output?
6. What does the single-node oracle not judge?
7. How far past a window's opener does the search depend on the singles, and why does a margin of
   that length still not make a time slice's start correct?
8. Why is an MDQ-L1 file's node `0xFF` and not 0?
9. Why is the topology required instead of defaulting to one node?
10. In what order are a requirement, the acceptance tests and an agent's implementation written,
    and who may change the tests?

## Summary {.unnumbered}

- A scanner read by several PCs makes the division of its blocks part of what a run is: schema 3.0
  requires a topology, and a 2.x file is refused and converted by a tool.
- The search cannot be divided by node, because a coincidence's singles are on opposite sides of
  the ring. MiniDAQ merges the nodes' streams and keeps one sorter; a division by time needs a
  boundary rule.
- A merge releases a single only when every node has delivered a later time or ended. "Later", not
  "at or after"; late singles are counted; ties go by node.
- A requirement is hard to misread when each word that changes the result names its boundary, its
  unit and clock, its silent and late cases, its ties, its counter and its oracle.
- The single-node sorter is the oracle of every division: a property test over random divisions,
  offsets and chunks compares the coincidences with the undivided run's.
- A partition is specified by its boundary: a slice begins after a gap longer than the window plus
  the delay. An overlap margin fixes a slice's end but not its start, so it is not a correct
  division.
- MDQ-L2 names each single's node, so that a partial run can be used in part and a file checked on
  its own.
- The person writes the requirement and the acceptance tests first; the agent's tests are its
  reading, not evidence.

## Further reading {.unnumbered}

- T. Akidau et al., "The Dataflow Model", *Proceedings of the VLDB Endowment* 8(12), 2015, on
  watermarks and late data in merged streams.
- L. Lamport, *Specifying Systems*, Addison-Wesley, 2002, on stating what a system must do
  precisely enough to check it.
- K. Claessen and J. Hughes, "QuickCheck: A Lightweight Tool for Random Testing of Haskell
  Programs", ICFP 2000, the origin of property-based testing.
- ISO/IEC/IEEE 29148:2018, *Requirements engineering*, on the characteristics of a well-formed
  requirement.
- CR-0045, CR-0046, ADRs 0048 and 0049 and `docs/migration-3.0.md` in the repository.
