# Verifying code you did not write {#ch42}

::: box-why
When an agent writes a change, the engineer's job is deciding whether to believe it. An agent's loss
detection for a readout node cited SRS-MRG-008 and passed its four tests. On the scanner, runs with
two PCs faulted after 40 ms, node `west` lost: the timeout was in microseconds against a clock in
nanoseconds, and so were the tests. One measurement in the specified unit would have shown 0.2 ms
where 200 ms was asked for. This chapter teaches review as producing evidence; the risk analysis
stays with the engineer.
:::

**Before you start.** Chapters 15 (risk management), 18 (unit tests and mutation testing), 21
(review and debugging), 23 (the UDP readout), 37 (an assistant's change) and 41 (the readout nodes
and the merge). Reading: about 3 hours. Exercises: 7 hours. Milestone: 4 hours. If time is short, do
Exercises 42.1 and 42.4.

## A node that stops

A readout node is a PC, a cable and a switch port, and any can fail during a run. Its datagrams stop
without a word, and the other nodes go on. Chapter 41's merge releases a single only when every node
has delivered a later time or ended, which a stopped node never does. **So the merge holds every
later single of every node, for ever.** The run does not end, its memory grows, and a stop cannot
drain what the merge holds.

Chapter 10's stream merger releases past a slow board after a maximum skew. The node merge sets that
skew to zero on purpose: releasing past a stopped node would silently turn a stalled run into one
with a sector of the detector missing, which is worse.

So the loss must be detected. Four questions decide how, each with an easy wrong answer:

- **On which clock?** Not the data's: a stopped node sends no time to compare. Use the reading
  thread's steady clock, at the time the node's last datagram *arrived*.
- **How long?** The topology's `loss_timeout_ms`, from 20 ms to 10 s, default 200 ms (CR-0045): long
  enough that a pause at a low rate is not a loss, short enough not to hold a run for long.
- **Compared with what?** A node is lost only if another node delivered within the timeout. If every
  node is silent, the run is idle (the source paused, or the phantom was removed).
- **What after?** The lost node is ended in the merge, so it holds nothing back; whatever it sends
  later is counted and dropped, and it stays lost until the next run.

The node-loss requirement (SRS-MRG-008) says each of these:

> The node merge shall declare a node lost when nothing has arrived from it for the topology's loss
> timeout while another node has delivered within that time, stop holding the other nodes' singles
> for it and keep its last delivered time, and never declare a node lost while every node is silent.

The code follows it line for line:

```{.cpp include="minidaq/src/processing/node_merge.cpp" from="bool another_delivers = false;" to="lost.push_back(n);"}
```

One detail is half of this chapter's audit: when every node is silent, each node's silence clock
restarts (`last_arrival_[n] = now`). Otherwise, after a five-second pause, the first node to resume
would declare every other node lost at once. The requirement does not say this, so a test must: an
idle run that resumes, with no loss (Exercise 42.1).
The whole file is `minidaq/src/processing/node_merge.cpp`.

## What a run keeps

Up to some time, every coincidence was formed with every node's singles. A window opened at time *t*
holds singles up to `window_ps` later (Chapter 10), and its delayed window, for the randoms
estimate, singles from `delay_ps` later for another `window_ps`. If the lost node's last delivered
time is `t_last`, a coincidence whose opening single is at or before

`complete_until_ps = t_last − (window_ps + delay_ps)`

has all its partners, prompt or delayed, at or before `t_last`. With the default 4 ns window and 100
ns delay, the run is complete up to 104 ns before the node's last single.

The oracle test checks that claim (SRS-MRG-009). Take any division of the blocks, any offsets and
any loss time. Up to the complete-until time, the merged coincidences equal the undivided run's.
After it, none uses a lost node's single later than its last delivered time:

```{.cpp include="minidaq/tests/unit/test_readout_nodes.cpp" from="const Picoseconds t_last = src.merge().node(lost).last;" to='<< "a single of the lost node'}
```

