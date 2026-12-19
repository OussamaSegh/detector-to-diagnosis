# Verifying code you did not write {#ch42}

::: box-why
When an agent writes a change, the engineer's job moves from writing the code to deciding whether
to believe it. The agent's summary is a claim, and its tests show how it read the task, not whether
it read it right. Reading the diff is not enough: a defect that matches your own expectation reads
as correct. This chapter teaches review as producing evidence, on safety-relevant code: what
happens when a readout node fails during a run. The risk analysis stays with the engineer.
:::

**A day in the life.** An agent implements a readout node's loss detection. Its summary says the
change follows SRS-MRG-008, idle case included, and its four tests pass. A reviewer approves. On the
scanner, the first run with two PCs faults after 40 ms: node `west` lost. So does the second. The
timeout had been written in microseconds against a clock in nanoseconds, so any 200 µs pause was a
loss. The agent's tests used microseconds too. One measurement in the specified unit would have
shown 0.2 ms where 200 ms was asked for.

**Before you start.** Chapter 41 (the readout nodes and the merge), Chapter 15 (risk management),
Chapter 18 (unit tests and mutation testing), Chapter 21 (code review and debugging), Chapter 23
(networking and the UDP readout) and Chapter 37 (an assistant's change). Reading: about 3 hours.
Exercises: 7 hours. Milestone: 4 hours. If time is short, do Exercises 42.1 and 42.4.

## A node that stops

A readout node is a PC, a cable and a switch port, and any of them can fail during a run. The
node's datagrams stop arriving. Nothing announces it, and the other nodes go on. Chapter 41's merge
releases a single only when every node has delivered a later time or ended. A stopped node has not
ended and will never deliver a later time. **So the merge holds every later single of every node,
for ever.** The run does not end, its memory grows, and when an operator finally stops it, the stop
cannot drain what the merge holds.

Chapter 10's stream merger has an escape for a slow board: past a maximum skew, it releases past
the board and counts the board's late singles. The node merge sets that skew to zero on purpose.
Releasing past a stopped node would silently turn a stalled run into one with a sector of the
detector missing, which is worse.

So the loss must be detected. Four questions decide how, and each has an easy wrong answer:

- **On which clock?** Not the data's: a stopped node sends no time to compare. Use the reading
  thread's steady clock, at the time the node's last datagram *arrived*.
- **How long?** The topology's `loss_timeout_ms`, from 20 ms to 10 s, default 200 ms (CR-0045).
  Long enough that a pause at a low rate is not a loss; short enough not to hold a run for long.
- **Compared with what?** A node is lost only if another node delivered within the timeout. If
  every node is silent, the run is idle (the source paused, or the phantom was removed), and a loss
  would be wrong.
- **What after?** The lost node is ended in the merge, so it holds nothing back. Whatever it sends
  later is counted and dropped, and it stays lost until the next run.

The requirement (SRS-MRG-008) says each of these:

> The node merge shall declare a node lost when nothing has arrived from it for the topology's loss
> timeout while another node has delivered within that time, stop holding the other nodes' singles
> for it and keep its last delivered time, and never declare a node lost while every node is silent.

The code follows it line for line:

```{.cpp include="minidaq/src/processing/node_merge.cpp" snippet="check"}
```

One detail is easy to miss, and it is half of this chapter's audit. When every node is silent, each
node's silence clock restarts (`last_arrival_[n] = now`). Without that, an idle period counts
towards the next loss. After a five-second pause, the first node to resume would find every other
node "silent for five seconds while another delivers", and declare them all lost at once. The
requirement's "never while every node is silent" does not say this, so a test must: an idle run
that resumes, and no loss when it does. Exercise 42.1 has that test among its acceptance tests.

## What a run keeps

Detecting the loss is the first half. The second is deciding what the run is worth afterwards.

Up to some time, every coincidence was formed with every node's singles; after it, coincidences
involving the lost node's blocks are missing. The boundary comes from Chapter 10's search. A window
opened at time *t* holds singles up to `window_ps` later. Its delayed window, for the randoms
estimate, holds singles from `delay_ps` later for another `window_ps`. If the lost node's last
delivered time is `t_last`, every single of its blocks up to `t_last` is in the merge. So a
coincidence whose opening single is at or before

`complete_until_ps = t_last − (window_ps + delay_ps)`

has all its partners, prompt or delayed, at or before `t_last`. With the default 4 ns window and
100 ns delay, the run is complete up to 104 ns before the node's last single.

That formula is a claim, checked like Chapter 41's merge against the single-node oracle
(SRS-MRG-009). For any division of the blocks, any offsets and a node lost at any time, the merged
coincidences up to the complete-until time equal the undivided run's. After it, no coincidence uses
a single of the lost node's blocks later than its last delivered time:

```{.cpp include="minidaq/tests/unit/test_readout_nodes.cpp" snippet="loss-oracle"}
```

The obvious formula is `t_last − window_ps` ("a partner is at most one window later"). It holds
for prompt coincidences only. A delayed partner can be up to `window_ps + delay_ps` after the
opener, so with the obvious bound, some coincidences kept as complete would lack a partner from the
lost node. The property test checks that the requirement's bound is right, rather than re-reading
the same derivation. Exercise 42.2 derives the bound again; Exercise 42.4's audit contains the
obvious version.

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

The decision was option 4, for a reason worth keeping: **reuse the path that is already verified**.
The stop path drains, closes and writes a run record on every clean run of every test. A new path
for this one fault would be the product's least tested code, run only when something has already
gone wrong. The service's monitor sees the loss and calls the stop path:

```{.cpp include="minidaq/src/control/acquisition_service.cpp" snippet="node-loss"}
```

The fault comes after the sink closes, so the data is durable before anyone can react, and the
next run cannot start until an operator acknowledges it. The loss is then reported everywhere a run
is judged:

- the **integrity verdict** counts the lost node as a loss and names it with `t_last_ps` and
  `complete_until_ps` (SRS-CTL-030), and so does the run record that carries the verdict;
- the **audit trail** records `node_lost`;
- the **event stream** of Chapter 43 sends a `node` event;
- the **list-mode data** gets a `node_lost` tag after the node's last coincidence, so a reader of
  the file alone knows where the node's data ends (ADR 0049);
- the **QC report** fails the run and names the node (RC-61).

What the run is used for is not MiniDAQ's decision. ADR 0050 says release 3.0 does not cut a run at
the complete-until time itself. A scan that lost a node is repeated, or used in part up to
`complete_until_ps` by a person's explicit decision, verdict in hand. A cut made by the software
would make a clinical decision (is a 3-minute scan instead of 10 good enough?) look technical.

One test walks the whole path, from a stopped node to the fault after the closed sink, with two
simulated nodes. A second runs on loopback, with two real UDP receivers, a clock the test controls
and a node whose sender stops:

```{.cpp include="minidaq/tests/unit/test_udp_detector.cpp" snippet="udp-node-loss-test"}
```

The loss clock is the test's. That makes the timeout exact (199 ms of the clock: not lost; 201 ms:
lost), and the test fast and deterministic, since it never waits a real 200 ms. The price is that it
does not measure the real clock, which is the next section's subject.

