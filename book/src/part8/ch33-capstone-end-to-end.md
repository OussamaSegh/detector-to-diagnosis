# Capstone: MiniDAQ 1.0, end to end {#ch33}

::: box-why
A week before a release, the software lead asks how we know the whole thing works. The answers come
stage by stage, down to the 34 system test cases. Then a physicist asks whether a phantom's singles
reach the image, and nobody can answer: no test had put the stages in a row. This chapter runs the
shipped programs from simulated decays to an image, checks every count between stages against an
independent computation, and writes down, in a form a tool can check, what MiniDAQ must show before
1.0.
:::

**Before you start.** Chapter 9 (the readout link and its fault injection), Chapter 10 (the
coincidence sorter and its counters), Chapter 12 (the list mode), Chapter 19 (the system tests and
the soak), Chapter 20 (the release checks), Chapters 26 to 28 (calibration, corrections,
reconstruction) and Chapter 31 (the QC report). Reading: about 3 hours. Exercises: 6 hours.
Milestone: 6 hours. If time is short, do Exercise 33.2.

## What the stages' tests leave between them

Each stage's tests feed it made-up input: the link's tests encode and decode singles, the sorter's
(Chapter 10) push made-up singles, the system tests (Chapter 19) acquire from the server's synthetic
source, which has no link, and the reconstruction (Chapter 28) reads files `minidaq_sim` writes
directly. Each stops where one stage hands over to the next:

- **Units and quantization.** The simulator computes in double precision; the link carries time in
  units of 5 ps and energy in units of 0.5 keV.
- **Counts.** One stage's output count equalling the next one's input is a property of the pair.
- **Configuration.** The server and the offline tools each have an energy window, a coincidence
  window and a multiples policy, and nothing checks that they agree.
- **Names.** A quantity printed under the wrong name is invisible until another program's number
  sits next to it.

A chain test runs the real programs, files and socket in order and checks what passes between them.
The stages' tests still find a defect in milliseconds; the chain test finds the defects between
stages.

## An offline reference of the same singles

A chain test needs something to compare the output with. Of Chapter 19's two kinds, plausibility
(the statistical golden test) misses a stage that loses one coincidence in ten thousand or shifts a
time by 5 ps, and a stored golden file records whatever the chain did that day, defects included,
and must be regenerated after every intended change.

The third kind is an offline reference, computed independently from the same input. `minidaq_sim`
can sort its own singles with the server's `CoincidenceSorter`, and `minidaq_send`, given the same
seed, sends the same singles over UDP. If the server receives every packet, its files must hold
exactly the reference's coincidences (SRS-SYS-006), with equal hashes.

The first comparison disagreed: over 0.5 s at 2 MBq, 10 of the reference's 13,126 prompts were not
the server's. The link rounds energies to 0.5 keV and the reference had not, so a single at 434.8
keV, outside a window starting at 435 keV, became 435.0 keV on the link and was inside.

A tolerance would throw the comparison's value away. Instead the reference models the link:
`minidaq_sim --link 1` applies `quantize_as_on_link` before the sorter:

```{.cpp include="minidaq/include/minidaq/sim/readout_link.hpp" snippet="as_on_link"}
```

It encodes each single into its MDQ-P1 word and decodes it with the server's own `StreamDecoder`, so
the reference gets the link's rounding, its 5 ps time and the 38-bit counter's wrap every 1.374 s by
construction, with no second implementation to get wrong. The unit tests (SRS-SIM-024) check a wrap,
the truth fields and the refusal of a crystal outside the scanner.

With the link modeled, the records are identical in every run of the chapter, with equal SHA-256
digests:

- the daily QC acquisition: a point source, 912,139 singles, 135,972 prompts and 338 delayed
  coincidences;
- the phantom acquisition: 4,466,628 singles, 134,605 prompts and 6,453 delayed.