The obvious formula, `t_last − window_ps`, holds for prompt coincidences only: a delayed partner can
be up to `window_ps + delay_ps` after the opener. Exercise 42.2 derives the bound again; Exercise
42.4's audit contains the obvious version.
The whole file is `minidaq/tests/unit/test_readout_nodes.cpp`.

## Stop, keep and fault

What should the acquisition do when the merge declares a node lost? ADR 0050 records four options:

1. **Hold, as before.** Nothing more is lost, but the run never ends, and whoever ends it by hand
   gets a fault with no record of why.
2. **Continue without the node.** The scan completes, but from the loss on a sector of the detector
   is missing. A reconstruction that does not know shows a cold sector or a falsely low uptake; one
   that knows needs a partial detector's sensitivity, which MiniDAQ does not model.
3. **Fault at once,** as for any detector fault. Every fault path skips the sink's close, so the
   other nodes' data, complete up to the loss, is neither durable nor recorded.
4. **Stop and keep.** End the run as a stop command does: triggers off, other nodes drained, the
   sink closed once with a run record marked incomplete that names the node. Then enter the fault
   state, which an operator acknowledges with `reset`.

The decision was option 4: **reuse the path that is already verified**. The stop path drains, closes
and writes a run record on every clean run of every test; a new path for this one fault would be the
product's least tested code. The service's monitor sees the loss and calls the stop path:

```{.cpp include="minidaq/src/control/acquisition_service.cpp" from="// As stop() does:" to="=}"}
```

The whole file is `minidaq/src/control/acquisition_service.cpp`.

The data is durable before the fault, and the next run waits for an operator's acknowledgement. The
loss is reported everywhere a run is judged:

- the **integrity verdict** counts the lost node as a loss and names it with `t_last_ps` and
  `complete_until_ps` (SRS-CTL-030), and so does the run record that carries the verdict;
- the **audit trail** records `node_lost`;
- the **event stream** of Chapter 43 sends a `node` event;
- the **list-mode data** gets a `node_lost` tag after the node's last coincidence, so a reader of
  the file alone knows where the node's data ends (ADR 0049);
- the **QC report** fails the run and names the node (RC-61).

What the run is used for is not MiniDAQ's decision. A scan that lost a node is repeated, or used in
part up to `complete_until_ps` by a person's explicit decision (ADR 0050). A cut made by the
software would make a clinical decision (is a 3-minute scan instead of 10 good enough?) look
technical.

One test walks the whole path, from a stopped node to the fault after the closed sink, with two
simulated nodes. A second runs on loopback, with two real UDP receivers, a clock the test controls
and a node whose sender stops:

```{.cpp include="minidaq/tests/unit/test_udp_detector.cpp" from="// Node 1 stops. Node 0 goes on" to="EXPECT_EQ(rung, 1)"}
```

The loss clock is the test's, so the timeout is exact: at 199 ms the node is not lost, at 201 ms it
is. The test never waits a real 200 ms. It does not measure the real clock either; that is the next
section's subject.
The whole file is `minidaq/tests/unit/test_udp_detector.cpp`.

## Review as evidence

The code above is corrected. The agent's first version (Exercise 42.4) had three defects, four
passing tests and a summary saying it followed the requirement: normal for any author, since the
author's tests test the author's reading. A review that produces evidence asks of each claim: what
would I see if it were false? Four methods answer that, each finding something the others miss.

### Mutants of the changed lines

Mutation testing (Chapter 18) changes one operator at a time (`<` for `<=`, `&&` for `||`, a negated
condition) and runs the tests on each mutant; a survivor is a behaviour no test pins down. Over the
lines a change touched, it asks: does the change's suite test what the change does?

`tools/mutation_test.py` takes the lines (`--lines`). For the loss check:

