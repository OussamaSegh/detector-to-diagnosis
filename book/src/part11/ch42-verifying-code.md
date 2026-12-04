# Verifying code you did not write {#ch42}

::: box-why
When an agent writes a change, the engineer's job moves from writing the code to deciding whether
to believe it. The agent's account of its work ("follows the requirement, every test passes") is a
claim, and its tests are evidence of how it read the task, not of whether it read it right. Reading
the diff is necessary and not enough: a defect that matches the reader's own expectation reads as
correct. This chapter builds what happens when one of the scanner's readout nodes fails during a
run, which is safety-relevant code, and uses it to teach review as the production of evidence:
mutation of the changed lines, a differential test against a reference, fault injection, and a
measurement in the specified unit. It ends with the one part of the work that the engineer does not
hand to anyone: the risk analysis of a scan that lost part of its detector.
:::

**A day in the life.** An agent implements the loss detection of a readout node. Its summary says
that the change follows SRS-MRG-008, including the idle case, and that its four tests pass; the
diff is short and reads well. A reviewer approves it. On the scanner the first run with two PCs ends
in a fault after 40 ms: node `west` lost. So does the second. The network is fine, and both PCs
deliver. The timeout had been written in microseconds against a clock in nanoseconds, so the
detector declared a node lost after 200 µs without a datagram, which at a low rate is every pause.
The agent's tests had used a clock in microseconds too, so the code and the tests agreed with each
other and both disagreed with the specification. Nobody had measured the time from a node's last
datagram to its declared loss. One measurement, in the specified unit, would have shown 0.2 ms
where 200 ms was asked for.

## Learning objectives {.unnumbered}

After this chapter you can:

1. Specify the loss of a readout node: when a node is lost, when it is not, and on which clock.
2. State exactly what a run that lost a node keeps, as a time up to which its coincidences are
   complete, and verify it against the single-node oracle.
3. Choose between holding, continuing, faulting and stopping when part of an acquisition fails,
   and record the choice in an ADR.
4. Review a change you did not write by producing evidence: mutants of the changed lines, a
   differential test, an injected fault and a measurement.
5. Tell the agent's tests from the acceptance tests, and find the test the agent's suite lacked.
6. Write the risk analysis of a partial scan under ISO 14971: the hazard, its sequence, its
   controls and their verification, and the residual risk.

## Prerequisites and estimated time {.unnumbered}

