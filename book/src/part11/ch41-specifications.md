# Specifications an agent cannot misread {#ch41}

::: box-why
Where a specification says nothing, an agent implements what seems most likely. A person usually
asks; an agent fills the gap, writes tests that agree with its guess, and reports that every test
passes. The cure is not a longer specification but one in which every word that changes the result
has one meaning, with an acceptance test the person writes and a wrong implementation fails. This
chapter teaches it on the first piece of a scanner read out by several PCs.
:::

**A day in the life.** A larger scanner needs more than one acquisition PC. An engineer writes the
merge's first requirement in a sentence, and an agent implements it in an afternoon; its tests pass.
A week later, at 5 million singles per second, two nodes show a sensitivity a few parts per million
lower than one, and the run record shows no loss. It takes a day to find: "reached its time" had
been read as "at or after", and a later single at the same picosecond was dropped as a repeat,
without a count. The sentence was the defect.

**Before you start.** Chapters 6 (architecture decisions), 10 (the sorter), 12 (the list-mode
format), 14 (testable requirements), 18 (property-based tests) and 37 (an assistant in the
repository); Python as in Part VII. Reading: about 3 hours. Exercises: 7 hours. Milestone: 3 hours.
If time is short, do Exercises 41.2 and 41.4.

## The scanner as several readout nodes

MiniDAQ's scanner has 72 detector blocks. Until release 2.2 one acquisition PC read them all through
one network interface, one reader and one pipeline (Chapters 9 to 11). A larger scanner, or a higher
rate, needs more PCs. Each is a **readout node**: it reads some blocks, decodes their singles, and
sends them on as one time-ordered stream stamped with its own clock. Three things follow, each part
of release 3.0:

- **Which PC reads which blocks is part of what a run is.** Two nodes reading half the blocks each
  is a different run from one node reading everything. So schema 3.0 of the acquisition
  configuration requires a `topology`, and a 2.x file without one is refused, not read with an
  assumed division. Records: CR-0045, ADR 0048.
- **Each node has its own clock.** The clocks are distributed (Chapter 38), but each node's time
  stamps carry its own path's offset, so the topology gives each node a `clock_offset_ps`, measured
  and bounded to 1 µs either way.
- **A coincidence can have its two singles in two nodes.** The rest of the chapter turns on this.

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

A file for one PC says so: one node, `node-0`, with `"blocks": [[0, 71]]`. Nothing is implied by a
missing key. The loss timeout is Chapter 42's subject.

## Where to divide the work

To divide a computation among workers, cut where its dependencies are not. Of two obvious divisions,
only one survives the physics.

**By node.** Each node could search its own singles and send coincidences. That would lose most of
them: an annihilation's two photons leave in opposite directions (Chapter 8), so for most lines of
response the two singles are on opposite sides of the ring. A search per node would find only lines
within one half: the edge of the field of view, and scatter.

**By time.** Each worker could search all blocks' singles in a slice of the run's time. A
coincidence's singles lie within one window of each other, so the only dependency left is at the
boundaries: a window that opens near the end of one slice holds singles from the next.

MiniDAQ does neither, for now. It **merges** the nodes' streams into one time-ordered stream for the
sorter it already had. The merge is cheap next to the search (a heap of eight heads), the sorter is
the product's most tested code, and the division by node happens where it costs nothing, in reading
the blocks. A faster search would next need the division by time (Exercise 41.3).

Both choices are correct only under a condition the division does not show. The merge must never
release a single that another node can still precede; the time slices must have boundaries no window
can cross. Each condition is a requirement, and exactly the kind an implementer fills in by
guessing.

## The merge, specified twice

The node merge subtracts each node's clock offset and releases singles in time order. It cannot
release a single just because it is the earliest it holds: a silent node may still send something
earlier. It may release a single at time *t* only when every node has shown it will send nothing
earlier than *t*, with a single or a **time marker**, a word carrying only a time (MDQ-P1's time
marker, Chapter 24). The smallest of the nodes' promised times is the **watermark**: everything
earlier can be released.

