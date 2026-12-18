# Capstone: MiniDAQ 1.0, end to end {#ch33}

::: box-why
Every stage of MiniDAQ passes its own tests. But a scanner is not a set of stages; it is a chain in
which each stage takes what the previous one produced. A count one stage loses and the next never
misses, a rounding one stage applies and the next stage's reference does not, a summary that prints
the wrong counter: none fails a stage's tests, and each shows in the first hour of running the
chain. This chapter runs the chain through the shipped programs, from simulated decays to an image.
It checks every count between every pair of stages, compares the server's output with an
independent computation, and writes down, in a form a tool can check, what MiniDAQ must show before
it is called 1.0.
:::

**A day in the life.** A release is a week away, and the software lead asks the question every
release review asks: "how do we know the whole thing works?" The answers come stage by stage. The
sorter's tests pass, the writer's benchmark is well above its limit, the reconstruction's images
look right, and the system tests run 34 cases against the server. Then a physicist asks: "if I put a
phantom in the scanner, do the detectors' singles reach the image, and are the coincidences in the
file the ones the detectors made?" Nobody can answer. Every stage was tested with inputs its own
tests made up. The reconstruction read files the simulator wrote directly, and the system tests used
the server's synthetic source, which skips the readout link. No test had put the stages in a row.

**Before you start.** Chapter 9 (the readout link and its fault injection), Chapter 10 (the
coincidence sorter and its counters), Chapter 12 (the list mode), Chapter 19 (the system tests and
the soak), Chapter 20 (the release checks), Chapters 26 to 28 (calibration, corrections,
reconstruction) and Chapter 31 (the QC report). Reading: about 3 hours. Exercises: 6 hours.
Milestone: 6 hours. If time is short, do Exercise 33.2.

## What the stages' tests leave between them

List what each stage's tests feed it, and the gaps show:

- the simulator's tests check its singles against the physics it models;
- the link's tests encode singles into MDQ-P1 words and MDQ-R1 packets, damage some, and check the
  decoder's output;
- the sorter's tests (Chapter 10) push made-up singles and compare with a reference written for the
  test;
- the server's system tests (Chapter 19) start the real program and acquire, but from the synthetic
  source, a generator inside the server with no link;
- the reconstruction (Chapter 28) reads list-mode files that `minidaq_sim` writes directly.

Each is the right test for its stage, and none sends a single from the detector model through the
link and server into a file the reconstruction reads. The tests of each side stop exactly where one
stage hands over to the next:

- **Units and quantization.** The simulator computes in double precision; the link carries time in
  units of 5 ps and energy in units of 0.5 keV. Downstream of the link, a stage sees values the
  simulator never produced.
- **Counts.** Each stage counts what it received, passed on and set aside. Whether one stage's
  output count equals the next one's input count is a property of the pair, not of either stage.
- **Configuration.** The server and the offline tools each have an energy window, a coincidence
  window and a multiples policy. Nothing checks that they agree unless something runs both.
- **Names.** Each stage names its quantities in summary lines, status fields and report columns. A
  quantity printed under the wrong name is invisible until another program's number sits next to
  it.

A chain test closes those gaps: it runs the stages in order as in the product, with real programs,
files and socket, and checks what passes between them. It does not replace the stages' tests, which
find a defect in its own stage within milliseconds. It finds the defects that live between stages.

## An offline reference of the same singles

A chain test first needs something to compare the output with. There are three options, and MiniDAQ
uses each somewhere.

**Plausibility.** Rates, spectra and the prompt-to-delayed ratio lie within chance of the
simulation's prediction. Chapter 19's statistical golden test works this way. It catches a broken
stage, not one that loses one coincidence in ten thousand or shifts a time by 5 ps.

**A stored golden file.** Chapter 19's exact golden test stores the synthetic source's output for a
fixed configuration and compares every run with it. That is exact, and right for a deterministic
generator inside one program. For a chain of programs it records whatever the chain did on the day
it was made, defects included, and must be regenerated and reviewed after every intended change to
any stage.

**An offline reference.** Compute the expected output from the same input, independently of the
program under test. MiniDAQ has one ready: `minidaq_sim` can sort its own singles with the server's
`CoincidenceSorter` and write list-mode files. `minidaq_send`, given the same seed, generates the
same singles and sends them over UDP. If the server receives every packet, its files must hold
exactly the reference's coincidences (SRS-SYS-006). Not statistically: record for record, with equal
hashes.

The first comparison disagreed. Over 0.5 s at 2 MBq, 10 of the reference's 13,126 prompts were not
the server's. The cause was a missing piece of the model, not a defect. The simulator's sorter saw
energies in double precision; the server saw them after the link rounded them to 0.5 keV. A single
at 434.8 keV is outside a window starting at 435 keV; on the link it becomes 435.0 keV and is
inside. Ten singles crossed the window's edges, and each changed a coincidence.