Chapter 41 (the readout nodes and the merge), Chapter 15 (risk management), Chapter 18 (unit tests
and mutation testing), Chapter 21 (code review and debugging), Chapter 23 (networking and the UDP
readout) and Chapter 37 (an assistant's change). Reading: about 3 hours. Exercises: 7 hours.
Milestone: 4 hours. If time is short, do Exercises 42.1 and 42.4.

## A node that stops

A readout node is a PC, a cable and a switch port, and each of them can fail during a run. The
node's datagrams stop arriving. Nothing else announces it: no packet says "I have stopped", and
the other nodes go on. What happens next depends on the merge of Chapter 41, which releases a
single only when every node has delivered a later time or ended. A node that stopped has not ended,
and it will never deliver a later time. **The merge holds every later single of every node, for
ever.** The run does not end, its memory grows, and when an operator finally stops it the stop
cannot drain what the merge holds.

The stream merger of Chapter 10 has an escape for a slow board, a maximum skew beyond which it
releases past the board and counts the board's late singles. The node merge sets that skew to zero
on purpose. Releasing past a node that stopped would turn a stalled run into a run with a sector of
the detector missing, without a word, which is worse.

So the loss has to be detected, and four questions decide how. Each has a wrong answer that is
easy to write:

- **On which clock?** Not the data's: a node that stopped sends no time to compare. On the reading
  thread's steady clock, the time at which the node's last datagram *arrived*.
- **How long?** The topology's `loss_timeout_ms`, from 20 ms to 10 s, default 200 ms (CR-0045). Long
  enough that a pause in a node's traffic at a low rate is not a loss, short enough that a run is
  not held for long.
- **Compared with what?** A node is lost only if another node has delivered within the timeout. If
  every node is silent, the run is idle (the source has paused, or the phantom was removed), and
  declaring a node lost would be wrong.
- **What after?** The lost node is ended in the merge, so that it holds nothing back. Whatever it
  sends later is counted and dropped, and it stays lost until the next run.

The requirement (SRS-MRG-008) says each of these:

> The node merge shall declare a node lost when nothing has arrived from it for the topology's loss
> timeout while another node has delivered within that time, stop holding the other nodes' singles
> for it and keep its last delivered time, and never declare a node lost while every node is silent.

And the code follows it, line for line:

```{.cpp include="minidaq/src/processing/node_merge.cpp" snippet="check"}
```

One detail is easy to miss and is the subject of half of Chapter 42's audit. When every node is
silent, the silence clock of each node is restarted (`last_arrival_[n] = now`). Without that, the
silence of an idle period counts towards the next loss: after a five-second pause, the first node
to resume would find every other node "silent for five seconds while another delivers", and declare
them all lost at once. The requirement's "never while every node is silent" does not say this in
words, so a test has to: an idle run that resumes, and no loss at the moment it does. Exercise 42.1
has that test among its acceptance tests.

## What a run keeps

Detecting the loss is the first half. The second is deciding what the run is worth after it.

The run is not worthless. Up to some time, every coincidence was formed with every node's singles,
and it is exactly what a run with no loss would have given. After that time, coincidences that
would have involved the lost node's blocks are missing. The question is where the boundary is, and
the answer comes from the coincidence search of Chapter 10. A window opened by a single at time
*t* holds singles up to `window_ps` later; its delayed window, for the randoms estimate, holds
singles from `delay_ps` later for another `window_ps`. If the lost node's last delivered time is
`t_last`, every single of its blocks up to `t_last` is in the merge, and a coincidence whose opening
single is at or before

`complete_until_ps = t_last − (window_ps + delay_ps)`

has all of its partners, prompt or delayed, at or before `t_last`. With the default window of 4 ns
and delay of 100 ns, the run's coincidences are complete up to 104 ns before the node's last single.

That formula is a claim, and it is checked the way Chapter 41 checked the merge, against the
single-node oracle (SRS-MRG-009): for any division of the blocks, any offsets and a node lost at
any time, the merged run's coincidences up to the complete-until time equal those of the undivided
run, and after it no coincidence uses a single of the lost node's blocks later than its last
delivered time:

```{.cpp include="minidaq/tests/unit/test_readout_nodes.cpp" snippet="loss-oracle"}
```

The formula that seems obvious is `t_last − window_ps` ("a partner is at most one window
later"), and it is true of prompt coincidences only. A run with a delayed window has coincidences
whose delayed partner is up to `window_ps + delay_ps` after the opener, and with the obvious bound
some of those, kept as complete, would be missing a partner from the lost node's blocks. The
property test is the check that the bound the requirement states is the right one, rather than a
second reading of the same derivation. Exercise 42.2 derives the bound again, and the audit of
Exercise 42.4 contains the obvious version.

## Stop, keep and fault

What should the acquisition do when the merge declares a node lost? ADR 0050 records four options:

1. **Hold, as before.** Nothing is lost that was not already lost, but the run never ends, and
   whoever ends it by hand gets a fault with no record of why.
2. **Continue without the node.** The scan completes in time, but from the loss on a sector of the
   detector is missing. A reconstruction that does not know shows a cold sector or a falsely low
   uptake; one that knows needs the sensitivity of a partial detector, which MiniDAQ does not model.
3. **Fault at once,** as for any other detector fault. Every fault path skips the sink's close, so
   the other nodes' data, complete up to the loss, is not made durable and has no run record.
4. **Stop and keep.** End the run as a stop command does: triggers off, the other nodes drained,
   the sink closed once with a run record that is marked incomplete and names the node; then enter
   the fault state, which an operator acknowledges with `reset`.

The decision was option 4, and its reasoning is a pattern worth keeping: **reuse the path that is
already verified**. The stop path drains, closes and writes a run record on every clean run of every
test; a new path for this one fault would be the least tested code in the product, run only when
something has already gone wrong. The service's monitor sees the loss and calls the stop path:

```{.cpp include="minidaq/src/control/acquisition_service.cpp" snippet="node-loss"}
```

The fault comes after the sink has closed, so that the data is durable before anyone can react to
the fault, and an operator cannot start the next run without acknowledging it. The loss is then
said everywhere a run is judged:

- the **integrity verdict** counts the lost node as a loss and names it with `t_last_ps` and
  `complete_until_ps` (SRS-CTL-030), and so does the run record that carries the verdict;
- the **audit trail** records `node_lost`;
- the **event stream** of Chapter 43 sends a `node` event;
- the **list-mode data** gets a `node_lost` tag after the node's last coincidence, so that a reader
  of the file alone knows where the node's data ends (ADR 0049);
- the **QC report** fails the run and names the node (RC-61).

What the run is used for is not MiniDAQ's decision. ADR 0050 is explicit that release 3.0 does not
cut a run at the complete-until time itself: a scan that lost a node is repeated, or used in part
up to `complete_until_ps` by a person's explicit decision, with the verdict in hand. A cut made by
the software would make a clinical decision (is a scan of 3 minutes instead of 10 still good
enough?) look like a technical one.

The whole path, from a node that stops to the fault after the closed sink, has one test that walks
it with two simulated nodes, and a second on the loopback interface with two real UDP receivers, a
clock the test controls and a node whose sender stops:

```{.cpp include="minidaq/tests/unit/test_udp_detector.cpp" snippet="udp-node-loss-test"}
```

The loss clock is the test's. That makes the timeout exact (199 ms of the clock: not lost; 201 ms:
lost) and the test fast and deterministic, because it never waits for a real 200 ms. The price is
that it does not measure the real clock, which is the next section's subject.

## Review as evidence

The code above is the corrected version. The version an agent first wrote, which Exercise 42.4
gives as a recorded session, had three defects, its four tests passed, and its summary said it
followed the requirement. That is the normal case for code an agent writes, and also for code a
colleague writes: the author's tests test the author's reading. A review that reads the diff and
the green tests and agrees has checked that the author agrees with the author.

A review that produces evidence asks a different question of each claim: what would I see if it
were false? Four methods answer it for this change, and each finds something the others do not.

### Mutants of the changed lines

Mutation testing (Chapter 18) changes one operator of the code at a time, `<` for `<=`, `&&` for
`||`, a condition negated, and runs the tests on each mutant. A mutant the tests do not kill is a
behaviour no test pins down. Run over a whole product it is slow and its report is long; run over
the lines a change touched, it answers one question about the change: does the suite that came
with it test what it does?

`tools/mutation_test.py` takes the lines (`--lines`), and for the loss check the command is:

```text
tools/mutation_test.py minidaq/src/processing/node_merge.cpp --build build/debug \
    --target minidaq_unit_tests --lines 105-140 \
    --test 'build/debug/minidaq/tests/minidaq_unit_tests --gtest_filter=NodeMerge.*:...'
```

MiniDAQ's own run of it, on the corrected code with the corrected tests, is recorded in
`measurements/ch42/`: 19 mutants of the 36 lines, 5 killed by a failing test, 13 by the timeout
(the tests wait for a loss or an end that the mutant never gives, which counts as killed), and 1
survivor. The survivor is worth reading, because it is the typical one. It changes
`loss_timeout_.count() <= 0` to `< 0`: with a timeout of 0, which turns the detection off, the
mutant goes on into the check, finds every node quiet, sets them all silent and loses none. It
differs from the code only in the state it reports for a configuration whose loss detection is
off, so it was judged equivalent for the loss rule and recorded with that disposition rather than
"fixed" with a test of a state nobody relies on. A survivor gets a disposition, written down;
it does not get a test by reflex.

Exercise 42.3 builds the same idea for a Python change: mutate the changed lines only, run a weak
and a strong suite, and report the survivors. The weak suite, which looks like the agent's, leaves
the timeout's boundary and the idle rule alive; the strong suite kills every mutant. A surviving
mutant is not a defect. It is a question: either the mutant is equivalent to the code (no input can
tell them apart), or it is a test that is missing.

### A differential test

A differential test runs two implementations of the same specification on the same random inputs
and reports the first input on which they disagree. It needs no oracle of the right answer, only a
second implementation, and it finds disagreements nobody thought to probe. For the loss detection,
the reference is short: written from the requirement alone, without looking at the agent's code,
in the plainest form possible, with no concern for speed. Random traces of arrivals, ends and
checks through both find the idle defect in a few hundred cases without being told where to look.

The reference must be independent. A reference written by the same agent from the same reading, or
by a person after reading the agent's code, tends to share the defect, and then the differential
test proves only that two copies agree.

### Fault injection

A loss detection is tested by causing a loss. The unit suite injects it in two ways, both of which
stop a node: the simulator's `NodeStop`, which stops one node's singles at a chosen time of the run
(the oracle test above), and the loopback test, whose second sender simply stops sending.

On the scanner the faults are less tidy: a link that drops some datagrams, one that delays them, a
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
`veth-west-ns` inside the namespace, where the node's datagrams leave. On the host's `veth-west`
they would shape only what the host sends to the node, and the node's data would keep arriving.

With a node's sender in the namespace and MiniDAQ reading on the host, the questions are measurable:
how long from `loss 100%` to the fault, whether 5% loss with jitter ever causes a false loss at a
given rate, and whether the other node's data is complete up to `complete_until_ps`. That is the
measurement this chapter's method calls for, and it has a limit worth stating: **the machine on
which this edition's records were made has network namespaces and veth pairs, but its kernel has no
`sch_netem` module**, so `tc ... netem` is refused there and no netem measurement is recorded in the
repository. The unit suite's injected stops are the evidence for the loss path; a team that has
the module should run the commands above and keep the result under `measurements/`, as any other
measurement. A chapter that printed numbers for an experiment that was not run would be committing
the defect this chapter is about.

### A measurement in the specified unit

The defect of the day in the life is invisible to every method above if the tests and the code
share the wrong unit: the mutants are killed by tests in microseconds, and a differential test
whose reference also takes "the timeout" without a unit agrees. It is visible to one thing only:
measuring the quantity the requirement names, in the unit the requirement names.

The measurement is simple. On a simulated clock in nanoseconds (the clock the specification says
the detector uses), one node delivers every millisecond, the other stops at one second, a check
runs every millisecond, and the time from the stopped node's last arrival to its declared loss is
recorded. The reference gives 200 ms for a timeout of 200 ms, and 50 for 50. The agent's version
gives 1 ms, the first check after its 200 µs expired. No reading of the code would have given that
number as quickly, and the number settles the question.

The general rule is that every timeout, rate and limit a requirement names deserves one measurement
in its own unit, at its own boundary, before the change is accepted. It is the cheapest test there
is, and it is the one the author is least likely to have written, because the author believes the
unit is right.

## The agent's tests and the acceptance tests

The four methods share a premise: the agent's tests are not the acceptance tests. They are useful,
they catch regressions of the agent's own reading, and they belong in the suite. They are not
evidence that the reading was right.

The acceptance tests are the person's, written from the requirement before the implementation, as
Chapter 41 described. For the loss detection they are the boundary of the timeout in nanoseconds
(199 ms not lost, 201 ms lost), the idle run that resumes, the ended node that is never lost, the
loss declared once, and the oracle test of the complete-until time. Each corresponds to one clause
of SRS-MRG-008 or SRS-MRG-009, and each is in the trace matrix with its requirement.

They leave one gap that this chapter's own rule finds. SRS-MRG-008 says "for the topology's loss
timeout" without saying on which side of the boundary exactly 200 ms falls, and the same holds for
another node that delivered exactly at the timeout. The code declares a node lost at 200 ms
(`>=`), and the unit suite's `NodeMerge` test pins that, but it is the code's reading, not the
requirement's, and the boundary tests above, at 199 and 201 ms, do not choose between them. A
requirement that names a timeout should say which side its boundary is on, and an acceptance test
should sit on it.

The review then has a fixed order, which Exercise 42.4's review follows:

1. **Which acceptance tests fail?** None is acceptable.
2. **Which claims of the summary does the evidence contradict?** "Follows SRS-MRG-008, including
   the idle case" is contradicted by the probe of an idle run that resumes; "every test passes" is
   true and beside the point.
3. **Which test did the agent's suite lack** for each defect? That test is added to the suite, so
   the defect cannot return.
4. **Is the change returned or fixed?** A change with a defect in safety-relevant code goes back
   with the failing tests, not with a description of the defect. The tests are the description.

## The risk analysis of a partial scan

Everything so far is verification: does the code do what the requirements say? The requirements
themselves came from a risk analysis, and that analysis is the part of the work this chapter's
engineer did not delegate, to an agent or anyone else. The reason is not that an agent cannot write
the text. It is that the analysis is a judgment about harm to a patient, the standard asks for it
to be made by people with the knowledge to make it, and the person who signs it must be able to
defend every line. An agent's draft is a starting point to be checked against the product, like
any other.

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

Writing the sequence is where most of the thinking happens, because each step of it is a place
where a control can act. The controls of H-18 act at three of them:

- **RC-59** acts on "holds the run without a word": the loss detection and the stop-and-keep path,
  verified by the test of the whole path and by the oracle test of SRS-MRG-009.
- **RC-60** acts on "reconstructed as if it were complete": the integrity verdict, the run record,
  the audit trail, the event and the tag all say the run is incomplete, name the node and give the
  complete-until time.
- **RC-61** acts at the last step before a person: the QC report fails the run and names the node,
  so a partial scan does not pass the daily QC.

With them the probability of the harm is estimated down from P3 to P2. The **residual risk** is
written down, because what the controls do not cover is as much a part of the analysis as what they
do:

- a node that slows down without stopping, such as a congested link, delays the run by up to the
  loss timeout and is not a loss;
- a node whose clock drifts beyond its offset is H-02's, controlled per block (Chapter 38);
- a scan that lost a node must be repeated or used in part, and a repeated scan is an extra dose,
  H-05's harm; MiniDAQ does not cut the run itself;
- a node that reconnects during a run stays lost until the next run.

Two pieces of the analysis are bottom-up and one is top-down, and they check each other. The new
FMEA of the node merge (`docs/regulatory/risk/fmea-merge.json`) takes each function of the merge,
the clock offset, the release, the loss detection, the handling after a loss, the node check and the
complete-until time, and asks how it can fail and what that does; every row names its detection
and its controls, and `tools/check_risk.py` checks that every function has a failure mode and every
reference exists. The fault tree of data loss gains an event for a lost node, so that the top-down
view of Chapter 15 still covers every cause. Where the two disagree, one of them is wrong, and
finding which is the work.

One question in this analysis was left open on purpose and recorded, and settled later by a
separate change. It is worth following, because it is the kind of judgment the standard leaves to
the engineer and a reviewer will challenge.

### A worked judgment call: does the partial scan make the merge class C?

The harm of a partial scan is a wrong diagnosis, which the risk file rates serious (S3).
IEC 62304 classifies an item by the harm its failure can contribute to *after the risk controls
outside the software system*; a serious harm makes it class C. The merge, the service, the readout
and the output contribute to H-18, and they are class B. Either that is wrong, or there is a
reason, and the reason must be written where a reviewer and a check can see it.

The first draft of the analysis hid the question instead. The risk file allowed a hazard no worse
than the preliminary hazard it refines; the preliminary hazard of unreported losses (HZ-1) is
non-serious, so H-18 was filed under the one of an image read with wrong values (HZ-5), which is
serious but which no server item carries. Every check passed, and the classification no longer
followed from the risk file. A check that passes because a hazard was put where it does not
belong is a weakened test made by a person: it still runs, and it no longer asks the question.

The change that settled it (CR-0050) makes the file say what the decision rests on. Each hazard
names the items that contribute to it and its severity after the external controls, and
`docs.risk` fails if a hazard that is serious after them names an item that is not class C. Where
the two severities differ, the hazard must say which controls outside the software lower it and
why, and it may not name a software risk control. The reasoning for H-18 then has three parts.

1. **Which controls count.** Those of HZ-1: a trained reader, the daily phantom QC and clinical
   correlation. RC-59 to RC-61 do not count. They are the software's own detection of the
   failure, and the classification assumes that the software fails. They lower the probability
   in the risk analysis, not the class.
2. **Why they apply to this failure.** A lost node takes whole detector blocks with it, so the
   missing sensitivity is a band that follows the detector's geometry. A reader knows that band
   from a failed block, and no physiology makes it. A node that stays down fails the next morning's
   QC. A loss too short to see lowers the band by the lost fraction of the run, a few percent.
   This is the reasoning that already keeps unreported losses (H-01) non-serious; a lost node is
   a new cause of the same situation, so the classification must treat it the same way, or
   reclassify both.
3. **What would force class C.** A use for quantitative decisions, where a band lowered by part
   of a run changes a number, and with it a treatment, without a visible pattern; a reader study showing readers take
   the band for a defect; or a workflow without the daily QC or the trained reader. Each is a fact
   about the clinical use, not about the code. When one becomes true, the classification changes,
   and with it every item in the server's process (nothing segregates them), with the detailed
   design and unit criteria that class C brings.

The independent review of the release candidate pressed exactly there. The intended use named
the evaluation of cognitive impairment, which is often read quantitatively (an amyloid ratio or a
Centiloid value against a cut-off), and nothing in it excluded quantitative decisions; and a node
that drops out for seconds and recovers passes the morning's QC, so nothing outside the software
bounds how much it loses. Both points were right. The external controls do not make a missed
diagnosis less harmful; they make a partial scan detectable, by its pattern, to a physician who
reads the image, and a pattern means nothing to a number computed from it. A second change
(CR-0051) therefore narrowed the intended use: quantitative decisions taken from a number on the
image are outside it, the classification says it rests on that statement, and a product that
claims them starts at class C. Narrowing a claim to keep a class is a legitimate choice only when
it is written where the users and the regulator read it, in the intended use and the instructions
for use, not in a risk file's prose.

The review after the release pressed on the form of the argument, and it was right too (CR-0055).
The standard asks two questions in order. First: with the controls outside the software counted,
is the risk of the hazardous situation acceptable? If it is, the hazard does not raise the class.
If it is not, the class follows the severity of the harm that is possible, and a serious harm
gives class C. External controls enter the first question, where they lower a probability;
nothing in the second lets them lower a severity. H-18's entry says itself that its controls do
not make the harm less severe, and then records a lower severity after them. What that S2 stands
for is the harm when the reader or the quality control catches the band: a repeated scan or a
delayed diagnosis. The wrong diagnosis stays possible when they miss it, and the file gives that
no probability. Written in the standard's form, the claim is that this probability is low enough
for the risk to be acceptable, and that claim needs evidence MiniDAQ does not have: how often
readers miss a faint band. A notified body would probably answer class C for the server's
process, or ask for that evidence, or for the merge to be segregated from the rest. MiniDAQ keeps
class B as a teaching choice, and its risk file now says which of the two questions its argument
answers.

The answer could have gone the other way, and a notified body may still disagree. What makes it
defensible is not that it is B, but that the reasons are written down, the check fails when the
numbers contradict them, and the conditions that would reverse it are named.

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

Redundant readout, in which two nodes read every block and the loss of one loses nothing, which
doubles the hardware and changes the merge; reconnecting a node during a run, which would need its
clock re-verified and its gap recorded; the reconstruction of a partial scan with the sensitivity of
a partial detector, which is a reconstruction problem (Part VI) and a clinical decision; and
formal verification of the loss detection, which a model checker could do exhaustively for a few
nodes and steps.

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
period. *Starter:* `exercises/ch42/e1_loss_detector/starter/loss.py`, which declares every quiet
node lost, also while every node is silent. *Acceptance:* `tests/test_loss.py` passes: lost after
the timeout and not before; none lost while all are silent; after the run resumes the others'
silence counts from then; ended nodes never lost; declared once. *Time:* 1 hour.

**Exercise 42.2 (M): What a partial run keeps.** *Goal:* judge a run of several nodes from its
status as MiniDAQ's integrity verdict does, and cut its coincidences at the complete-until time.
*Starter:* `exercises/ch42/e2_partial_verdict/starter/verdict.py`, which subtracts only the window
and does not count foreign singles. *Acceptance:* `tests/test_verdict.py` passes: a clean run is
complete; each loss alone; with two lost nodes the earlier governs the cut; the cut keeps a delayed
coincidence the lost node could not have touched and drops one it could have. *Time:* 2 hours.

**Exercise 42.3 (M): Mutants of the changed lines.** *Goal:* mutate only the lines a change touched,
run a suite on each mutant, and report the survivors. *Starter:*
`exercises/ch42/e3_changed_line_mutants/starter/mutants.py`, which mutates `<` on every line and
lets a crash escape. *Acceptance:* `tests/test_mutants.py` passes: exactly the changed lines'
operators are mutated and each mutant compiles; the weak suite leaves the timeout's boundary and the
idle rule alive; the strong suite kills every mutant. *Time:* 2 hours.

**Exercise 42.4 (A): A loss detection that passes its own tests.** *Goal:* audit a recorded agent
change with three defects, finding each with a different method: a measurement, a probe of one
rule and a differential test against a reference. *Starter:*
`exercises/ch42/e4_audit_node_loss/starter/audit.py`, which measures nothing and checks the
complete-until time against the agent's own formula. *Acceptance:* `tests/test_audit.py` passes:
the measurement gives 200 ms for the reference and almost nothing for the agent; the probe and the
differential test reject the agent and accept the reference; the findings. Then write the review.
*Time:* 2 hours.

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

## Check yourself {.unnumbered}

1. Why does a node that stops hold the whole run, and why is a skew limit not the cure?
2. On which clock is a node's silence measured, and why not on the data's times?
3. Why must the silence clocks restart while every node is silent?
4. Derive the complete-until time. What does the obvious formula forget?
5. What were the four options of ADR 0050, and why was stop and keep chosen?
6. Why does the fault come after the sink has closed?
7. What does a mutant of a changed line tell you when it survives? What does it not tell you?
8. Why must a differential test's reference be written without reading the code under test?
9. Which defect can only a measurement in the specified unit find, and why?
10. Which part of this chapter's work did the engineer not delegate, and why?

## Summary {.unnumbered}

- A readout node that stops holds the merge for ever. The loss is detected on the reading thread's
  steady clock: silent for the loss timeout while another node delivers, never while every node is
  silent, with the silence clocks restarted while the run is idle.
- A run that lost a node is complete up to `t_last − (window + delay)`, checked against the
  single-node oracle.
- The service stops the run as a stop does, keeps what is complete with a verdict that names the
  node, and then faults; a partial use of the scan is a person's decision.
- Review produces evidence: mutants of the changed lines, a differential test against an
  independent reference, injected faults and a measurement in the specified unit. Each finds what
  the others miss.
- The agent's tests test its reading; the acceptance tests are the person's, written first.
- No netem measurement could be made on this edition's machine; the chapter says so instead of
  printing numbers.
- The risk analysis of a partial scan, H-18 with its controls and residual risk, is the engineer's
  own work.

## Further reading {.unnumbered}

- ISO 14971:2019, *Medical devices: Application of risk management to medical devices*, and
  ISO/TR 24971:2020 on its application.
- Y. Jia and M. Harman, "An Analysis and Survey of the Development of Mutation Testing", *IEEE
  Transactions on Software Engineering* 37(5), 2011.
- W. M. McKeeman, "Differential Testing for Software", *Digital Technical Journal* 10(1), 1998.
- The Linux `tc-netem(8)` and `ip-netns(8)` manual pages.
- CR-0047, ADR 0050 and `docs/regulatory/risk/fmea-merge.json` in the repository.