## Review as evidence

The code above is corrected. The agent's first version (Exercise 42.4) had three defects, four
passing tests and a summary saying it followed the requirement. That is normal, for an agent's code
and a colleague's: the author's tests test the author's reading.

A review that produces evidence asks of each claim: what would I see if it were false? Four methods
answer that for this change, and each finds something the others miss.

### Mutants of the changed lines

Mutation testing (Chapter 18) changes one operator at a time (`<` for `<=`, `&&` for `||`, a negated
condition) and runs the tests on each mutant. A mutant the tests do not kill is a behaviour no test
pins down. Over a whole product it is slow and its report long. Over the lines a change touched, it
answers one question: does the change's suite test what the change does?

`tools/mutation_test.py` takes the lines (`--lines`). For the loss check:

```text
tools/mutation_test.py minidaq/src/processing/node_merge.cpp --build build/debug \
    --target minidaq_unit_tests --lines 105-140 \
    --test 'build/debug/minidaq/tests/minidaq_unit_tests --gtest_filter=NodeMerge.*:...'
```

MiniDAQ's run on the corrected code is in `measurements/ch42/`: 19 mutants of the 36 lines, 5
killed by a failing test, 13 by the timeout (the tests wait for a loss the mutant never gives), and
1 survivor. It changes `loss_timeout_.count() <= 0` to `< 0`. With a timeout of 0, which turns
detection off, the mutant enters the check, sets every node silent and loses none: it differs only
in the state it reports. So it was recorded as equivalent for the loss rule, not "fixed" with a test
of a state nobody relies on. A survivor gets a written disposition, not a test by reflex.