There are two ways to make the comparison exact. One is to loosen it, with a tolerance or by
ignoring coincidences near the edges; both throw away its value. The other is to model the link in
the reference. `quantize_as_on_link` does that, and `minidaq_sim --link 1` applies it before the
sorter:

```{.cpp include="minidaq/include/minidaq/sim/readout_link.hpp" snippet="as_on_link"}
```

The implementation does not compute the rounding itself. It encodes each single into its MDQ-P1 word
and decodes it with the server's own `StreamDecoder`. So the reference gets the link's rounding, its
truncation of time to 5 ps and its handling of the 38-bit counter's wrap every 1.374 s by
construction. A second implementation of the rounding would be a second place for a mistake, in
agreement only until someone changed either. The unit tests (SRS-SIM-024) check three things: the
result is the decoder's across a wrap, the simulator's truth fields survive, and a crystal outside
the scanner is refused rather than passed.

With the link modeled, the server's records and the reference's are identical in every run of the
chapter, with equal SHA-256 digests:

- the daily QC acquisition: a point source, 912,139 singles, 135,972 prompts and 338 delayed
  coincidences;
- the phantom acquisition: 4,466,628 singles, 134,605 prompts and 6,453 delayed.

Figure [](#fig-ch33-chain) shows the two paths and where they meet.

```{.figure #fig-ch33-chain src="book/figures/tikz/ch33/chain.tex" caption="The end-to-end run. The simulator's singles go through the link and the server, and separately through an offline reference of the same stages; the records must be equal, and every count must balance between each pair of stages." alt="A row of boxes: minidaq_sim, the UDP link with optional damage, minidaq_server decoding, sorting and writing, list-mode files and run record, then sinograms with an OSEM image and the daily QC report. Sigma equals sigma marks between the stages. Below, an offline reference of the same stages fed by the simulator, joined to the files by an arrow labelled SHA-256 of the records equal." width="100%"}
```

The reference has one weakness, stated in its decision record (ADR 0028): the offline sorter and the
server's sorter are the same class. A defect in `CoincidenceSorter` is in both, and the comparison
cannot see it. That is acceptable only because the sorter has independent checks: unit tests against
hand-built cases, Chapter 10's truth-classified report of true, scattered and random coincidences,
and the statistical golden test. A reference may share code with what it checks only where something
else checks that code.

## Every count, between every pair of stages

Equality with the reference says the output is right. It does not locate a difference when there is
one, and a damaged link has no reference. So the chain test's second part is accounting: equations
between the counters the stages already report (SRS-SYS-007). Each says that what one stage passed
on is what the next received, or that what a stage received splits exactly into what it passed on
and what it set aside and counted.

```{.python include="tools/e2e.py" snippet="accounting"}
```

Each line uses existing counters. The sender reports the singles and packets it sent and the damage
it injected. The server's status reports the link's packets received, delivered, lost and stale and
its words delivered; the sorter's partition of its singles (Chapter 10); and the sink's coincidences
written. The list-mode files are counted by reading them, and the binning reports where each record
went. The chain needs no new counter, only equations relating the old ones.

The equations are of two kinds.

- A **hand-over** equation says two stages agree: the sorter's singles in equal the decoder's words
  delivered, less invalid ones; the coincidences written equal the prompts and delayeds the sorter
  emitted; the records in the files equal what the sink wrote.
- A **partition** equation says a stage lost nothing inside itself. Every single entering the
  sorter was rejected by energy, set aside as out of order, left alone, in a multiple, or one of a
  pair window's two singles (Chapter 10's partition). Every record the binning read was binned or
  set aside for a named reason.

Together they make a closed account from the first packet sent to the last record binned.