Figure [](#fig-ch33-chain) shows the two paths and where they meet.

```{.figure #fig-ch33-chain src="book/figures/tikz/ch33/chain.tex" caption="The end-to-end run. The simulator's singles go through the link and the server, and separately through an offline reference of the same stages; the records must be equal, and every count must balance between each pair of stages." alt="A row of boxes: minidaq_sim, the UDP link with optional damage, minidaq_server decoding, sorting and writing, list-mode files and run record, then sinograms with an OSEM image and the daily QC report. Sigma equals sigma marks between the stages. Below, an offline reference of the same stages fed by the simulator, joined to the files by an arrow labelled SHA-256 of the records equal." width="100%"}
```

The reference has one weakness, stated in ADR 0028: both sides use the same sorter class, so a
defect in `CoincidenceSorter` is invisible to it. That is acceptable only because the sorter has
independent checks (Chapter 10).

## Every count, between every pair of stages

Equality with the reference does not locate a difference, and a damaged link has no reference. So
the chain test's second part is accounting: equations between the counters the stages already report
(SRS-SYS-007). Three of them, from `accounting` in `tools/e2e.py`, which holds all eleven:

```{.python include="tools/e2e.py" from="out.append(check(\"decoder: every word delivered" to="\"prompts + geometry rejected = pair windows\"))"}
```

A **hand-over** equation says two stages agree, such as the sorter's singles in against the
decoder's words delivered, less invalid ones. A **partition** equation says a stage lost nothing
inside itself: every single entering the sorter is in Chapter 10's partition, and every record the
binning read was binned or set aside for a named reason. Together they close the account from the
first packet sent to the last record binned.

Figure [](#fig-ch33-accounting) draws the account of the phantom run.

```{.figure #fig-ch33-accounting src="book/figures/plots/ch33/accounting.py" caption="Every count of the phantom acquisition, from the run's e2e.json. Each bar is a total split into the parts an equation says it must be made of; the parts too small to label are listed below." alt="Five horizontal bars, each split to 100%. Singles sent, 4,466,628, all delivered. Singles at the sorter: 2,456,782 energy rejected, 1,737,361 alone, 269,672 in pair windows, 2,813 in multiples. Pair windows, 134,836: 134,605 prompts and 231 rejected by geometry. Coincidences written, 141,058: prompts and 6,453 delayed. Sinogram: 132,417 binned prompts, 3,948 binned delayeds, 4,693 outside the field of view." width="100%" inputs="measurements/ch33/e2e/e2e.json"}
```

An equation that always holds looks like one that can never fail, so
`Accounting.test_every_counter_off_by_one_fails_a_check` changes each counter by plus and minus one
and requires some equation to fail. The test had its own gap (MDQ-PR-059): the sorter equation and
the test's counters both left out the out-of-order singles. Exercise 33.1 shows the one sorter
counter no equation can pin down.

### What the accounting found

The first end-to-end run failed one check: `minidaq_sim` printed "445,867 recorded singles" for a
run of which `minidaq_send`, from the same seed, sent 445,866. The simulator keeps the first single
at or after the run's end for the next call, and the line counted it. Only a second program's count
beside it showed the line named one quantity and printed another (MDQ-PR-055). A number under the
wrong name is a defect even when no data is wrong, because people read summary lines.

### A damaged link

With `--loss`, `--reorder` and `--duplicate`, `minidaq_send` damages the stream like Chapter 9's
fault injection. The reference comparison is then skipped: losing one single of a three-single
multiple, which `kill_all` discards, leaves a pair.

A damaged run must still balance, every packet delivered or counted lost, and be marked incomplete
with the loss named (the control of hazard H-01, Chapter 15). In the measured damaged run (0.2% of packets lost,
0.2% reordered, 0.2% duplicated), 909,591 of the QC acquisition's 912,139 singles reached the
sorter, every one accounted for, and both runs reported themselves incomplete.

## The run, from decays to an image

`tools/e2e.py` (TL-40) runs two acquisitions:

- the daily QC acquisition, a point source of 1 MBq for 2 s, whose list mode goes to Chapter 31's
  QC report;
- the end-to-end phantom, an 80 mm radius active cylinder at 5 MBq inside 90 mm of water, whose list
  mode is binned into sinograms, corrected and reconstructed.

Each has the same structure; the middle of `acquire` in `tools/e2e.py` is:

```{.python include="tools/e2e.py" from="run(apps / \"minidaq_sim\", *common" to="times[\"acquisition\"] = time.monotonic() - t"}
```

The reference runs first. The server is started as the system tests start it and receives the
singles over UDP at detector speed; the test waits for the datagrams it expects, not a sleep. Every
number in `e2e.md` names its equation: "4466628 / 4466628" next to "sorter singles in = words
delivered - invalid words", not a bare "pass".

### The image at the end of the chain

The phantom's sinograms go through Part VI's corrections and OSEM with 4 iterations of 8 subsets on
2 mm pixels. Figure [](#fig-ch33-image) shows the image the checks are run on, and
`reconstruct` in `tools/e2e.py` measures it:

```{.figure #fig-ch33-image src="book/figures/plots/ch33/image.py" caption="The image at the end of the chain, from the run's own image.npy: the phantom reconstructed with the C++ projector, and its profiles through the center. The edge is where it should be and the inside is flat within the noise." alt="Left, a reconstructed disc of about 80 mm radius, grainy, with a dotted circle at 80 mm. Right, horizontal and vertical profiles through the center over 8 mm bands, scaled to the mean inside 60 mm: both rise at minus 80 mm, stay around 1 with noise up to about 2, and fall at plus 80 mm." width="100%" inputs="measurements/ch33/e2e/image.npy"}
```

```{.python include="tools/e2e.py" from="plateau = img[radius < 0.6 * ACTIVE_RADIUS_MM]" to="ratio = float("}
```

An image check should neither compare pixels with a stored image nor measure the noise, which
depends on counts more than on the chain. The two checks (SRS-SYS-008, by demonstration) ask whether
the image shows what was put in the scanner:

- **Size.** The radius at half level is within 2 mm of 80 mm. Measured: 80.25 mm. Any geometry
  error in the chain moves the edge.
- **Flatness.** The mean within 24 mm of the center is within 10% of the mean from 24 to 48 mm.
  Measured: 1.042. Without the attenuation correction the same data give 0.86.

The second check's first version was the pixels' coefficient of variation: 0.54, a failure, because
a 2 s acquisition has few counts per pixel. A check must measure the property it names; the noise
stays in the result for information (`block_cv`, 0.20 for 8 mm blocks).

Before choosing the limits, `measurements/ch33/flatness.py` reconstructed five seeds with and
without the correction: with it the radius ranges from 80.18 to 80.48 mm and the ratio from 0.937 to
1.042, without it 82.64 to 82.76 mm and 0.756 to 0.861. The limits sit between the two populations;
a limit from one run is a guess. The run uses one fixed seed, so a change in its numbers is a change
in the code. Figure [](#fig-ch33-flatness) shows the populations and the limits.

```{.figure #fig-ch33-flatness src="book/figures/plots/ch33/flatness.py" caption="The end-to-end image checks over five seeds, with and without attenuation correction. The limits (shaded) sit between the two populations with a margin on both sides." alt="Left: radius at half level for seeds 33 to 37, near 80.2 to 80.5 mm with correction and 82.6 to 82.8 without, against a shaded band from 78 to 82. Right: center over periphery, 0.94 to 1.04 with correction and 0.76 to 0.86 without, against a shaded band from 0.9 to 1.1." width="100%" inputs="measurements/ch33/flatness.txt"}
```

### Two speeds

The whole run takes about a minute on the release build: 15 s for the phantom's reference, 15 s for
its acquisition, about 2 s each for the QC report and the reconstruction. The release checks run it
in part 3 and keep `e2e/e2e.json`. On every change, `system.e2e` runs 0.5 s acquisitions at 2 MBq on
both links, without the image, in about 35 s in the debug build.

::: box-mistakes
- **Configuring the chain test differently from the product.** A window or policy set only in the
  test hides the disagreement the chain test exists to find. Read the product's configuration.
:::

## What 1.0 must show: an acceptance specification

A release asks more: does this version meet everything we said it must? The development plan (SDP
section 6) named what must run, not what each result must show, and each target was judged over a
page of benchmark output.

The acceptance specification, `docs/regulatory/verification/acceptance.json`, writes the judgment
down: each criterion names its property, requirements, target, evidence file, the part that produces
it, and the rule that reads it:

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

ACC-04 needed a requirement: the soak had measured latency since Chapter 19, but a target without a
requirement is a number someone liked. SRS-PERF-022 states it: at most 10 ms for the 99th percentile
of every 10 s interval at 1 M singles/s, about twice the 4.42 ms measured at 0.7.0. The rule then
changed three times, each through change control:

- **Every interval became 99% of them, before 1.0.0.** Releases 0.8.0 and 0.9.0 had intervals above
  the limit with no code change, each needing a deviation. The new rule lets one of 180 intervals be
  above, and the soak records each interval's steal time. It still fails 0.8.0, which had 15 above,
  and passes 0.7.0 and 0.9.0; a rule changed to hide a failure would pass all three.
- **The soak grew to 100 minutes, at 2.1.0.** 2 of 1,740 intervals had a peak, at most 0.36% at 95%
  confidence, a rate at which a 30-minute soak would fail a release up to 14% of the time. Six of
  the 600 intervals may now be above (`measurements/mdq-pr-064/`; Exercise 33.4).
- **The comparison changed, at 2.3.0.** On 2.2.0's release day the candidate had 8 and then 11 of
  600 intervals above; the 2.1.0 programs, soaked that evening on the same machine, had 6, twice
  their count at their own release. One soak alone cannot tell a busy machine from a slower program.

Records: CR-0020, CR-0025, CR-0035, MDQ-PR-096, CR-0038.

So the soak now runs the previous release's programs and the candidate's in turn, in blocks of 20
minutes (A B, B A, A B, ...), as Chapter 20's regression gate does, and a slow spell of the host
falls on both. ACC-04 stays absolute, against SRS-PERF-022; ACC-10 asks only whether the candidate
has more slow intervals than the previous release, by Fisher's exact test, one-sided at 5%. The
first such soak gave 2.2.0's programs 2 of 600 and the candidate 5 (`measurements/cr-0038/`); at so
low a rate the test had a 9% chance of finding a candidate twice as slow, and the record states that
power.

The 2.3.0 release soak showed another limit: the candidate had 8 slow intervals and 2.2.0's programs
10 (p = 0.76, power 51%), but five of the eight fell in its first block. Slow intervals come in
spells, so the power is an upper bound; read the counts block by block (5 against 2, 0 against 2, 1
against 3, 2 against 1, 0 against 2).

`tools/acceptance.py` (TL-41) evaluates the specification from one output directory of the release
checks; each rule reads one kind of evidence and returns whether the target is met and what was
found. The nine rules are in `RULES` in that file; the one for ACC-04 is:

```{.python include="tools/acceptance.py" from="def soak_latency(text, c):" to="highest {highest:g} ms\")"}
```

The rules are small on purpose, reading the same evidence files the same way at every release. The
verdict around them matters more; the part of `evaluate` that reads the evidence is:

```{.python include="tools/acceptance.py" from="path = out / c[\"evidence\"]" to="return \"MISSING\", f\"cannot read"}
```

There are four verdicts, and only one counts:

- **PASS**: the evidence exists, is of the candidate commit, and meets the target.
- **FAIL**: the evidence exists and is of the candidate, and does not meet the target.
- **MISSING**: the evidence does not exist or cannot be read, such as a crashed benchmark or a
  truncated JSON file.
- **STALE**: the evidence comes from another commit, or from a working tree with changes. Every part
  of the release checks records its commit (`commit.txt`, `commit-part-N.txt`); a prefix under seven
  characters matches nothing.

Freshness is checked before the target, because a FAIL on another commit's evidence sends a reader
hunting for a regression the candidate may not have. MISSING and STALE are absences of evidence, not
evidence of success. Exercise 33.2 meets subtler traps: a NaN that passes a negated comparison, a
`true` that Python counts as 1.

The tool's first run, on release 0.7.0's evidence (`measurements/ch33/acceptance-0.7.0.md`), gave
six passes, the chain's two MISSING and the repository criterion STALE: the right answer.

The targets are book-level numbers; a manufacturer's come from the system requirements and design
validation (assumption: confirm with team). The software team owns the mechanism: written criteria,
read the same way every time, with nothing passing by being absent.

Figure [](#fig-ch33-acceptance) shows the specification's verdicts from the first candidate to
1.0.0.

```{.figure #fig-ch33-acceptance src="book/figures/plots/ch33/acceptance.py" caption="The acceptance specification's verdicts at each release candidate, from the acceptance records. Releases 0.8.0 to 1.0.0 were made with ACC-04 failing under an approved deviation in their release records (Chapter 34), not as a pass." alt="A grid of nine criteria by four releases. ACC-01 to ACC-03 and ACC-07 pass in all four. ACC-04 end-to-end latency passes in 0.7.0 and fails in 0.8.0, 0.9.0 and 1.0.0. ACC-05 and ACC-06 are missing in 0.7.0 and pass after. ACC-08 release checks pass in 0.7.0, fail in 0.8.0 and 0.9.0, and pass in 1.0.0. ACC-09 is stale in 0.7.0 and passes after." width="75%" inputs="measurements/ch33/acceptance-0.7.0.md measurements/release-0.8.0/acceptance.md measurements/release-0.9.0/acceptance.md measurements/release-1.0.0/acceptance.md"}
```

## The requirements freeze

The acceptance specification is only as stable as the requirements: a requirement edited after it
was verified makes the verification refer to text that no longer exists, and fails no test.

A freeze is the rule that a requirement changes only through change control. MiniDAQ's is a baseline
of digests, `docs/regulatory/srs-baseline.json`, taken from SRS version 21 at release 0.7.0 (retaken
from version 23 at 0.8.0), checked against the SRS on every change:

```{.python include="tools/req_baseline.py" snippet="digest"}
```

The digest covers the text, the item and the method, with white space normalized, so rewrapping
changes nothing and changing a word does. Version control keeps the old text.

```{.python include="tools/req_baseline.py" snippet="check"}
```

Every requirement added, changed or removed since the baseline must be named by an approved or
implemented change request; `docs.baseline` runs the check on every change. This chapter's five new
requirements (SRS version 22) pass because CR-0020 names them.

A request "names" a requirement when its ID appears in its text, so "SRS-SYS-001 does not change"
names SRS-SYS-001 (Exercise 33.3); MiniDAQ keeps the simple rule and relies on the change control
review.

The release of 1.0.0 found a second hole (MDQ-PR-063): CR-0020 named SRS-PERF-022 when it added it,
so when CR-0025 later changed its text, the check passed while CR-0025 was only proposed. A baseline
now lists the requests already accepted when it was taken.

A person retakes the baseline at a release, after reviewing every difference
(`tools/req_baseline.py --write NAME`); a tool that retook it on failure would freeze nothing.

## The release record gains a report

`release_checks.sh` now writes every result into `release-checks.txt` as it runs, one section per
part (`## part 3`), ending with "all release checks passed (part 3)" or the failures; until 0.7.0
that file was collated by hand. ACC-08's rule reads each part's last section, so a rerun that passes
counts. The last part's last line says to run `tools/acceptance.py OUT` and keep its report as item 7 of
the release record (SDP version 12, section 8).

::: box-regulated
- **System testing.** IEC 62304 expects software system testing against the requirements, with
  results recorded and anomalies evaluated (clause 5.7; assumption: confirm with team how yours are
  recorded). The end-to-end run is MiniDAQ's system test of the whole chain, kept as release
  evidence.
- **Release.** Verification complete and evaluated, residual anomalies documented, the version
  identified (clause 5.8): the acceptance report and the problem reports show it.
- **Configuration management of requirements.** A verified requirement is a configuration item,
  changed only by a change request with an impact analysis; the baseline and `docs.baseline` enforce
  that.
- **Acceptance criteria are not the team's choice.** The targets in `acceptance.json` are
  book-level; a manufacturer derives them from the system requirements and design validation
  (assumption: confirm with team), and changes them through change control.
- **Records.** CR-0020 (the change), ADR 0028 (the decisions and the options not taken), MDQ-PR-055
  (the defect the chain found), TL-40 to TL-42 (the new tools), the SRS version 22, the
  development plan version 12, the threat model version 8 (reviewed: no new element of the running
  system).
:::

::: box-askteam
1. Does a test run the whole chain, detectors' data to image, with the shipped programs? How long,
   and when?
2. Is the chain's output compared with plausibility, a golden file, or an independent reference, and
   what does the reference share with the system?
3. Do the stages' counters add up between stages, and would an off-by-one be noticed?
4. Where are a release's acceptance criteria written, who sets the targets, and is each criterion's
   evidence checked to be of the release's commit?
5. What stops a verified requirement from being edited?
6. Which numbers in our summaries and displays are compared with another program's numbers?
:::

## Exercises {.unnumbered}

**Exercise 33.1 (E): Counts that add up.** *Goal:* write the sorter's conservation equations as a
function that names every equation that does not hold, from its counters and the coincidences it
wrote. *Time:* 60 minutes. Files:
`exercises/ch33/e1_counts_add_up/`.

**Exercise 33.2 (M): An acceptance verdict that cannot be fooled.** *Goal:* give each criterion a
verdict (PASS, FAIL, MISSING, STALE) from a JSON evidence file, and accept a candidate only when
every criterion passes. *Time:* 2 hours. Files:
`exercises/ch33/e2_acceptance_verdict/`.

**Exercise 33.3 (M): A requirements freeze that sees every change, and only changes.** *Goal:*
compare an SRS with its frozen baseline and list every difference that no approved or implemented
change request names. *Time:* 2 hours. Files:
`exercises/ch33/e3_requirements_freeze/`.

**Exercise 33.4 (M): What a soak's intervals above the limit show.** *Goal:* bound the fraction of
intervals above the latency limit with exact binomial bounds, and give a verdict that says when a
soak was too short to tell. *Time:* 1 hour. Files:
`exercises/ch33/e4_soak_verdict/`.

**Exercise 33.5 (A): Audit an agent's count checks.** *Goal:* an agent wrote the two checks that
make the end-to-end run's counts add up, the singles recorded and the sorter's partition of them;
its tests pass, and both checks pass on this chapter's three runs. Decide whether a damaged run
could pass them, or a good run fail them. *Time:* 45 minutes. Files:
`exercises/ch33/audit-run-counts/`.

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

- A chain test runs the shipped programs in order and finds the defects between stages.
- The server's records equal an offline reference that models the link with the server's own
  decoder; a damaged link is checked by accounting instead.
- Equations over existing counters close the account, and every counter off by one fails one.
- The image is checked for size and flatness, with limits between runs that should pass and fail.
- A release is accepted only when every criterion is PASS on this commit's evidence, against
  requirements frozen by a baseline of digests. A chain test on a simulator is not a test of a
  scanner: system verification uses real hardware with NEMA NU 2 phantoms, and adding one of Chapter
  30's image quality measures as a criterion is a change of the specification.

## Further reading {.unnumbered}

- IEC 62304:2006+A1:2015, *Medical device software: Software life cycle processes*, the clauses on
  software system testing, software release and configuration management.
- U.S. Food and Drug Administration, *General Principles of Software Validation; Final Guidance
  for Industry and FDA Staff*, 2002, on verification, validation and the evidence a release needs.
- NEMA NU 2-2018, *Performance Measurements of Positron Emission Tomographs*, for the phantoms and
  procedures a real PET system verification uses.
- T. Winters, T. Manshreck and H. Wright, *Software Engineering at Google*, O'Reilly, 2020, the
  chapters on test sizes and on larger tests.