Exercise 42.3 does the same for a Python change. A weak suite, like the agent's, leaves the
timeout's boundary and the idle rule alive; a strong one kills every mutant. A survivor is a
question: either it is equivalent (no input tells it apart), or a test is missing.

### A differential test

A differential test runs two implementations of one specification on the same random inputs and
reports the first input where they disagree. It needs no oracle of the right answer, only a second
implementation, and it finds disagreements nobody thought to probe. For the loss detection, the
reference is short: written from the requirement alone, without looking at the agent's code, as
plainly as possible, with no concern for speed. Random traces of arrivals, ends and checks find the
idle defect in a few hundred cases without being told where to look.

The reference must be independent. One written by the same agent, or by a person after reading the
agent's code, tends to share the defect, and the test then proves only that two copies agree.

### Fault injection

A loss detection is tested by causing a loss. The unit suite stops a node in two ways: the
simulator's `NodeStop`, which stops one node's singles at a chosen time (the oracle test above),
and the loopback test, whose second sender simply stops.

On the scanner, faults are less tidy: a link that drops some datagrams, one that delays them, a
switch port that flaps. Linux's network emulator, `tc netem`, injects those on an interface, and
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
`veth-west-ns`, where its datagrams leave. On the host's `veth-west` they would shape only what the
host sends to the node, and the node's data would keep arriving.

This makes measurable how long `loss 100%` takes to fault, whether 5% loss with jitter causes a
false loss, and whether the other node's data is complete up to `complete_until_ps`. But **the
machine on which this book's records were made has network namespaces and veth pairs,
but its kernel has no `sch_netem` module**. So `tc ... netem` is refused there, and the repository
records no netem measurement. The unit suite's injected stops are the evidence for the loss path. A
team with the module should run the commands above and keep the result under `measurements/`. A
chapter that printed numbers for an experiment never run would commit the very defect it is about.

### A measurement in the specified unit

If the tests and the code share the wrong unit, every method above misses the day in the life's
defect. Tests in microseconds kill the mutants, and a reference that also takes "the timeout"
without a unit agrees. Only one thing shows it: measuring the quantity the requirement names, in the
unit it names.

On a simulated clock in nanoseconds, as the specification says, one node delivers every
millisecond, the other stops at one second, and a check runs every millisecond. Record the time from
the stopped node's last arrival to its loss. The reference gives 200 ms for a 200 ms timeout, and 50
for 50. The agent's version gives 1 ms, the first check after its 200 µs expired.

So every timeout, rate and limit a requirement names gets one measurement in its own unit, at its
boundary, before the change is accepted. It is the cheapest test there is, and the one the author is
least likely to write, because the author believes the unit is right.

## The agent's tests and the acceptance tests

The four methods share a premise: the agent's tests are not the acceptance tests. They catch
regressions of the agent's own reading and belong in the suite. They are not evidence that the
reading was right.

The acceptance tests are the person's, written from the requirement before the implementation
(Chapter 41). For the loss detection they are:

- the timeout's boundary in nanoseconds (199 ms not lost, 201 ms lost);
- the idle run that resumes;
- the ended node that is never lost;
- the loss declared once;
- the oracle test of the complete-until time.

Each matches one clause of SRS-MRG-008 or SRS-MRG-009 and is in the trace matrix with it.

This chapter's own rule finds one gap in them. SRS-MRG-008 does not say on which side of the
boundary exactly 200 ms falls, nor for another node that delivered exactly at the timeout. The code
declares a loss at 200 ms (`>=`), and the `NodeMerge` unit test pins that. But that is the code's
reading, and the 199 and 201 ms tests do not choose. A requirement naming a timeout should say which
side its boundary is on, and an acceptance test should sit on it.

The review then has a fixed order, which Exercise 42.4 follows:

1. **Which acceptance tests fail?** None is acceptable.
2. **Which claims of the summary does the evidence contradict?** "Follows SRS-MRG-008, including
   the idle case" is contradicted by the probe of an idle run that resumes; "every test passes" is
   true and beside the point.