Figure [](#fig-ch33-accounting) draws the account of the phantom run.

```{.figure #fig-ch33-accounting src="book/figures/plots/ch33/accounting.py" caption="Every count of the phantom acquisition, from the run's e2e.json. Each bar is a total split into the parts an equation says it must be made of; the parts too small to label are listed below." alt="Five horizontal bars, each split to 100%. Singles sent, 4,466,628, all delivered. Singles at the sorter: 2,456,782 energy rejected, 1,737,361 alone, 269,672 in pair windows, 2,813 in multiples. Pair windows, 134,836: 134,605 prompts and 231 rejected by geometry. Coincidences written, 141,058: prompts and 6,453 delayed. Sinogram: 132,417 binned prompts, 3,948 binned delayeds, 4,693 outside the field of view." width="100%" inputs="measurements/ch33/e2e/e2e.json"}
```

An equation that always holds looks like one that can never fail. The test
`Accounting.test_every_counter_off_by_one_fails_a_check` changes each counter of a consistent set by
plus and minus one, and requires some equation to fail each time. The test had its own gap, found in
this chapter's review (MDQ-PR-059). The sorter equation's first version left out the out-of-order
singles, and so did the test's counters, so neither noticed. A counter a stage reports and no
equation names can go wrong unseen. Checking a check costs a few lines. Exercise 33.1 does it for
the sorter's own counters, and shows the one counter no equation over them can pin down.

### What the accounting found

The first end-to-end run failed one check not in the list above. `minidaq_sim` printed "445,867
recorded singles" for a run of which `minidaq_send`, from the same seed, sent 445,866. Every
coincidence agreed; the difference was in a summary line. The simulator generates singles until the
first one at or after the run's end, and keeps that single for the next call. The line printed the
simulator's statistics, which count every single simulated, that one included. The files, sorter
report and count rates used only the singles before the end. No test read the line, and no simulator
test could have caught it: the simulator was right about what it had simulated. Only a second
program's count beside it showed that the line named one quantity and printed another. MDQ-PR-055
records the defect, its five whys and its escape: nothing compared counts across programs until this
chapter.

The general lesson: a summary line is read by people, an operator comparing it with the scanner's
display or a physicist copying it into a table. A number under the wrong name is a defect even when
no data is wrong, and such defects are found by putting two programs' numbers side by side.

### A damaged link

With `--loss`, `--reorder` and `--duplicate`, `minidaq_send` damages the stream like Chapter 9's
fault injection. On a damaged link the reference comparison is skipped, for a reason. A lost packet
removes singles, and a removed single can remove a coincidence, but it can also add one. A window
with three singles is a multiple, which the `kill_all` policy discards; lose one of the three and
the window holds a pair, possibly a prompt. So the output of a damaged run is neither the reference
nor a subset of it.

A damaged run must get the account and the verdict right. Every packet sent is delivered or counted
lost (delivered plus lost equals sent), every packet received is delivered or stale, and every
single that reached the sorter is in its partition. The run is marked incomplete, with the loss
named in its integrity record: the control of hazard H-01 (silent data loss) since Chapter 19. In
the measured damaged run (0.2% of packets lost, 0.2% reordered, 0.2% duplicated), 909,591 of the QC
acquisition's 912,139 singles reached the sorter, every one accounted for. Both runs reported
themselves incomplete because packets were lost.

## The run, from decays to an image

`tools/e2e.py` (TL-40) runs two acquisitions:

- the daily QC acquisition, a point source of 1 MBq for 2 s, whose list mode goes to Chapter 31's
  QC report;
- the end-to-end phantom, an 80 mm radius active cylinder at 5 MBq inside 90 mm of water, whose list
  mode is binned into sinograms, corrected and reconstructed.

Each has the same structure:

```{.python include="tools/e2e.py" snippet="acquire"}
```

The reference runs first, from the same seed. The server is started as the system tests start it,
configured over its control socket, and receives the singles over UDP from `minidaq_send` at
detector speed. The test waits for the datagrams it expects before stopping the run: a condition,
not a sleep (Chapter 19's rule). Then `minidaq_listmode verify` checks the files, both sides'
records are hashed, and the binning reports its own account. Every number in the result names the
equation it was held to. A reader of `e2e.md` sees "4466628 / 4466628" next to "sorter singles in =
words delivered - invalid words", not a bare "pass".

### The image at the end of the chain

The phantom's sinograms go through Part VI's corrections and reconstruction: randoms estimated from
the singles, attenuation computed for the water cylinder, and OSEM with 4 iterations of 8 subsets on
2 mm pixels.

Figure [](#fig-ch33-image) shows the image the checks are run on.

```{.figure #fig-ch33-image src="book/figures/plots/ch33/image.py" caption="The image at the end of the chain, from the run's own image.npy: the phantom reconstructed with the C++ projector, and its profiles through the center. The edge is where it should be and the inside is flat within the noise." alt="Left, a reconstructed disc of about 80 mm radius, grainy, with a dotted circle at 80 mm. Right, horizontal and vertical profiles through the center over 8 mm bands, scaled to the mean inside 60 mm: both rise at minus 80 mm, stay around 1 with noise up to about 2, and fall at plus 80 mm." width="100%" inputs="measurements/ch33/e2e/image.npy"}
```

```{.python include="tools/e2e.py" snippet="image"}
```

What should an image check check? Not pixels against a stored image: that is a golden file again,
and it changes with every improvement of the reconstruction. Not the noise, which depends more on
the counts and iterations than on the chain. The two checks (SRS-SYS-008, by demonstration) ask
whether the image shows what was put in the scanner:

- **Size.** The activity's radius at half its level is within 2 mm of 80 mm. Measured: 80.25 mm. A
  geometry error anywhere in the chain (a crystal map, a ring radius, a line binned at the wrong
  angle) moves the edge.
- **Flatness.** The mean of the disc within 24 mm of the center is within 10% of the mean of the
  ring from 24 to 48 mm. Measured: 1.042. Without the attenuation correction the same data give
  0.86: the center of a water cylinder comes out low, because its photons cross more water. A chain
  that skipped the correction, or used the wrong map, fails.

The second check's first version was the pixels' coefficient of variation. It came out at 0.54 and
failed, not because the chain was wrong, but because a 2 s acquisition has few counts per pixel, and
pixel noise measures counts. A check must measure the property it names. The flatness ratio averages
thousands of pixels and measures the correction; the noise stays in the result for information
(`block_cv`, 0.20 for 8 mm blocks).

Before choosing the limits, `measurements/ch33/flatness.py` reconstructed five seeds with and
without the attenuation correction. With it the radius ranges from 80.18 to 80.48 mm and the ratio
from 0.937 to 1.042; without it, 82.64 to 82.76 mm and 0.756 to 0.861. The limits sit between the
two populations with a margin on both sides. A limit from one run is a guess; a limit from the
spread of runs that should pass and runs that should fail is a measurement. The run itself uses one
fixed seed, so its numbers repeat for the same code, and a change in them is a change in the code.

Figure [](#fig-ch33-flatness) shows the two populations and the limits.

```{.figure #fig-ch33-flatness src="book/figures/plots/ch33/flatness.py" caption="The end-to-end image checks over five seeds, with and without attenuation correction. The limits (shaded) sit between the two populations with a margin on both sides." alt="Left: radius at half level for seeds 33 to 37, near 80.2 to 80.5 mm with correction and 82.6 to 82.8 without, against a shaded band from 78 to 82. Right: center over periphery, 0.94 to 1.04 with correction and 0.76 to 0.86 without, against a shaded band from 0.9 to 1.1." width="100%" inputs="measurements/ch33/flatness.txt"}
```

### Two speeds

The whole run takes about a minute on the release build: 15 s for the phantom's reference, 15 s for
its acquisition, about 2 s each for the QC report and the reconstruction with the C++ projector. The
release checks run it in part 3, with the image, and keep its result as evidence (`e2e/e2e.json`).
On every change, the test `system.e2e` runs a short version: 0.5 s acquisitions at 2 MBq on the
clean and the damaged link, without the image, in about 35 s in the debug build. It cannot judge the
image, but it catches every accounting or reference defect within a day of its commit, not at the
next release.

::: box-mistakes
- **Comparing a chain's output only for plausibility.** Rates within chance of the prediction
  pass a chain that loses one coincidence in ten thousand. Compute the exact expected output where
  the system is deterministic.
- **A reference that does not model a stage.** The first comparison differed in 10 of 13,126
  prompts because the reference skipped the link's rounding. Model the stage, preferably with its
  own code, rather than loosening the comparison.
- **Comparing a damaged run with the reference.** A lost single can add a coincidence. Check the
  account and the integrity verdict instead.
- **Equations that cannot fail.** Change each counter by one and show that an equation catches it.
- **An image check that measures noise.** A pixel's coefficient of variation measures the counts.
  Check what the chain must get right: size, flatness, position.
- **Limits from one run.** Measure the spread of runs that should pass and runs that should fail,
  then put the limit between them.
- **Waiting with a sleep.** Wait for the condition (the datagrams the sender sent), with a
  timeout.
:::

## What 1.0 must show: an acceptance specification

The chain test answers "does the whole thing work?" for one run. A release asks more: does this
version meet everything we said it must? Until this chapter MiniDAQ answered in prose. The 0.7.0
release record gives the performance results beside SRS-PERF-020 and SRS-PERF-021, with ratios
worked out by whoever wrote it. The development plan's list of verifications (SDP section 6) names
what must run, not what each result must show. A reviewer could check that every verification ran.
Whether each met its target was a judgment made over a page of benchmark output, and nothing kept it
the same between releases.

The acceptance specification, `docs/regulatory/verification/acceptance.json`, writes the judgment
down. Each criterion names the product-level property it accepts, the requirements it demonstrates,
the target in words, the evidence file in the release checks' output, the part that produces it, and
the rule that reads it:

| Criterion | What | Requirements | Target |
|---|---|---|---|
| ACC-01 | pipeline throughput, hardened | SRS-PERF-020 | median of 5 at least 20 M singles/s |
| ACC-02 | list-mode writer, fsync at close | SRS-PERF-021 | slowest of 3 at least 3 M coinc./s |
| ACC-03 | a long acquisition | SRS-SYS-003 | 100 min at 1 M singles/s, no loss, complete |
| ACC-04 | end-to-end latency | SRS-PERF-022 | p99 at most 10 ms in 99% of 10 s intervals |
| ACC-05 | the chain end to end | SRS-SYS-006, 007, SRS-ANA-005 | all checks pass, records equal |
| ACC-06 | the image | SRS-SYS-008 | radius and flatness within their limits |
| ACC-07 | the system test plan | SRS-SYS-001, 002, 004, 005 | every case passed, none skipped |
| ACC-08 | every release verification | (process) | all five parts passed |
| ACC-09 | trace, risk, anomalies, freeze | (process) | the four checks pass on the candidate |
| ACC-10 | latency against the previous release | SRS-PERF-022 | not more slow intervals, Fisher's test |

ACC-04 needed a requirement that did not exist. The soak has measured end-to-end latency since
Chapter 19, and every release record quoted it, but no requirement said what it must be. A target
without a requirement is a number someone liked. SRS-PERF-022 now states it: at most 10 ms for the
99th percentile of every 10 s interval at 1 M singles/s, about twice the 4.42 ms measured at 0.7.0.

The rule then changed three times, each through change control:

- **Every interval became 99% of them, before 1.0.0.** Releases 0.8.0 and 0.9.0 each had intervals
  above the limit with no code change, and the previous release's programs did the same on the same
  day; both releases needed a deviation. The new rule lets one of the soak's 180 intervals be above,
  and the soak records each interval's steal time, so a peak can be told from a busy host. Applied
  to the recorded evidence, it passes 0.7.0 and 0.9.0 and still fails 0.8.0, whose soak had 15
  intervals above. A rule changed to hide a failure would pass all three.
- **The soak grew to 100 minutes, at 2.1.0.** With the per-second measure beside it, 2 of 1,740
  intervals had a peak, at most 0.36% at 95% confidence, and a 30-minute soak would fail a release
  at that rate up to 14% of the time. Six of the 600 intervals may now be above
  (`measurements/mdq-pr-064/`). Exercise 33.4 computes such chances.
- **The comparison changed, at 2.3.0.** On 2.2.0's release day the candidate had 8 and then 11 of
  600 intervals above the limit. The 2.1.0 programs, soaked that evening on the same machine, had 6,
  twice their count at their own release. One soak of the candidate alone cannot tell a busy machine
  from a slower program.

Records: CR-0020, CR-0025, CR-0035, MDQ-PR-096, CR-0038.

So the soak now runs the previous release's programs, built from its tag, and the candidate's in
turn, in blocks of 20 minutes (A B, B A, A B, ...), as Chapter 20's regression gate runs the
benchmarks; a slow spell of the host falls on both. Two verdicts come out and stay apart. ACC-04 is
still absolute: the candidate's share of slow intervals against SRS-PERF-022. ACC-10 asks only
whether the candidate has more slow intervals than the previous release beside it, by Fisher's exact
test, one-sided at 5%. Passing ACC-10 never meets the requirement; it says where a failure of ACC-04
lies. The first such soak gave 2.2.0's programs 2 of 600 and the candidate 5, both within the limit
(`measurements/cr-0038/`). It also showed the comparison's limit: at so low a rate the test had a 9%
chance of finding a candidate twice as slow. The record states that power beside the verdict,
because a test that could not have failed proves little by passing.

The 2.3.0 release soak showed the test's other limit. The candidate had 8 slow intervals and 2.2.0's
programs 10 (p = 0.76, power 51%), but five of the candidate's eight fell in its first twenty-minute
block. Fisher's test counts intervals as independent draws, but slow intervals come in spells, like
a busy host's. The five blocks are then nearer five observations than six hundred, and the stated
power is an upper bound. Read the counts block by block beside the test (5 against 2, 0 against 2, 1
against 3, 2 against 1, 0 against 2): a pattern the blocks do not show is not one to trust the test
to find.

`tools/acceptance.py` (TL-41) evaluates the specification from one output directory of the release
checks. Each rule reads one kind of evidence and returns whether the target is met and what was
found:

```{.python include="tools/acceptance.py" snippet="rules"}
```

The rules are small on purpose. Each parses an evidence file the release checks already write, so
the specification adds no measurement, only a reading of existing ones that is the same at every
release. The verdict around them matters more:

```{.python include="tools/acceptance.py" snippet="verdict"}
```

There are four verdicts, and only one counts:

- **PASS**: the evidence exists, is of the candidate commit, and meets the target.
- **FAIL**: the evidence exists and is of the candidate, and does not meet the target.
- **MISSING**: the evidence does not exist or cannot be read. A crashed benchmark, a skipped soak,
  a truncated JSON file: none is a pass, and none is an exception that stops the report either. The
  report names what is missing.
- **STALE**: the evidence exists but comes from another commit, or from a working tree with changes.
  Every part of the release checks records its commit (`commit.txt`, `commit-part-N.txt`), and the
  end-to-end result records its own, with `-dirty` for a changed tree. Last week's benchmark says
  nothing about this commit, whatever its value. A short and a full form of one commit match, but a
  prefix under seven characters names no commit and matches nothing.

The order matters. Freshness is checked before the target: evidence of another commit is STALE even
when its value would fail, because a FAIL sends a reader hunting for a regression the candidate may
not have. And the candidate is accepted only when every criterion passes. "No criterion failed" is
the wrong question, because MISSING and STALE are absences of evidence, not evidence of success.
Exercise 33.2 builds the same verdicts on a simpler evidence format and meets subtler ways to get
them wrong: a NaN that passes a negated comparison, a `true` that Python counts as the number 1.

The tool's first run was against release 0.7.0's evidence, as if that release had been judged by the
specification (`measurements/ch33/acceptance-0.7.0.md`). Six criteria pass, the chain's two are
MISSING (the end-to-end run did not exist), and the repository criterion is STALE (the repository
has moved past the release's commit). That is the right answer for 0.7.0, and the one the
specification exists to give: a release cannot be accepted on evidence it does not have.

The targets are book-level numbers, and the specification says so. A manufacturer's acceptance
criteria come from the scanner's system requirements and design validation, decided by people who
know the clinical need (assumption: confirm with team). The software team owns the mechanism: each
criterion written down with its requirements and evidence, a tool that reads the evidence the same
way every time, and nothing that passes by being absent.

Figure [](#fig-ch33-acceptance) shows the specification's verdicts from the first candidate to 1.0.0.

```{.figure #fig-ch33-acceptance src="book/figures/plots/ch33/acceptance.py" caption="The acceptance specification's verdicts at each release candidate, from the acceptance records. Releases 0.8.0 to 1.0.0 were made with ACC-04 failing under an approved deviation in their release records (Chapter 34), not as a pass." alt="A grid of nine criteria by four releases. ACC-01 to ACC-03 and ACC-07 pass in all four. ACC-04 end-to-end latency passes in 0.7.0 and fails in 0.8.0, 0.9.0 and 1.0.0. ACC-05 and ACC-06 are missing in 0.7.0 and pass after. ACC-08 release checks pass in 0.7.0, fail in 0.8.0 and 0.9.0, and pass in 1.0.0. ACC-09 is stale in 0.7.0 and passes after." width="75%" inputs="measurements/ch33/acceptance-0.7.0.md measurements/release-0.8.0/acceptance.md measurements/release-0.9.0/acceptance.md measurements/release-1.0.0/acceptance.md"}
```

## The requirements freeze

The acceptance specification judges a release against its requirements, so it is only as stable as
they are. A requirement verified at one release and edited at the next, a limit lowered by one word
in a large table, a requirement deleted with its code: each makes an earlier verification refer to
text that no longer exists, and none fails a test.

A freeze is the rule that, from a given point, a requirement changes only through change control.
MiniDAQ's freeze is a baseline of digests, `docs/regulatory/srs-baseline.json`, taken from SRS
version 21 at release 0.7.0 (retaken from version 23 at 0.8.0), and a check that compares the SRS
with it on every change:

```{.python include="tools/req_baseline.py" snippet="digest"}
```

The digest covers the text, the item and the method, with runs of white space made one space.
Rewrapping or padding a table changes nothing. Changing a word, a number, the implementing item or
the verifying method changes the digest. A digest keeps the baseline small and the comparison exact,
and the old text is not lost: the baseline's name gives its release, and version control has that
release's SRS.

```{.python include="tools/req_baseline.py" snippet="check"}
```

Every requirement added, changed or removed since the baseline must be named by an approved or
implemented change request. A proposed request is an intention and a rejected one a decision against
the change; neither authorizes it. The test `docs.baseline` runs the check on every change. This
chapter's additions (SRS-SIM-024, SRS-SYS-006 to SRS-SYS-008 and SRS-PERF-022, in SRS version 22)
pass because CR-0020 names them; a sixth requirement added without a request would fail.

A request "names" a requirement when its ID appears in its text. The rule is deliberately simple,
and has a hole Exercise 33.3 asks about: a request saying "SRS-SYS-001 does not change" names
SRS-SYS-001. Closing it without parsing English needs a structured field in the request (a table of
requirements marked "added", "changed" or "withdrawn"), or the digest the request expects after the
change. MiniDAQ keeps the simple rule and relies on the change control review to read the request; a
team with many requests a week might not.

The rule had a second hole, which the release of 1.0.0 found (MDQ-PR-063): a request accepted long
ago still named its requirements. CR-0020 named SRS-PERF-022 when it added it, so when CR-0025 later
changed its text, the check passed while CR-0025 was still only proposed. A baseline now lists the
requests already accepted when it was taken, and the check counts only the others. A request
authorizes the change it describes once, not every later change to the same requirement.

A person retakes the baseline at a release, after reviewing every difference
(`tools/req_baseline.py --write NAME`). A tool that retook it whenever the check failed would turn
the freeze into a record of whatever was written last. Retaking it is a listed release step, never
the way to make `docs.baseline` pass.

## The release record gains a report

Two smaller changes make the release checks feed the specification directly. `release_checks.sh` now
writes every result into `release-checks.txt` as it runs, one section per part (`## part 3`), ending
with "all release checks passed (part 3)" or the list of failures. Until 0.7.0 that file was
collated by hand from four terminal outputs, a step done slightly differently at every release. A
rerun of a part appends a new section, and ACC-08's rule reads each part's last section, so a failed
run followed by a passing one counts as passing, and the reverse as failing. Part 3 also runs the
end-to-end run, and part 4's last line now says what to do next: run `tools/acceptance.py OUT` and
keep its report as item 7 of the release record (SDP version 12, section 8).

## What this leaves out

A chain test on a simulator is not a test of a scanner: real system verification uses the real
detectors, electronics and computer with NEMA NU 2 phantoms, and design validation asks whether the
product meets its users' needs, which no software test answers. Chapter 30's contrast, resolution
and quantitative accuracy are not acceptance criteria here; adding one is a change of the
specification, with limits chosen from measured spreads. The reference shares the sorter with the
server, a limit the decision record states and the sorter's own tests cover.

::: box-regulated
- **System testing.** IEC 62304 expects software system testing against the software requirements,
  with the results recorded, and the evaluation of anomalies found (clause 5.7; how your team
  records it is an assumption: confirm with team). The end-to-end run is MiniDAQ's software system
  test of the whole chain; its result file names every check, its equation and its values, and it is
  kept as release evidence.
- **Release.** The standard expects the verification to be complete and evaluated, known residual
  anomalies documented, and the released version identified before release (clause 5.8). The
  acceptance report shows, criterion by criterion, that the evidence of this commit meets its
  target, and the problem reports list the known anomalies.
- **Configuration management of requirements.** A requirement that has been verified is a
  configuration item; a change to it is a change request with an impact analysis. The baseline
  and `docs.baseline` enforce that, and the baseline is retaken only in the release review.
- **Acceptance criteria are not the team's choice.** The targets in `acceptance.json` are
  book-level; a manufacturer derives them from the system requirements and design validation
  (assumption: confirm with team). Changes to the specification go through change control like the
  SRS.
- **Records.** CR-0020 (the change), ADR 0028 (the decisions and the options not taken), MDQ-PR-055
  (the defect the chain found), TL-40 to TL-42 (the new tools), the SRS version 22, the
  development plan version 12, the threat model version 8 (reviewed: no new element of the running
  system).
:::

::: box-askteam
1. Is there a test that runs the whole chain, from the detectors' data to an image, with the
   programs that ship? How long does it take, and when does it run?
2. What is the chain's output compared with: plausibility, a stored golden file, or an independent
   reference? What does the reference share with the system it checks?
3. Do the counters of each stage add up between stages? Has anyone checked that an off-by-one in a
   counter would be noticed?
4. Where are the acceptance criteria of a release written, and who sets the targets? Is the
   evidence of each criterion checked to be of the release's commit?
5. When were the requirements last frozen, and what stops a verified requirement from being
   edited?
6. Which numbers in our summaries and displays are compared with another program's numbers?
:::

## Exercises {.unnumbered}

**Exercise 33.1 (E): Counts that add up.** *Goal:* write the sorter's conservation equations as a
function that names every equation that does not hold, from its counters and the coincidences it
wrote. *Time:* 60 minutes. The starter, the acceptance tests and the hints are in
`exercises/ch33/e1_counts_add_up/`.

**Exercise 33.2 (M): An acceptance verdict that cannot be fooled.** *Goal:* give each criterion a
verdict (PASS, FAIL, MISSING, STALE) from a JSON evidence file, and accept a candidate only when
every criterion passes. *Time:* 2 hours. The starter, the acceptance tests and the hints are in
`exercises/ch33/e2_acceptance_verdict/`.

**Exercise 33.3 (M): A requirements freeze that sees every change, and only changes.** *Goal:*
compare an SRS with its frozen baseline and list every difference that no approved or implemented
change request names. *Time:* 2 hours. The starter, the acceptance tests and the hints are in
`exercises/ch33/e3_requirements_freeze/`.

**Exercise 33.4 (M): What a soak's intervals above the limit show.** *Goal:* bound the fraction of
intervals above the latency limit with exact binomial bounds, and give a verdict that says when a
soak was too short to tell. *Time:* 1 hour. The starter, the acceptance tests and the hints are in
`exercises/ch33/e4_soak_verdict/`.

**Exercise 33.5 (A): Audit an agent's count checks.** *Goal:* an agent wrote the two checks that
make the end-to-end run's counts add up, the singles recorded and the sorter's partition of them;
its tests pass, and both checks pass on this chapter's three runs. Decide whether a damaged run
could pass them, or a good run fail them. *Time:* 45 minutes. The starter, the acceptance tests and
the hints are in `exercises/ch33/audit-run-counts/`.

## MiniDAQ milestone: MiniDAQ 1.0, end to end {.unnumbered}

::: box-milestone
**Goal.** The chain runs end to end on every change and at every release; the server's records
equal the offline reference's over a clean link; every count balances between the stages; the
acceptance of a release is a report that a tool computes from its evidence; and the requirements
are frozen against a baseline. **Start:** tag `ch32`. **End:** tag `ch33`.
:::

1. Write change request CR-0020 and ADR 0028; add SRS-SIM-024, SRS-SYS-006 to SRS-SYS-008 and
   SRS-PERF-022 (SRS version 22); add TL-40 to TL-42 to the tool list; update the development plan
   (version 12: the end-to-end run and the requirements freeze in section 6, the acceptance report
   in section 8) and review the threat model (version 8).
2. Add `quantize_as_on_link` to the item `sim`, the option `--link` to `minidaq_sim` and its unit
   tests; fix MDQ-PR-055 and record it.
3. Add `tools/e2e.py` and `tools/test_e2e.py` (the test `system.e2e`); run it on the release build
   with a clean and a damaged link, and keep the results in `measurements/ch33/`, with the image
   checks over five seeds.
4. Add `docs/regulatory/verification/acceptance.json`, `tools/acceptance.py` and its tests; make
   `release_checks.sh` write `release-checks.txt` and run the end-to-end run in part 3; evaluate
   the specification against the evidence of release 0.7.0.
5. Add `docs/regulatory/srs-baseline.json` from SRS version 21, `tools/req_baseline.py`, its tests
   and the test `docs.baseline`.
6. Add Exercises 33.1 to 33.4.

**Definition of done.** `ci/run_all.sh` is green on all six presets; `system.e2e`,
`tools.acceptance`, `tools.req_baseline` and `docs.baseline` pass; `tools/e2e.py` passes on the
release build with both links; the trace matrix shows the five new requirements verified; the
acceptance report of 0.7.0's evidence gives six passes, two missing and one stale; every starter of
the chapter fails. Tag `ch33`.

## Summary {.unnumbered}

- A chain test runs the shipped programs in order and checks what passes between them; it finds the
  defects between stages (units, counts, configuration, names) that stage tests cannot see.
- The server's records equal an offline reference record for record, once the reference models the
  link with the server's own decoder.
- Conservation equations over existing counters close the account from first packet to last record
  binned, and every counter off by one fails one of them.
- A damaged link is checked by accounting and the integrity verdict, not the reference.
- The image is checked for size and flatness, with limits placed between runs that should pass and
  runs that should fail.
- `acceptance.json` and `tools/acceptance.py` judge a release as PASS, FAIL, MISSING or STALE, and
  accept only when every criterion passes.
- The requirements are frozen against a baseline of digests; only an approved or implemented change
  request can change one.

## Further reading {.unnumbered}

- IEC 62304:2006+A1:2015, *Medical device software: Software life cycle processes*, the clauses on
  software system testing, software release and configuration management.
- U.S. Food and Drug Administration, *General Principles of Software Validation; Final Guidance
  for Industry and FDA Staff*, 2002, on verification, validation and the evidence a release needs.
- NEMA NU 2-2018, *Performance Measurements of Positron Emission Tomographs*, for the phantoms and
  procedures a real PET system verification uses.
- T. Winters, T. Manshreck and H. Wright, *Software Engineering at Google*, O'Reilly, 2020, the
  chapters on test sizes and on larger tests.