The first draft of the requirement, the one in the day in the life, was:

> The node merge shall merge the nodes' streams into one stream in time order, releasing a single
> once every node has reached its time.

It reads well and leaves four questions open, each with two reasonable answers, of which an
implementer who does not ask picks one:

| The words | The question they leave | The answer an agent filled in | What the merge must do |
|---|---|---|---|
| "reached its time" | May a node that has reached *t* still send another single at *t*? | No: release at the watermark itself (`<=`) | Yes: release only times strictly earlier than the watermark |
| (nothing) | What happens to a single earlier than one already released? | It must be a repeat: skip it | Count it and drop it, as a loss |
| "in time order" | In what order are equal times from different nodes released? | Whatever order the heap gives | By time, then by node: the same input gives the same stream |
| "its time" | The node's clock, or the true time? | The node's clock | The true time: subtract the node's offset first |

The first two answers together are the day in the life's defect. The first (`<=`) is a plausible
reading of "reached". The draft is silent on late singles, so the agent derived the second from the
first: if a single at *t* is released only once every node has passed *t*, a later single at *t* can
only be a duplicate. One wrong reading made a second wrong decision look safe, and the second hid
the first: a lost single was skipped as a repeat, and no counter moved.

Equal time stamps are not rare: at 5 million singles per second a node's mean gap is 200,000 ps, so
two singles share a picosecond about 25 times a second. MiniDAQ had defects of exactly this kind
before (MDQ-PR-017 and MDQ-PR-027), so the second draft, which the SRS holds (SRS-MRG-006), is
explicit about them:

> The node merge shall subtract each node's configured clock offset and merge the nodes' streams
> into one stream in the pipeline's time order, releasing a single only when every node has
> delivered a later time or ended.

Each phrase answers one question of the table, and each can be tested:

- "a later time", not "its time";
- "delivered", which a marker does, not "reached", which could mean anything;
- "or ended", so a finished node does not hold the run back for ever;
- "the pipeline's time order", which Chapter 10 defined, ties included.

Records: SRS-MRG-004 (the late single), SRS-MRG-005 (the order of ties).

The code follows the sentence. A node's push corrects its clock and counts what it delivers:

```{.cpp include="minidaq/src/processing/node_merge.cpp" snippet="push"}
```

The merger underneath releases only what is strictly earlier than the limit, here every node's
watermark:

```{.cpp include="minidaq/src/processing/stream_merger.cpp" snippet="release"}
```

The test the agent lacked takes four lines: two nodes, a single at 100 ps from each, the first
node's marker at 100 ps, and nothing released until the second node says something later. Exercise
41.2 builds the merge with that test among its acceptance tests; Exercise 41.4 audits the agent's
version.

## What makes a requirement hard to misread

The second draft came from listing, for each word that changes the result, the inputs on which two
readings differ, then stating the answer for those inputs. The list is the same for most data-path
requirements, so keep it as a checklist:

- **The boundary.** Every comparison has a strict and an inclusive reading; write which ("earlier
  than", "at or before"), as every MiniDAQ window, timeout and limit does.
- **The unit and the clock.** Name the unit at the number ("200" is milliseconds or microseconds)
  and the clock at the time (the node's, the true time or the reader's steady clock). Chapter 42's
  audit is a timeout in the wrong unit.
- **The empty and the silent.** No input, one input silent while others deliver, every input silent:
  cases a quick test never builds.
- **The late, the duplicate and the out of order.** The answer is almost always "count it": a silent
  drop turns a defect into a data loss nobody sees (hazard H-01).
- **Ties.** Say what decides between equal inputs, so the output depends on the input, not on
  timing.
- **The quantity that shows it.** Each loss has a counter the requirement names: "shall not lose"
  cannot be tested; "shall count every single it drops in `late`" can.
- **The oracle.** Name the simpler thing whose output the component's must equal, or else the
  property its output has.

The checklist barely lengthens a requirement (SRS-MRG-006 has 37 words), but makes each word carry a
decision, and gives the acceptance tests their list: one test per item, at the boundary.

Before an agent writes code, ask it which of these questions the specification leaves open; it
usually finds some. Do not ask it to answer them: each answer is a product decision for the
requirement's owner.

## The oracle as the acceptance test

A property test (Chapter 18) checks a statement over many generated inputs, and the statement is its
hardest part. For the merge there is an unusually good one: MiniDAQ already had a trusted way to
process the same singles, as one stream through Chapter 10's sorter. That is the oracle
(SRS-MRG-007):

> For any division of the blocks among nodes and any clock offsets within the bound, the
> coincidences of the merged run shall equal, coincidence for coincidence, those of the same
> singles sorted as one stream.

The test generates a run, divides its blocks among one to eight nodes at random (contiguous ranges
or any assignment), gives each node a random clock offset within the bound, and cuts each stream
into random chunks with random markers. Then it merges them and compares the coincidences with the
undivided run's:

```{.cpp include="minidaq/tests/unit/test_readout_nodes.cpp" snippet="oracle"}
```

Four decisions make a wrong merge fail it:

- **It compares coincidences, not singles.** Two merges can release equal times in a different
  order, which changes which single opens a window and so which pairs form; the coincidences are
  what the product delivers.
- **It compares with the undivided run, not a sorted copy of the merged output,** which would pass a
  merge that reorders nothing and drops a single.
- **Its inputs are drawn where the defects are.** Rates from 5 to 44 million singles per second, so
  times tie; offsets up to the bound, so corrected times interleave; chunks cut anywhere, so a tie
  can fall across two pushes.
- **It requires that nothing was counted late or out of order,** or a merge that drops and counts
  would pass.

The oracle judges the merge's logic, not its timing: a merge that is too slow, or holds memory
without bound when a node falls silent, passes it. Chapter 42 measures the silent node.

## The boundary as a requirement

MiniDAQ's acquisition does not divide by time, but a reconstruction tool or a faster search would.
That shows the other half of the skill: a requirement stating where a partition's boundary may lie.

The search opens a window at a single no earlier window holds, and the window holds every single up
to `window_ps` later (Chapter 10). A slice that ends while a window is open cuts it in two: one
slice sees a window missing its last singles, and the next opens a window at a single that belonged
to the previous one. With the delayed window for randoms, the dependency reaches `window_ps +
delay_ps` past the opener: 104 ns with MiniDAQ's defaults, the quantity whose neglect was
MDQ-PR-007, a sorter that held its last 104 ns of singles.

There are two obvious ways to state the division, and only one is correct:

- **Overlap.** Each slice reads a margin of the next slice's singles, at least the window plus the
  delay, and reports only coincidences whose opener lies in its own slice. This repairs a slice's
  end, not its start: the next slice starts fresh at its first single, which may belong to the
  previous slice's open window, keeps the window it opens there, and later windows can shift until
  the next gap. A backward margin does not help either: which single opens a window at the boundary
  depends on every window back to the last gap longer than the window, so no fixed margin suffices
  on a dense run.
- **Boundaries at gaps.** A slice begins at the first single after the nominal boundary that follows
  a gap longer than the window (and the delay, if there is a delayed window). No window can cross
  such a gap, so the slices' searches are independent; the requirement names the gap.

Exercise 41.3 takes the second. It can be checked without the search's internals: the slices'
coincidences together must equal the whole run's, the merge's oracle again. A test that cuts at
nominal boundaries passes on most runs, because most boundaries fall in a gap, so the acceptance
test places windows across boundaries on purpose.

A partition is specified by its boundary: where the work may be cut, and why nothing crosses the
cut.

## The format names the node

The sorter needs only the merged stream, but the run's readers need each single's node. A run that
lost a node (Chapter 42) is incomplete after a time, and only in that node's blocks; a reader that
cannot tell which coincidences involved those blocks cannot use the run in part, and a verifier
cannot check the merge's assignment.

So the list-mode format changed (CR-0046, ADR 0049). An MDQ-L2 record is 20 bytes: the 16 bytes of
Chapter 12's MDQ-L1 record, then `node_a` and `node_b`, the readout nodes of its two singles, and a
reserved 16-bit word; the major version is 2. Each single's node is the node that reads its crystal
in the run's topology (SRS-LMF-010). The metadata states the topology, so `minidaq_listmode verify`
can check a file on its own: it reads the topology as untrusted input and counts every record whose
nodes do not read its crystals (SRS-LMF-011).

A format change is Chapter 43's kind of interface decision, but two of its choices belong here:

- **The record size follows the major version, and nothing else.** A reader takes 16 bytes for major
  version 1 and 20 for version 2, and refuses a file whose stated size is not its version's
  (SRS-LMF-003, SRS-LMF-009). Trusting the header alone would read a damaged header's records at the
  wrong stride, as garbage that looks like data.
- **An old file's nodes are unknown, not zero.** MDQ-L1 records are read with both nodes `0xFF`;
  node 0 would be a guess that looks like a fact, and put every single of an old run in the first
  node.

## The configuration refuses what it cannot be sure of

The topology is required, and a 2.x file is refused. ADR 0048 records the option not taken: an
optional topology, defaulting to one node that reads every block. It would have read every old file
as before, and also a new file whose author forgot the topology as a one-PC run, without a word, on
a scanner with two PCs: Chapter 42's partial scan, caused by a default.

The refusal names the migration note, and the tool converts the file and says what it changed:

```text
tools/migrate_config.py old.json -o new.json
tools/migrate_config.py new.json --check
```

A 2.x file for one PC becomes one node reading every block; a 2.2 file with `source.nodes` becomes
that many named nodes, with the blocks and offsets 2.2 gave them. Every other key keeps its name,
place and meaning, so a converted file gives the same run. `docs/migration-3.0.md` lists every
change and its reason.

The topology's own check is a small specification exercise (Exercise 41.1): every block read by
exactly one node, names of the allowed form, matched whole (coding standard rule 3.6), and unique,
each problem reported at its JSON Pointer. The rule easiest to leave out is the one the reader most
needs: every block is read by some node. A check of what is listed cannot see what is missing.

## Giving the specification to an agent

With the requirement and acceptance tests in place, an agent can implement, and its result can be
judged without trusting its account. The order of the work is the point:

1. **The person writes the requirement and the acceptance tests first,** and commits them, failing.
   For the merge: the oracle property test and the checklist's directed tests (the boundary, a
   silent node, a late single, ties).