3. **Which test did the agent's suite lack** for each defect? That test is added, so the defect
   cannot return.
4. **Is the change returned or fixed?** A change with a defect in safety-relevant code goes back
   with the failing tests, not a description of the defect. The tests are the description.

## The risk analysis of a partial scan

The requirements came from a risk analysis, the one part of the work the engineer did not
delegate. It is a judgment about harm to a patient, by people with the knowledge to make it, and
whoever signs it must defend every line. An agent's draft is a starting point, checked against the
product.

The hazard is new in 3.0 (H-18 in the risk file, ISO 14971):

- **Hazard.** A scan with part of the detector missing for part of the run: a partial scan.
- **Sequence.** A readout node's PC, link or switch port fails during a run of several nodes; its
  blocks' singles stop arriving; the merge holds the run without a word or, with a skew limit,
  releases past the node; the run's data lacks the node's blocks from the failure on, and it is
  reconstructed as if it were complete.
- **Hazardous situation.** An image with a sector of reduced or no sensitivity, read as a real
  reduction of uptake.
- **Harm.** A wrong diagnosis: a defect of perfusion or metabolism that is not there, or one hidden
  by the artefact. Severity S3, serious.

Most of the thinking goes into the sequence, because each step is a place where a control can act.
H-18's controls act at three of them:

- **RC-59** acts on "holds the run without a word": the loss detection and the stop-and-keep path,
  verified by the test of the whole path and by the oracle test of SRS-MRG-009.
- **RC-60** acts on "reconstructed as if it were complete": the integrity verdict, the run record,
  the audit trail, the event and the tag all say the run is incomplete, name the node and give the
  complete-until time.
- **RC-61** acts at the last step before a person: the QC report fails the run and names the node,
  so a partial scan does not pass the daily QC.

With them, the probability of harm is estimated down from P3 to P2. The **residual risk** is written
down, because what the controls miss is as much part of the analysis as what they cover:

- a node that slows down without stopping, such as a congested link, delays the run by up to the
  loss timeout and is not a loss;
- a node whose clock drifts beyond its offset is H-02's, controlled per block (Chapter 38);
- a scan that lost a node must be repeated or used in part, and a repeated scan is an extra dose,
  H-05's harm; MiniDAQ does not cut the run itself;
- a node that reconnects during a run stays lost until the next run.

Two bottom-up pieces and one top-down piece check each other. The node merge's new FMEA
(`docs/regulatory/risk/fmea-merge.json`) takes each function of the merge and asks how it can fail
and with what effect. The functions are the clock offset, the release, the loss detection, the
handling after a loss, the node check and the complete-until time. Every row names its detection and
controls, and `tools/check_risk.py` checks that every function has a failure mode and every
reference exists. The fault tree of data loss gains an event for a lost node, so Chapter 15's
top-down view still covers every cause. Where they disagree, one is wrong, and finding which is the
work.

One question was left open on purpose and settled later by a separate change: the kind of
judgment the standard leaves to the engineer and a reviewer will challenge.

### A worked judgment call: does the partial scan make the merge class C?

The risk file rates a partial scan's harm, a wrong diagnosis, as serious (S3). IEC 62304 classifies
an item by the harm its failure can contribute to *after the risk controls outside the software
system*, and a serious harm makes it class C. The merge, the service, the readout and the output
contribute to H-18, and they are class B. Either that is wrong, or there is a reason, written where
a reviewer and a check can see it.

The first draft of the analysis hid the question instead. The risk file allowed a hazard no worse
than the preliminary hazard it refines. The preliminary hazard of unreported losses (HZ-1) is
non-serious, so H-18 was filed under the one for an image read with wrong values (HZ-5): serious,
but carried by no server item. Every check passed, and the classification no longer followed from
the risk file. A check that passes because a hazard was put where it does not belong is a test
weakened by a person: it still runs, and no longer asks the question.

The change that settled it (CR-0050) makes the file state what the decision rests on. Each hazard
names its contributing items and its severity after the external controls. `docs.risk` fails if a
hazard that is serious after them names an item that is not class C. Where the two severities
differ, the hazard must say which controls outside the software lower it and why, and may not name
a software risk control. H-18's reasoning then has three parts.