```text
tools/mutation_test.py minidaq/src/processing/node_merge.cpp --build build/debug \
    --target minidaq_unit_tests --lines 105-140 \
    --test 'build/debug/minidaq/tests/minidaq_unit_tests --gtest_filter=NodeMerge.*:...'
```

MiniDAQ's run on the corrected code is in `measurements/ch42/`: 19 mutants of the 36 lines, 5 killed
by a failing test, 13 by the timeout, and 1 survivor, which turns `loss_timeout_.count() <= 0` into
`< 0`. A timeout of 0 turns detection off, so the mutant loses no node and differs only in the
state it reports. It was recorded as equivalent. A survivor gets a written disposition, not a test
by reflex.

Exercise 42.3 does the same for a Python change.

### A differential test

A differential test runs two implementations of one specification on the same random inputs and
reports the first disagreement. For the loss detection the reference is short, written plainly from
the requirement alone; random traces of arrivals, ends and checks find the idle defect in a few
hundred cases. The reference must be independent: one written by the same agent, or after reading
its code, tends to share the defect.

### Fault injection

A loss detection is tested by causing a loss. The unit suite stops a node with the simulator's
`NodeStop` (the oracle test) and in the loopback test. On the scanner, faults are less tidy: a link
that drops or delays some datagrams, a switch port that flaps. Linux's `tc netem` injects those, and
network namespaces give each simulated node its own interface on one machine:

```text
ip netns add west
ip link add veth-west type veth peer name veth-west-ns
ip link set veth-west-ns netns west
ip netns exec west ip addr add 10.42.0.2/24 dev veth-west-ns
ip netns exec west ip link set veth-west-ns up
ip addr add 10.42.0.1/24 dev veth-west && ip link set veth-west up
ip netns exec west tc qdisc add dev veth-west-ns root netem loss 5% delay 2ms 1ms  # a bad link
ip netns exec west tc qdisc change dev veth-west-ns root netem loss 100%           # the node is gone
```

A qdisc shapes what leaves an interface, so the rules go on the node's side of the pair,
`veth-west-ns`; on the host's `veth-west` they would shape only what the host sends to the node.

This measures how long `loss 100%` takes to fault, whether 5% loss with jitter causes a false loss,
and whether the other node's data is complete up to `complete_until_ps`. **This book's machine has
no `sch_netem` module in its kernel**, so `tc ... netem` is refused there and the repository records
no netem measurement; the unit suite's injected stops are the evidence. A team with the module
should run the commands and keep the result under `measurements/`. Printing numbers for an
experiment never run would commit this chapter's defect.

### A measurement in the specified unit

If the tests and the code share the wrong unit, every method above misses the opening's defect. Only
measuring the quantity the requirement names, in its unit, shows it.

On a simulated clock in nanoseconds, one node delivers every millisecond, the other stops at one
second, and the time from the stopped node's last arrival to its loss is recorded. The reference
gives 200 ms for a 200 ms timeout, and 50 for 50; the agent's version gives 1 ms, the first check
after its 200 µs expired.

So every timeout, rate and limit a requirement names gets one measurement in its own unit, at its
boundary: the cheapest test there is, and the one the author is least likely to write.

## The agent's tests and the acceptance tests

The agent's tests catch regressions of its own reading and belong in the suite, but are not evidence
that the reading was right. The acceptance tests are the person's, written from the requirement
first (Chapter 41). For the loss detection:

- the timeout's boundary in nanoseconds (199 ms not lost, 201 ms lost);
- the idle run that resumes;
- the ended node that is never lost;
- the loss declared once;
- the oracle test of the complete-until time.

Each matches one clause of SRS-MRG-008 or SRS-MRG-009 and is in the trace matrix with it.

This chapter's own rule finds one gap: the node-loss requirement does not say on which side of the boundary
exactly 200 ms falls. The code declares a loss at 200 ms (`>=`), and a `NodeMerge` unit test pins
that, but it is the code's reading.