2. **The task names the files the agent may change** and the tests it must not change: a test the
   agent may edit is one it may weaken (Chapter 37).
3. **The agent is asked first for the questions the specification leaves open.** Each answer from
   the person changes the requirement and adds a test, before any code.
4. **The agent implements, and adds its own tests,** welcome but not evidence: they encode its
   reading.
5. **The review starts with the tests' diff,** then the acceptance tests' result, then the code. A
   change that touches a test it was told not to touch goes back unread.

Exercise 41.4's recorded session gives the first draft to an agent without steps 1 and 3; its code
and tests agree, and both disagree with what the product needed. The audit generates inputs where
the specification was silent (equal times, a late single), and compares the agent's merge and one
written from the second draft with the oracle.

This Part's recorded sessions were written for the book to show a pattern clearly, not logged from a
particular agent or model; Chapter 45 shows how the workflow records real sessions.

::: box-mistakes
- **Random inputs that never repeat.** Times from a continuous distribution never tie, and a merge's
  defects are at ties.
- **Letting the agent change the acceptance tests.**
:::

## What this leaves out

This chapter leaves out clock offset drift during a run (Chapter 38), retransmission (MiniDAQ counts
a lost datagram, Chapter 23), load balancing among nodes, dividing the reconstruction (Part XII),
and formal languages such as TLA+, which a team with a larger protocol should know.