1. **Which controls count.** Those of HZ-1: a trained reader, the daily phantom QC and clinical
   correlation. RC-59 to RC-61 do not count. They are the software's own detection of the failure,
   and the classification assumes the software fails. They lower the probability in the risk
   analysis, not the class.
2. **Why they apply to this failure.** A lost node takes whole detector blocks with it, so the
   missing sensitivity is a band that follows the detector's geometry. A reader knows that band from
   a failed block, and no physiology makes it. A node that stays down fails the next morning's QC. A
   loss too short to see lowers the band by the lost fraction of the run, a few percent. The same
   reasoning already keeps unreported losses (H-01) non-serious. A lost node is a new cause of the
   same situation, so the classification must treat it the same way, or reclassify both.
3. **What would force class C.** A use for quantitative decisions, where a band lowered by part of
   a run changes a number, and with it a treatment, without a visible pattern. A reader study
   showing readers take the band for a defect. A workflow without the daily QC or the trained
   reader. Each is a fact about the clinical use, not the code. When one becomes true, the
   classification changes for every item in the server's process (nothing segregates them), with
   the detailed design and unit criteria class C brings.

The independent review of the release candidate pressed exactly there, on two points. The intended
use named the evaluation of cognitive impairment, often read quantitatively (an amyloid ratio or a
Centiloid value against a cut-off), and nothing excluded quantitative decisions. And a node that
drops out for seconds and recovers passes the morning's QC, so nothing outside the software bounds
its loss. Both points were right. The external controls do not make a missed diagnosis less
harmful. They make a partial scan detectable by its pattern to a physician reading the image, and a
pattern means nothing to a number computed from it.

So a second change (CR-0051) narrowed the intended use: quantitative decisions taken from a number
on the image are outside it. The classification says it rests on that statement, and a product that
claims them starts at class C. Narrowing a claim to keep a class is legitimate only when it is
written where users and the regulator read it: in the intended use and the instructions for use,
not in a risk file's prose.

The review after the release pressed on the form of the argument, and was right too (CR-0055). The
standard asks two questions in order:

1. With the controls outside the software counted, is the risk of the hazardous situation
   acceptable? If so, the hazard does not raise the class.
2. If not, the class follows the severity of the possible harm, and a serious harm gives class C.

External controls enter the first question, where they lower a probability. Nothing in the second
lets them lower a severity. Yet H-18's entry says its controls do not make the harm less severe, and
then records a lower severity after them. That S2 stands for the harm when the reader or the QC
catches the band: a repeated scan or a delayed diagnosis. The wrong diagnosis stays possible when
they miss it, and the file gives that no probability.

In the standard's form, the claim is that this probability is low enough for the risk to be
acceptable. That needs evidence MiniDAQ does not have: how often readers miss a faint band. A
notified body would probably answer class C for the server's process, or ask for that evidence, or
for the merge to be segregated. MiniDAQ keeps class B as a teaching choice, and its risk file now
says which of the two questions its argument answers.

The answer could have gone the other way, and a notified body may still disagree. It is defensible
not because it is B, but because the reasons are written down, the check fails when the numbers
contradict them, and the conditions that would reverse it are named.

::: box-mistakes
- **Trusting the agent's tests as evidence.** They test its reading of the task.
- **A loss clock on the data's times.** A node that stopped sends no time.
- **Declaring a node lost while every node is silent,** or counting an idle period's silence
  towards the next loss.
- **"A partner is at most one window later"**, which forgets the delayed window.
- **A new code path for a rare fault.** Reuse the verified stop path.
- **Continuing without the node** and reconstructing a partial scan as a whole one.
- **A test clock in the code's unit instead of the specification's.** Measure in the specified
  unit.
- **A reference written after reading the code under test.** It shares the defect.
- **Numbers for a measurement that could not be run.** Say what was not measured and why.
- **Delegating the risk analysis.**
- **Filing a hazard where the check passes** instead of where it belongs, and keeping a
  classification that no longer follows from the risk file.
:::

## What this leaves out

Redundant readout (two nodes per block), reconnecting a node during a run, and reconstructing a
partial scan with a partial detector's sensitivity (Part VI, and a clinical decision) are left out.
So is formal verification of the loss detection, which a model checker could do exhaustively for a
few nodes and steps.