The review then has a fixed order, which Exercise 42.4 follows.

::: {.box-steps #steps-ch42 title="On the job: review an agent's change"}
1. **Run the acceptance tests.** None may fail.
2. **Hold each claim of the summary against the evidence.** "Follows the requirement, including
   the idle case" is contradicted by the idle run that resumes.
3. **Find the test the agent's suite lacked** for each defect, and add it.
4. **Return or fix the change.** A defective change in safety-relevant code goes back with the
   failing tests as its description.
:::

## The risk analysis of a partial scan

The requirements came from a risk analysis, the one part of the work the engineer did not delegate:
an agent's draft is a starting point, checked against the product. The hazard is new in 3.0
(H-18, under ISO 14971):

- **Hazard.** A scan with part of the detector missing for part of the run: a partial scan.
- **Sequence.** A readout node's PC, link or switch port fails during a run of several nodes. Its
  blocks' singles stop arriving. The merge holds the run without a word or, with a skew limit,
  releases past the node. The run's data lacks the node's blocks from the failure on, and it is
  reconstructed as if it were complete.
- **Hazardous situation.** An image with a sector of reduced or no sensitivity, read as a real
  reduction of uptake.
- **Harm.** A wrong diagnosis: a defect of perfusion or metabolism that is not there, or one hidden
  by the artefact. Severity S3, serious.

Each step of the sequence is a place where a control can act. The hazard's controls act at three:

- **Detection (RC-59)** acts on "holds the run without a word": the loss detection and the
  stop-and-keep path, verified by the test of the whole path and by the oracle test of
  SRS-MRG-009.
- **Reporting (RC-60)** acts on "reconstructed as if it were complete": the verdict, the run record, the
  audit trail, the event and the tag say the run is incomplete. They name the node and give the
  complete-until time.
- **QC (RC-61)** acts at the last step before a person: the QC report fails the run and names the node, so
  a partial scan does not pass the daily QC.

With them, the probability of harm is estimated down from P3 to P2. The **residual risk** is written
down too:

- a node that slows down without stopping, such as a congested link, delays the run by up to the
  loss timeout and is not a loss;
- a node whose clock drifts beyond its offset is a cause of wrong event times (H-02), controlled per block (Chapter 38);
- a scan that lost a node must be repeated or used in part, and a repeated scan is an extra dose
  (H-05); MiniDAQ does not cut the run itself;
- a node that reconnects during a run stays lost until the next run.

The bottom-up and top-down views check each other. The node merge's new FMEA
(`docs/regulatory/risk/fmea-merge.json`) asks how each function can fail. The functions are the
clock offset, the release, the loss detection, the handling after a loss, the node check and the
complete-until time. `tools/check_risk.py` checks that every function has a failure mode and every
reference exists. The fault tree of data loss gains an event for a lost node.

One question was settled later by a separate change.

### A worked judgment call: does the partial scan make the merge class C?

The risk file rates a partial scan's harm, a wrong diagnosis, as serious (S3). IEC 62304 classifies
an item by the harm its failure can contribute to *after the risk controls outside the software
system*, and a serious harm makes it class C. The merge, the service, the readout and the output
contribute to the partial-scan hazard, and they are class B: either that is wrong, or the reason is written where a
reviewer and a check can see it.

The first draft hid the question. It filed the hazard under the preliminary hazard for an image
read with wrong values (HZ-5), which is serious but carried by no server item. It belonged under the
non-serious one for unreported losses (HZ-1). Every check passed, and the classification no longer
followed from the risk file.

The change that settled it (CR-0050) makes each hazard name its contributing items and its severity
after the external controls. `docs.risk` fails if a hazard serious after them names an item that is
not class C. The partial scan's reasoning has three parts.

1. **Which controls count.** Those of unreported losses: a trained reader, the daily phantom QC and
   clinical correlation. The software's own controls do not: the classification assumes the
   software fails. They lower the
   probability, not the class.
2. **Why they apply to this failure.** A lost node takes whole detector blocks with it, so the
   missing sensitivity is a band that follows the detector's geometry, which no physiology makes. A
   node that stays down fails the next morning's QC. The same reasoning keeps unreported losses
   (H-01) non-serious.
3. **What would force class C.** Any of three facts would:
   - a use for quantitative decisions, where a lowered band changes a number without a visible
     pattern;
   - a reader study showing readers take the band for a defect;
   - a workflow without the daily QC or the trained reader.

   Each is a fact about the clinical use, not
   the code, and would make every item in the server's process class C.

The independent review of the release candidate pressed on two points, both right. The intended use
named the evaluation of cognitive impairment, often read quantitatively (an amyloid ratio or a
Centiloid value against a cut-off). And a node that drops out for seconds and recovers passes the
morning's QC. A pattern means nothing to a number computed from the image.

So a second change (CR-0051) narrowed the intended use: quantitative decisions taken from a number
on the image are outside it. Narrowing a claim to keep a class is legitimate only when written where
users and the regulator read it: the intended use and the instructions for use.

The review after the release pressed on the argument's form, and was right too (CR-0055). The
standard asks two questions in order:

1. With the controls outside the software counted, is the risk of the hazardous situation
   acceptable? If so, the hazard does not raise the class.
2. If not, the class follows the severity of the possible harm, and a serious harm gives class C.

External controls lower a probability in the first question; nothing in the second lets them lower a
severity. Yet H-18's entry recorded a lower severity after them: S2, the harm when the reader or the
QC catches the band. The wrong diagnosis stays possible when they miss it, and the file gives that
no probability.

In the standard's form, the claim needs evidence MiniDAQ lacks: how often readers miss a faint band.
A notified body would probably answer class C, or ask for that evidence or for the merge to be
segregated. MiniDAQ keeps class B as a teaching choice, and its risk file says which question its
argument answers. It is defensible because the reasons are written down, a check fails when the
numbers contradict them, and the conditions that would reverse it are named.

::: box-mistakes
- **A loss clock on the data's times.** A node that stopped sends no time.
- **Filing a hazard where the check passes** instead of where it belongs.
:::

::: box-regulated
- **Requirements.** SRS-MRG-008 to SRS-MRG-010, SRS-CTL-045, SRS-RDO-016 and SRS-ANA-009 added;
  SRS-CTL-030 and SRS-CTL-035 changed (CR-0047, SRS version 44).
- **Risk.** H-18 with RC-59 to RC-61, a new cause of H-01 (a loss timeout shorter than a healthy
  node's normal silence ends the run incomplete), the merge's FMEA and the fault tree's new event,
  reviewed like the rest of the risk file.
- **Architecture.** ADR 0050 records the four options and the decision to stop and keep.
- **Verification.** Each control's effectiveness is a named test; the oracle test verifies
  SRS-MRG-009. A netem measurement, where it can be made, is a record under `measurements/`.
- **Review records.** The mutation report of the changed lines is kept with the change
  (`measurements/ch42/`), with each survivor's disposition.
- **Records of this chapter.** `docs/regulatory/changes/CR-0047-loss-of-a-readout-node.md`,
  `docs/adr/0050-stop-and-keep-when-a-readout-node-is-lost.md`,
  `docs/regulatory/risk/hazards.json` (H-18), `docs/regulatory/risk/fmea-merge.json`.
:::

::: box-askteam
1. When we review a change someone else wrote, what evidence do we produce, beyond reading it?
2. Which of our timeouts and limits has been measured, in its own unit, at its boundary?
3. Do we run mutation testing on the lines a change touches, and what do we do with a survivor?
4. Which faults can we inject on our test machines, and which not? Is that written down?
5. When part of our acquisition fails, do we hold, continue, fault or stop and keep?
6. Who writes our risk analyses, and who checks an agent's draft of one against the product?
:::

## Exercises {.unnumbered}

**Exercise 42.1 (E): A loss detector with an idle rule.** *Goal:* write the loss detection of
SRS-MRG-008 on its own, on the steady clock in nanoseconds. A node is lost after the timeout while another node
delivers, never while every node is silent, and the silence counts from the end of an idle
period. *Time:* 1 hour. Files:
`exercises/ch42/e1_loss_detector/`.

**Exercise 42.2 (M): What a partial run keeps.** *Goal:* judge a run of several nodes from its
status as MiniDAQ's integrity verdict does, and cut its coincidences at the complete-until time.
*Time:* 2 hours. Files:
`exercises/ch42/e2_partial_verdict/`.

**Exercise 42.3 (M): Mutants of the changed lines.** *Goal:* mutate only the lines a change touched,
run a suite on each mutant, and report the survivors. *Time:* 2 hours. Files: `exercises/ch42/e3_changed_line_mutants/`.

**Exercise 42.4 (A): A loss detection that passes its own tests.** *Goal:* audit a recorded agent
change with three defects, finding each with a different method: a measurement, a probe of one rule
and a differential test against a reference. *Time:* 2 hours. Files: `exercises/ch42/e4_audit_node_loss/`.

## MiniDAQ milestone: a lost node ends the run with what is complete {.unnumbered}

::: box-milestone
**Goal.** A readout node that stops during a run is detected on the steady clock. The run is
stopped and kept with a verdict that names the node and the complete-until time, and the service
then faults. The risk analysis of a partial scan is in the risk file.
**Start:** tag `ch41`. **End:** tag `ch42`.
:::

1. Write the partial scan's analysis with its sequence, controls and residual risk, the merge's FMEA and the
   fault tree's new event; draft CR-0047 and ADR 0050 and have them approved before the code.
2. Add the loss detection to the node merge, the UDP source of several nodes, and the stop-and-keep
   path to the service, with the verdict, the audit entry, the event and the list-mode tag.
3. Add the tests: the boundary on an injected clock, the idle rule, the oracle test of the
   complete-until time, the whole path with two simulated nodes and the loopback test.
4. Run the mutation test of the changed lines and keep the report with each survivor's disposition
   in `measurements/ch42/`.
5. Make the QC report fail a run that lost a node, and add Exercises 42.1 to 42.4.

**Definition of done.** `NodeMerge.*`, `MergedNodesDetector.*`, the service's node-loss tests, the
integrity verdict's and the QC report's tests pass; `docs.risk` passes with H-18, the FMEA and the
fault tree; every starter of the chapter fails; the gate passes. Tag `ch42`.

## Summary {.unnumbered}

- A stopped node holds the merge for ever. Detect the loss on the steady clock: silent for the
  timeout while another node delivers, never while all are silent, silence clocks restarted while
  idle.
- A run that lost a node is complete up to `t_last − (window + delay)`; the service stops and keeps
  it, with a verdict naming the node, then faults. Partial use is a person's decision.
- Review produces evidence: changed-line mutants, a differential test against an independent
  reference, injected faults, and a measurement in the specified unit. Say what could not be
  measured.
- The agent's tests test its reading; the acceptance tests and the risk analysis are the engineer's.
  Redundant readout, reconnecting a node, reconstructing a partial scan (Part VI) and model checking
  are left out.

## Further reading {.unnumbered}

- ISO 14971:2019, *Medical devices: Application of risk management to medical devices*, and
  ISO/TR 24971:2020 on its application.
- Y. Jia and M. Harman, "An Analysis and Survey of the Development of Mutation Testing", *IEEE
  Transactions on Software Engineering* 37(5), 2011.
- W. M. McKeeman, "Differential Testing for Software", *Digital Technical Journal* 10(1), 1998.
- The Linux `tc-netem(8)` and `ip-netns(8)` manual pages.