::: box-regulated
- **Requirements.** SRS-MRG-006 and SRS-MRG-007 (CR-0037, release 2.2), SRS-CFG-018 (CR-0045),
  SRS-LMF-003, SRS-LMF-004 and SRS-LMF-008 to SRS-LMF-011 (CR-0046), each with its boundary, its
  counter or its oracle.
- **Risk.** A merge that drops singles is a cause of H-01, data loss; a topology read with a default
  is a cause of H-04, a configuration that silently changes the run. The required topology and the
  refusal of 2.x files are the controls (CR-0045).
- **Interfaces.** Schema 3.0 and MDQ-L2 are interface changes, each with an approved change request
  before the code and an ADR (0048, 0049), each refusing the old form with a message that names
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
3. Which of our components drop inputs, which counter shows each drop, and do our tests generate
   equal values, silent inputs and late inputs?
5. When an agent implements one of our requirements, who writes the acceptance tests, and may the
   agent change them?
6. Where we divide work among threads, processes or machines, where is the boundary rule written?
:::

## Exercises {.unnumbered}

**Exercise 41.1 (E): A topology check with every rule.** *Goal:* check a schema 3.0 topology so that
every block is read by exactly one node, every name is of the allowed form and unique, and each
problem is reported at its JSON Pointer. *Time:* 1 hour. The starter, the acceptance tests and the
hints are in `exercises/ch41/e1_topology_check/`.

**Exercise 41.2 (M): A watermark merge against the oracle.** *Goal:* merge several nodes' streams,
releasing a single only when every node has delivered a later time or ended, ties by node, late
singles counted. *Time:* 2 hours. The starter, the acceptance tests and the hints are in
`exercises/ch41/e2_watermark_merge/`.

**Exercise 41.3 (M): Slices that no window crosses.** *Goal:* specify where a slice of a run may
begin so that the slices' coincidences together equal the whole run's, and implement it. *Time:* 2
hours. The starter, the acceptance tests and the hints are in `exercises/ch41/e3_sliced_search/`.

**Exercise 41.4 (A): A merge written from an ambiguous draft.** *Goal:* audit a recorded agent merge
written from the first draft of the requirement; find the input that shows its defect, name what it
does wrong and write the second draft. *Time:* 2 hours. The starter, the acceptance tests and the
hints are in `exercises/ch41/e4_audit_ambiguous_merge/`.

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

## Summary {.unnumbered}

- Schema 3.0 makes the topology part of the run; a 2.x file is refused and converted by a tool.
  MDQ-L2 names each single's node, so a partial run can be used in part.
- MiniDAQ merges the nodes' streams into one sorter, releasing a single only when every node has
  delivered a later time or ended, counting late singles and ordering ties by node.
- Each word that changes the result names its boundary, unit and clock, silent and late cases, ties,
  counter and oracle; the single-node sorter is the oracle of every division.
- A partition is specified by its boundary: a slice begins after a gap longer than the window plus
  the delay; an overlap margin fixes a slice's end, not its start.
- The person writes the requirement and acceptance tests first; the agent's tests are its reading,
  not evidence.

## Further reading {.unnumbered}

- T. Akidau et al., "The Dataflow Model", *Proceedings of the VLDB Endowment* 8(12), 2015, on
  watermarks and late data in merged streams.
- L. Lamport, *Specifying Systems*, Addison-Wesley, 2002, on stating what a system must do
  precisely enough to check it.
- K. Claessen and J. Hughes, "QuickCheck: A Lightweight Tool for Random Testing of Haskell
  Programs", ICFP 2000, the origin of property-based testing.
- ISO/IEC/IEEE 29148:2018, *Requirements engineering*, on the characteristics of a well-formed
  requirement.