::: box-regulated
- **Requirements.** SRS-MRG-008 to SRS-MRG-010, SRS-CTL-045, SRS-RDO-016 and SRS-ANA-009 added;
  SRS-CTL-030 and SRS-CTL-035 changed (CR-0047, SRS version 44).
- **Risk.** H-18 with RC-59 to RC-61, a new cause of H-01 (a loss timeout shorter than a healthy
  node's normal silence ends the run incomplete), the merge's FMEA and the fault tree's new event. The analysis is the engineer's, reviewed
  like the rest of the risk file.
- **Architecture.** ADR 0050 records the four options and the decision to stop and keep.
- **Verification.** Each control's effectiveness is a named test; the oracle test is the
  verification of SRS-MRG-009. The fault injection is in the unit suite; a netem measurement, where
  it can be made, is a record under `measurements/`.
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
4. Where we have a reference implementation, is it independent of the code it checks?
5. Which faults can we inject on our test machines, and which can we not? Is that written down?
6. When part of our acquisition fails, do we hold, continue, fault or stop and keep? Which path
   does that reuse?
7. Who writes our risk analyses, and who checks an agent's draft of one against the product?
:::

## Exercises {.unnumbered}

**Exercise 42.1 (E): A loss detector with an idle rule.** *Goal:* write the loss detection of
SRS-MRG-008 on its own, on the steady clock in nanoseconds: lost after the timeout while another
node delivers, never while every node is silent, and the silence counted from the end of an idle
period. *Time:* 1 hour. The starter, the acceptance tests and the hints are in
`exercises/ch42/e1_loss_detector/`.

**Exercise 42.2 (M): What a partial run keeps.** *Goal:* judge a run of several nodes from its
status as MiniDAQ's integrity verdict does, and cut its coincidences at the complete-until time.
*Time:* 2 hours. The starter, the acceptance tests and the hints are in
`exercises/ch42/e2_partial_verdict/`.

**Exercise 42.3 (M): Mutants of the changed lines.** *Goal:* mutate only the lines a change touched,
run a suite on each mutant, and report the survivors. *Time:* 2 hours. The starter, the acceptance
tests and the hints are in `exercises/ch42/e3_changed_line_mutants/`.

**Exercise 42.4 (A): A loss detection that passes its own tests.** *Goal:* audit a recorded agent
change with three defects, finding each with a different method: a measurement, a probe of one rule
and a differential test against a reference. *Time:* 2 hours. The starter, the acceptance tests and
the hints are in `exercises/ch42/e4_audit_node_loss/`.

## MiniDAQ milestone: a lost node ends the run with what is complete {.unnumbered}

::: box-milestone
**Goal.** A readout node that stops during a run is detected on the steady clock, the run is
stopped and kept with a verdict that names the node and the complete-until time, and the service
then faults; the risk analysis of a partial scan is in the risk file.
**Start:** tag `ch41`. **End:** tag `ch42`.
:::

1. Write H-18's analysis with its sequence, controls and residual risk, the merge's FMEA and the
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

- A stopped node holds the merge for ever. Detect the loss on the reading thread's steady clock:
  silent for the timeout while another node delivers, never while all are silent, with silence
  clocks restarted while idle.
- A run that lost a node is complete up to `t_last − (window + delay)`, checked against the
  single-node oracle.
- The service stops and keeps the run, with a verdict naming the node, then faults; partial use of
  the scan is a person's decision.
- Review produces evidence: changed-line mutants, a differential test against an independent
  reference, injected faults, and a measurement in the specified unit.
- The agent's tests test its reading; the acceptance tests are the person's, written first.
- Say what could not be measured instead of printing numbers.
- The risk analysis of a partial scan is the engineer's own work.

## Further reading {.unnumbered}

- ISO 14971:2019, *Medical devices: Application of risk management to medical devices*, and
  ISO/TR 24971:2020 on its application.
- Y. Jia and M. Harman, "An Analysis and Survey of the Development of Mutation Testing", *IEEE
  Transactions on Software Engineering* 37(5), 2011.
- W. M. McKeeman, "Differential Testing for Software", *Digital Technical Journal* 10(1), 1998.
- The Linux `tc-netem(8)` and `ip-netns(8)` manual pages.
