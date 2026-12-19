# Coincidence sorting algorithms {#ch10}

::: box-why
The coincidence sorter is the heart of the DAQ, and among the first things a DAQ engineer works
on. Every number the physicists and clinicians look at comes from the pairs the sorter keeps:
sensitivity, count-rate curves, randoms fractions and the image itself. Its few rules are each a
choice with measurable consequences. This chapter builds a streaming sorter, a merger for many
boards, and the validation that turns "the sorter works" into a measured statement.
:::

**A day in the life.** A physicist brings two count-rate curves of the same phantom: one sorted
by the DAQ, one by a collaborator's offline script. Below 10 MBq they agree. At 40 MBq the script
finds 6% more trues and 30% more randoms, though both claim a 4 ns window. You compare the pairs
on a short piece of list-mode data. Every difference is in windows with three or more singles:
the DAQ discards them, the script keeps every pair that passes the geometry cut. These are two
policies, and the randoms correction must match the one used. You record the policy in the
list-mode header and add a test for each.

**Before you start.** Chapter 3 (threads), Chapter 5 (benchmarks and profiling), Chapter 8 (the
physics of trues, scatters and randoms, the simulator and its truth counter) and Chapter 9 (time
stamps and board clocks). Reading: about 3.5 hours. Exercises: 12 to 16 hours. Milestone: 6 hours.

## The problem

### The intuition

A positron annihilates and sends two 511 keV photons in nearly opposite directions. Each
detected photon becomes a single: a time stamp, a crystal and an energy. The two singles of one
annihilation arrive within a few hundred picoseconds of each other, plus the detector's time
resolution. A coincidence sorter reads the time-ordered stream of singles and pairs those close
enough in time. Everything else is about the cases where "close enough" is ambiguous.

The sorter cannot tell Chapter 8's **trues**, **scatters** and **randoms** apart one by one: it
sees only times, crystals and energies. It applies rules that keep many trues and few of the
others, and estimates how many randoms it kept.

### What the sorter is given

The input is the singles of all boards, merged into one time-ordered stream (Chapter 9 built the
link from one board). Each single has passed the front end's threshold, but not yet the sorter's
energy window.

The rules are:

- A **coincidence window** τ: two singles are candidates if their times differ by at most τ.
  MiniDAQ uses 4 ns, inclusive: exactly 4,000 ps apart is a pair, 4,001 is not.
  (assumption: confirm with team the window your scanner uses; with a coincidence time
  resolution of a few hundred picoseconds, a few nanoseconds is typical.)
- An **energy window**, applied to each single first: 435 to 585 keV in MiniDAQ's default
  (assumption: confirm with team), 76 and 74 keV either side of the photopeak. Chapter 8's
  counter used 435 to 650 keV; the tighter upper edge also rejects pile-up (Chapter 11). A
  scattered photon has lost energy, so the window removes many scatters.
- A **geometry gate** on the pair. Two crystals in one module, or in neighboring sectors, cannot
  see a real annihilation inside the field of view, and a line of response outside the field of
  view is useless for the image.
- A **multiples policy** for windows with three or more singles.
- A **delayed window** that counts pairs which cannot be trues, as a randoms estimate.

The output is a stream of prompt coincidences (trues, scatters and randoms) and delayed
coincidences (randoms only). Reconstruction subtracts the randoms using the delayed counts or a
model of them (Chapter 27). Figure [](#fig-ch10-rules) shows the rules in the order they apply.

```{.figure #fig-ch10-rules src="book/figures/tikz/ch10/rules.tex" caption="The sorter's rules in the order they apply. Every rule removes pairs; the delayed branch applies the same gates to windows shifted by D and counts only randoms." alt="A flow from left to right: singles of all boards in time order pass the energy window (435 to 585 keV), the coincidence window (4 ns), the geometry gate (sectors and field of view) and the multiples policy, and leave as prompts, which are trues plus scatters plus randoms. A branch after the energy window goes through a delayed window with the same gates and leaves as delayed coincidences, an estimate of the randoms in the prompts." width="100%"}
```

### Why the stream must be in time order

A streaming sorter holds only the singles of the open windows. It decides a window is complete
when a single arrives too late to belong to it, which is correct only if nothing earlier can
still arrive. With singles in time order, the first single later than t + τ proves the window
opened at t complete. Out of order, no single proves anything, and the sorter would have to hold
the whole run. So the chapter's first question has a simple answer: put the singles in order
first, with a bounded buffer, then sort them in one pass. Figure [](#fig-ch10-order) shows the
proof, and what happens to a single that comes too late.

```{.figure #fig-ch10-order src="book/figures/tikz/ch10/order.tex" caption="Why order matters. The first single later than t + τ proves the window opened at t complete; a single that arrives after that is counted in `out_of_order` and dropped." alt="A time axis with singles as dots. A shaded window opened at time t is 4 ns wide and holds three singles. The first single after the window ends, marked in green, proves the window complete, and its singles are paired. A late single, drawn above the axis with a dashed arrow, arrives after the window closed and is counted in out_of_order and dropped." width="100%"}
```

A single that arrives out of order anyway, because a board is late, finds its windows closed.
MiniDAQ counts it in `out_of_order` and drops it. Reopening a window would make the output depend
on when data arrived rather than on the data. The merger's job is to make such singles rare.

::: box-mistakes
- **Applying the energy window after pairing.** A single outside the energy window that opens a
  window, or sits in one, changes which pairs are found. Filter each single first, then form
  windows, as your documentation's reader expects.
- **A window that is silently exclusive on one side.** At picosecond resolution, singles exactly
  τ apart are rare, but they occur. Choose, document and test the boundary.
:::

## Windows: fixed or per single

### Two definitions of "close enough"

The two common ways to open windows give different answers on the same stream.

In a **fixed window**, the first single not yet in a window opens one, and every single up to τ
later joins it. Then the next opens at the first single after it. Every single belongs to
exactly one window, and the window does not extend, so it is non-paralyzable (Chapter 11).

In a **per-single window**, every single opens its own window and pairs with the singles up to τ
after it, so a single can be in several windows.

The GATE simulation toolkit offers both, under option names that differ between versions.
Hardware sorters often use the fixed window, a simple state machine; software can do either.

### A worked timeline

Take a 4 ns window and singles at 0, 2.5, 3.5, 6, 12 and 14.5 ns, all inside the energy window
(left half of Figure [](#fig-ch10-windows)).

**Fixed.** 0 opens [0, 4] with 2.5 and 3.5: a multiple. 6 opens [6, 10]: alone. 12 opens [12,
16] with 14.5: a pair. One pair, one multiple, one single alone.

**Per single.** 0 opens [0, 4] with 2.5 and 3.5: a multiple. 2.5 opens [2.5, 6.5] with 3.5 and
6: another multiple. 3.5 opens [3.5, 7.5] with 6: a pair, (3.5, 6), that the fixed window never
sees. 6 is alone, 12 and 14.5 are a pair again, 14.5 is alone. Two pairs and two multiples.

```{.figure #fig-ch10-windows src="book/figures/plots/ch10/windows.py" caption="Fixed and per-single windows on the same singles (4 ns window). The shade of each window says whether it holds three or more singles, exactly two, or one (see the legend). The bottom row shows the delayed windows of the fixed openers, shortened to D = 20 ns for the figure." alt="Three rows over a time axis from 0 to 40 ns, each with the same ten singles as dots. The fixed row has one window per opener, and the first holds three singles. The per-single row has a window for every single, staggered, and two of them hold three singles while one, from 3.5 to 7.5 ns, holds a pair that the fixed row never forms. The delayed row shows each fixed window shifted by 20 ns with a curved arrow from its opener." width="100%"}
```

The per-single sorter found an extra pair, but the single at 3.5 ns was also in a multiple with
0 and 2.5. If those three came from two decays, (3.5, 6) is at least as likely a random as a
true. Per-single windows find more pairs at high rates, and more of what they add are randoms.
Fixed windows are simpler to reason about: the counts of windows with one, two and three or more
singles add up to the number of singles. MiniDAQ uses fixed windows by default and per-single
windows as an option.

Per-single windows are easy to get wrong. (3.5, 6) lies in the windows opened at 2.5 and at 3.5,
so a policy that keeps every good pair in every window keeps it twice. In MiniDAQ, a per-single
window's candidate pairs contain its opener, so each pair is considered once. The sorter's first
version had this bug; a unit test with three singles 1 ns apart now pins it down.

### Multiples

A window with three or more singles is a **multiple**. One annihilation makes at most two
photons, so of the three possible pairs of three singles at most one is a true. The GATE
documentation lists the common policies (names differ between GATE versions, and it has more
variants):

- **Kill all**: discard the window. Simple, but it loses the true pair some multiples contain.
- **Take all goods**: keep every pair that passes the geometry gate, the true and every good
  random pair.
- **Take the winner of goods**: keep the good pair with the highest summed energy, since a
  scattered photon has lost energy. MiniDAQ breaks ties by keeping the earlier pair, so the
  result is deterministic.
- **Keep if only one good**: keep the good pair if exactly one pair is good, otherwise discard
  the window. Without a geometry cut it behaves exactly like kill all.

For a window of width τ and an uncorrelated singles rate S, another single falls in with
probability about Sτ. At 20 MBq the simulator gives 4.0 M singles per second inside the energy
window, so Sτ = 0.016: one or two percent of windows holding a true pair gain a third single.
Both factors grow with activity, so multiples grow with its square. The measured counts agree:
16 multiples per second at 1 MBq, 7,180 at 20 MBq and 29,000 at 40 MBq
(`measurements/ch10/validation.txt`). What each policy does is measured after the geometry gate,
because "good" depends on it.

::: box-mistakes
- **Calling a window of two "a coincidence" before the geometry gate.** Its pair may not be
  good. MiniDAQ counts it in `geometry_rejected` and keeps the window accounting unchanged.
- **A nondeterministic policy.** "The winner" needs a tie rule that does not depend on memory
  addresses or hash order.
:::

## Geometry acceptance

### Sectors

A photon pair from inside the field of view hits two crystals far apart around the ring. Two
crystals in the same or adjacent modules are hit together only by an annihilation near the
detector, outside the field of view, or by inter-crystal scatter (Chapter 8). The **minimum
sector difference** rejects such pairs: a pair is good only if its sectors are at least that
many apart, counted the short way around.

MiniDAQ's model scanner has 24 blocks of 16 crystals around the ring (384 crystals), and the
sectors are the blocks. A minimum of 1 rejects pairs within one block; 2 also rejects neighbors.
The distance between sectors s~a~ and s~b~ is min(|s~a~ − s~b~|, 24 − |s~a~ − s~b~|), so blocks 0
and 23 are neighbors. The configuration accepts at most 12. (assumption: confirm with team how your
scanner's sectors are defined; the axial direction can have its own rule.) Figure
[](#fig-ch10-geometry) shows both gates on the model scanner.

```{.figure #fig-ch10-geometry src="book/figures/tikz/ch10/geometry.tex" caption="The two geometry gates on MiniDAQ's ring of 24 blocks. Left: with a minimum sector difference of 2, a pair of block 0 with block 1 or 23 is rejected. Right: a 120 mm field of view accepts two crystals 96 apart (the chord passes 106 mm from the axis) and rejects two crystals 60 apart." alt="Two rings of 24 blocks. In the left ring, block 0 on the right side is highlighted, its two neighbors are marked as rejected partners, and a line to a block on the far side is accepted. In the right ring, a shaded circle of radius 120 mm marks the field of view; a solid line between crystals a quarter ring apart crosses the circle 106 mm from the center, and a dashed line between crystals 60 apart stays outside the circle near the edge of the ring." width="90%"}
```

### Field of view

The second gate asks whether the line of response passes within radius r of the axis. In the
transaxial plane, the distance from the axis to the line through crystal faces p and q is |p ×
q| / |q − p|.

**Worked example.** The crystal faces sit on a circle of radius R = 150 mm. Two crystals 96
positions apart are 90° apart, and their chord is R cos(45°) = 106.1 mm from the axis: it passes a
120 mm cut. For crystals Δ apart the distance is R cos(πΔ/384), which falls below 120 mm when
cos(πΔ/384) ≤ 0.8, at Δ ≥ 79. So a 120 mm cut rejects every pair less than 79 crystals apart,
almost five blocks: stronger than any sector cut you would set. A pair 192 apart passes through the
axis.

MiniDAQ compares (p × q)² with r² |q − p|², without a square root or a division, and takes
crystal positions from Chapter 1's compile-time table:

```{.cpp include="minidaq/src/processing/coincidence_sorter.cpp" snippet="good"}
```

Two crystals at the same transaxial position in different rings have no transaxial line (|q − p|
= 0), and the function rejects them. Ask how your sorter treats such pairs.

## What the policy does: measurements

On simulated data the truth says which pair is a true, a scatter or a random.
`measurements/ch10/validation.py` runs `minidaq_sim` from 1 to 40 MBq with each policy on the
same singles, with a 4 ns fixed window, the 435 to 585 keV window and a delayed window at 100 ns.
The table uses a sector cut of 1 and a 120 mm field of view; the file also has the run without
cuts. "Delayed error" is the delayed count against the true randoms, ± one standard deviation.

| MBq | Policy | Trues/s | Randoms/s | Randoms in prompts | Delayed error |
|----:|:------------------|----------:|----------:|---------:|--------------:|
| 5 | kill all | 47,198 | 1,782 | 2.7% | +11.6 ± 5.4% |
| 5 | take all goods | 47,498 | 2,330 | 3.5% | −3.1 ± 4.6% |
| 20 | kill all | 184,820 | 28,740 | 10.3% | +7.1 ± 2.7% |
| 20 | take all goods | 189,890 | 37,840 | 12.8% | −5.8 ± 2.3% |
| 20 | winner of goods | 187,290 | 32,790 | 11.4% | +6.1 ± 2.5% |
| 20 | only one good | 184,890 | 28,770 | 10.3% | +17.9 ± 2.8% |
| 40 | kill all | 358,920 | 111,880 | 18.6% | +5.0 ± 1.9% |
| 40 | take all goods | 379,260 | 149,880 | 22.5% | −8.1 ± 1.6% |
| 40 | winner of goods | 368,660 | 128,680 | 20.4% | +3.9 ± 1.8% |
| 40 | only one good | 359,120 | 112,040 | 18.6% | +15.6 ± 2.0% |

```{.figure #fig-ch10-policies src="book/figures/plots/ch10/policies.py" caption="Randoms fraction of the prompts, and the error of the delayed-window estimate, against activity, for the four policies (sector cut 1, 120 mm field of view; error bars are one standard deviation of counting statistics)." alt="Two panels against activity in MBq. The left shows the randoms fraction of the prompts rising with activity for all four policies, highest for take all goods and lowest for kill all and only one good. The right shows the error of the delayed-window estimate: negative for take all goods, falling from about plus 10 or 20 percent at 1 MBq to about plus 5 percent at 40 MBq for kill all and winner of goods, and largest, between about plus 14 and plus 26 percent, for only one good." width="100%" inputs="measurements/ch10/validation.txt"}
```

Figure [](#fig-ch10-policies) plots the table. At 1 MBq the policy does not matter: 16 multiples
per second against 9,400 trues is below the counting noise.

**At high activity the policy trades trues for randoms.** At 40 MBq, take all goods finds 20,000
more trues per second than kill all (5.7% more) and 38,000 more randoms, because a window of
three holds at most one true pair. The winner of goods sits between. Whether the extra trues are
worth it is a question for the image, answered by Chapter 11's noise-equivalent count rate.

**The delayed-window estimate depends on the policy.** The next section explains why.

## Randoms

### Why randoms can be estimated

A random is a pair of two uncorrelated singles. Its rate depends only on the singles rates and
the window, so it can be estimated without knowing which prompts are randoms, in two ways.

### The singles-rate estimate

Take two detectors with singles rates S~1~ and S~2~. A single in detector 1 at time t pairs with
any single in detector 2 between t − τ and t + τ, an interval of 2τ. That interval holds 2τS~2~
singles on average, and detector 1 has S~1~ singles per second, so the random pair rate is

R~12~ = 2τ S~1~ S~2~.

The factor 2 is easy to lose. A sorter's window looks τ long, but either detector can fire
first. Exercise 10.6 derives the formula; its starter makes exactly this mistake twice, so that
the two halves agree with each other and are both wrong.

For a whole scanner with total singles rate S, summing over crystal pairs and halving gives about
τS². At 20 MBq, S = 4.0 M/s and τ = 4 ns give 64,000 randoms per second, against 63,200 measured
with take all goods and no geometry cut. The estimate uses per-crystal singles rates, which the DAQ
counts anyway, and its statistical noise is small. Its weakness: the singles include those of
trues, and dead time and the multiples policy change what the sorter keeps. Oliver and Rafecas
(2016) compare corrected forms that use singles and prompts.

### The delayed window

The other estimate measures randoms directly. Each opener also opens a second window of the same
width, delayed by D, far longer than any correlation in the data: in MiniDAQ, D = 100 ns, 25 times
the window. No single there can come from the opener's annihilation, so every pair is a random,
found with the same opener, width and rules. Figure [](#fig-ch10-delayed) draws the two windows.

```{.figure #fig-ch10-delayed src="book/figures/tikz/ch10/delayed.tex" caption="The delayed window. The opener at t opens the prompt window of width τ and a delayed window of the same width D later. The prompt window can hold the opener's true partner or an uncorrelated single; the delayed window can hold only uncorrelated singles, so its pairs count the randoms." alt="A horizontal time line with tick marks for singles. At the left, a tall dark tick labeled opener t starts a shaded prompt window of width tau, holding a colored tick for the true partner and a gray tick for another single. Far to the right, a dashed delayed window of the same width tau starts a distance D later and holds one gray tick. Notes say that only uncorrelated singles can be in the delayed window, and that with the same opener, width and rules the delayed count estimates the prompt randoms." width="100%"}
```

In MiniDAQ the delayed window is [t + D, t + D + τ], inclusive like the prompt window. Its pairs
are (opener, delayed single), and the multiples policy applies too. Delayed coincidences are
output with `CoincidenceKind::delayed`.

### Why the estimate depends on the policy

Why then +5% with kill all and −8% with take all goods at 40 MBq? Because the delayed window
does not see what the prompt window held. Take an opener whose prompt window holds a true partner
and one random single:

- **Kill all** discards the prompt window and its random, but the delayed window still counts
  one: the estimate is too high.
- **Take all goods** adds the true and up to two random pairs, the delayed window one: too low.
- **Winner of goods** usually keeps the true and drops the random: high, slightly less so.
- **Keep if only one good** reads highest, for another reason. The multiples it keeps mostly
  yield the true pair, while delayed windows with two singles, one good, count a random. At 40
  MBq its delayed count is 10% above kill all's, its true randoms only 0.1% above.

The unit test `TheDelayedWindowEstimateDependsOnTheMultiplesPolicy` (SRS-SRT-011) requires that
at 40 MBq kill all reads high, take all goods low, with a difference above four standard
deviations. It tests the physics, not a number. A randoms correction must therefore model the
policy it was measured with. Ask which estimator your reconstruction uses, and whether its bias
at clinical activity has been measured.

::: box-mistakes
- **A delay that is too short.** If the delay is comparable with the time spread of prompt
  pairs, or with any periodic structure in the data, the delayed window contains correlated
  pairs. Choose a delay well beyond both, and check the delayed time spectrum for structure.
:::

## Merging the boards

### The problem

The sorter needs one time-ordered stream. A scanner delivers one per readout board, each in
order but not in step: links, buffers and packet sizes differ. The chapter's second question is
about merging them: what breaks if one board's data arrives 10 µs late?

### A k-way merge with a watermark

Chapter F7 builds the k-way merge from zero: each stream's head in a min-heap, O(log k) per
single. A streaming merger must also decide when a single is safe to release: only when no board
can still send an earlier one. A board that has sent a single at time t will send nothing
earlier, so the merger computes the **watermark**:

watermark = min over boards of (latest time reported by the board).

Every single earlier than the watermark is safe to release. The name comes from stream
processing (Akidau et al., the Dataflow Model). Two refinements make it work for a DAQ.

**Time markers.** A board that sees no photons sends nothing, the watermark stops, and the merger
holds everything. Readout firmware therefore sends periodic time markers. MiniDAQ's merger
accepts them with `advance(board, t)`: a promise that nothing earlier than t will follow.
(assumption: confirm with team whether your scanner's readout sends time markers, and how
often.)

**A bound on the wait.** A board whose link failed would hold the scanner back forever, so the
watermark never lags the most advanced board by more than `max_skew`, 100 µs by default. A
single that arrives after its time was released is counted in `late` and dropped.
`skew_releases` counts the drains in which the bound set the watermark, so an operator sees a
lagging board before its data is lost. Figure [](#fig-ch10-merge) shows the watermark on three
boards.

```{.figure #fig-ch10-merge src="book/figures/tikz/ch10/merge.tex" caption="A k-way merge with a watermark. Each board's stream is in order; the watermark is the smallest of the boards' latest times, and every single before it is released in time order." alt="Three horizontal timelines, one per board, with singles as dots and the latest reported time of each board marked with a tick. Board 1 has reported the least, so a vertical line at its latest time is the watermark. Everything to the left of the line is shaded as safe and released in time order; everything to the right is held, because a board may still send earlier singles. A note says the watermark moves as boards report or send time markers, and never lags the most advanced board by more than max_skew." width="100%"}
```

```{.cpp include="minidaq/src/processing/stream_merger.cpp" snippet="watermark"}
```

Releasing is the heap merge, limited by the watermark:

```{.cpp include="minidaq/src/processing/stream_merger.cpp" snippet="release"}
```

**Ties.** Equal times from two boards must not come out in packet arrival order. The merger
orders them by `TimeOrder` (time, then crystal), then by board number; singles from one board
equal in both keep that board's order (`TiesComeOutInADeterministicOrder`, SRS-MRG-005).

### The 10 µs late board

Now the second question: one board's data arrives 10 µs after the others'.

**With a merger that may wait 100 µs**, nothing is lost. The merger holds about 10 µs of
everyone else's singles, about 80 at 8 M singles per second, and coincidences come out 10 µs
later. Latency is cheap here.

**With a bound shorter than the delay**, say 5 µs, the watermark runs ahead of the late board,
and almost all its singles are counted late and dropped. The test
`ASlowBoardLosesOnlyItsLateSingles` (SRS-MRG-003) builds this case with 90 singles from the late
board: more than 80 are counted late, the output stays in order, and every single is delivered
or counted.

**Without a merger**, the late board's singles are out of order. The sorter counts and drops
them; a sorter without that check pairs them with whatever is near in arrival order.

The image consequence is specific. The lost coincidences all involve one board, so the lines of
response through one region of the ring are missing: diagonal bands in a sinogram and an
artifact in the image, not merely a lower count. A global "coincidences per second" hides the
cause; per-board counters show it at once. Figure [](#fig-ch10-late-board) shows it for one lost
block of MiniDAQ's ring.

```{.figure #fig-ch10-late-board src="book/figures/plots/ch10/late_board.py" caption="The sinogram of a uniform cylinder in MiniDAQ's ring, normalized, with every board in time (left) and with all the singles of block 5 lost (right). The loss is two diagonal bands, the lines of response through one block, not a uniformly lower count." alt="Two sinograms side by side, distance s from minus 120 to 120 mm against angle from 0 to 180 degrees. The left one is a smooth band, brightest at s equal zero and fading to the edge of the cylinder at plus and minus 100 mm. The right one is the same except for two empty diagonal stripes that cross it from the upper left and the upper right, the lines of response that pass through block 5." width="100%"}
```

### Merging by time slices

A **slice merger** takes every board's singles in [T, T + Δ), stable-sorts them together, emits
them, and moves on. A sort over a small array caches well; a heap operation per single over 72
boards touches more memory and branches unpredictably. Exercise 10.5 builds it with output
identical to the heap's and measures both on 0.1 s of simulated 20 MBq data split by block
(`measurements/ch10/bench_slice_merge.txt`, medians of five repetitions on the book's VM):

| Boards | Heap merger | Slice merger |
|---:|---:|---:|
| 4 | 30.4 M singles/s | 48.4 M singles/s |
| 24 | 13.3 M singles/s | 28.4 M singles/s |
| 72 | 10.1 M singles/s | 20.6 M singles/s |

```{.figure #fig-ch10-slices src="book/figures/plots/ch10/slices.py" caption="The table as a chart: singles per second through the heap merger and the slice merger, by number of boards (medians of five repetitions)." alt="A grouped bar chart. For 4 boards the heap merger handles 30.4 and the slice merger 48.4 million singles per second; for 24 boards 13.3 and 28.4; for 72 boards 10.1 and 20.6. Both fall as boards are added, and the slice merger stays about twice as fast." width="62%" inputs="measurements/ch10/bench_slice_merge.txt"}
```

The slices are about twice as fast for many boards (Figure [](#fig-ch10-slices)), at a latency
of up to Δ more, irrelevant for list-mode data. MiniDAQ keeps the heap merger, whose behavior is
easier to specify single by single (ADR 0010). A team with 72 boards and a throughput problem
should switch.

The numbers also locate the pipeline's limit. The merger handles 14 M singles per second for 24
boards (`measurements/ch10/bench_sorter.txt`, every single before the energy gate); the sorter
handles 68 M. A faster sorter changes nothing until the merger is faster.

::: box-mistakes
- **A watermark that ignores silent boards.** A minimum over only the boards that have sent
  something releases singles that a silent board could still precede. MiniDAQ releases nothing
  until every board has reported once.
- **No bound on the wait.** One dead link stops the scanner, and the first symptom is memory
  growth.
- **Unstable tie order.** `std::sort` does not keep the order of equal elements; use
  `std::stable_sort` or make the comparison total.
:::

## MiniDAQ's sorter

### The design

The sorter has two operations and a set of counters. `push` takes time-ordered singles in chunks
of any size and appends the coincidences they complete; `flush` closes every open window at the
end of a run. The configuration is a value type, checked by `validate`:

```{.cpp include="minidaq/include/minidaq/processing/coincidence_sorter.hpp" snippet="config"}
```

The constraints: a window in (0, 1 µs]; a delay of zero (off), or more than the window and at
most 1 ms; a finite energy window with low ≤ high (written so that NaN fails every check); a
sector difference of at most 12; a field of view smaller than the ring. A failing configuration
throws from the constructor, so a pipeline with a bad sorter never starts.

### One pass, one buffer

The sorter keeps accepted singles in a vector with three indices: the oldest single still needed
(`first_`), the next opener (`opener_`), and the first single that can be in the next delayed
window (`delayed_begin_`). Each incoming single passes the energy gate and the order check,
closes every window it proves complete, then joins the buffer:

```{.cpp include="minidaq/src/processing/coincidence_sorter.cpp" snippet="push"}
```

A window opened at t is complete when a single later than t + horizon arrives; the horizon is
the window, plus the delay when the delayed window is on. Closing a window finds its end,
resolves the prompts, finds the delayed window by scanning forward from the last one, and moves
the opener:

```{.cpp include="minidaq/src/processing/coincidence_sorter.cpp" snippet="close"}
```

No window is copied: a window is an index range, read in place. Once enough of the buffer is
behind `first_`, one `erase` moves the rest to the front. The buffer holds about one horizon,
104 ns: a handful of singles. The multiples policies are one loop over the candidate pairs:

```{.cpp include="minidaq/src/processing/coincidence_sorter.cpp" snippet="resolve"}
```

### Chunking does not matter

A window closes only when a later single proves it complete, never because a chunk ended. So one
chunk of a million singles or a million chunks of one give the same coincidences in the same
order. That makes the sorter testable against a reference and lets Exercise 10.3 split the work
across threads. `ChunkingDoesNotChangeTheResult` (SRS-SRT-008) tests it with random chunk sizes,
and the fuzzer on every input.

### Every single is accounted for

As with Chapter 9's link counters, everything that enters is accounted for.

```{.cpp include="minidaq/include/minidaq/processing/coincidence_sorter.hpp" snippet="stats"}
```

In fixed mode, after `flush`, singles_in = energy_rejected + out_of_order + singles_alone + 2 ×
pair_windows + singles_in_multiples, exactly. `EverySingleIsAccountedFor` (SRS-SRT-009) checks
it on simulated data, and the fuzzer on every input. A sorter whose counters do not add up has a
bug, even if its coincidences look right.

### In the pipeline

The sorter replaces Chapter 3's placeholder pair stage. The pipeline creates it from
`PipelineConfig::sorter` in its constructor, so a bad configuration throws there and not in a
running thread. The pair stage pushes each batch into the sorter and copies the result:

```{.cpp include="minidaq/src/pipeline/acquisition_pipeline.cpp" snippet="pair"}
```

Two details deserve a comment.

- **Latency origin.** A coincidence can come out one batch after its singles. It must carry the
  origin of its first single's batch for Chapter 4's latency histogram, so the stage keeps a
  small ring of recent batches keyed by their last single's time (`OriginTrack`).
- **Counters across threads.** The counters are copied into atomics after every batch for the
  status report. Two `static_assert`s check that the copy has one entry per field, so a counter
  added later cannot be forgotten.

The status report gains all eleven counters as `"sorter_counters"` (since API 3.0), beside
`detector_counters` and `sink_counters`. Singles dropped before windowing count as the stage's
`items_filtered`, so Chapter 3's conservation check still holds.

### The configuration's sorter section

The configuration file gains a `sorter` object, schema version 1.2: a minor version, because
every 1.0 and 1.1 file stayed valid. Behavior did change, and the changelog says so: a file
without a `sorter` object now gets the defaults, with an energy gate and a delayed window that
the old placeholder lacked.

```json
"sorter": {
  "window_ps": 4000,
  "delay_ps": 100000,
  "mode": "fixed",
  "multiples": "take_winner_of_goods",
  "energy_low_kev": 435.0,
  "energy_high_kev": 585.0,
  "min_sector_difference": 1,
  "fov_radius_mm": 120.0
}
```

The window moved from `/pipeline/coincidence_window_ps` to `/sorter/window_ps` in schema 2.0
(CR-0030). The reader reports a cross-field error at the value a user would change: a delay not
more than the window at `/sorter/delay_ps`, low above high at `/sorter/energy_low_kev`. The
configuration test walks `docs/architecture/acquisition-config.schema.json` and checks that
every property it names is read and written.

## Validation

### Against the ground truth

Chapter 8's truth counter classifies the pairs of a simple fixed-window sorter. With the same
rules (fixed window, kill all, no geometry cut), MiniDAQ's sorter must find exactly the same
prompts and multiples, not within 0.5%: a tolerance would hide a bug that loses one pair in a
thousand. `MatchesTheSimulatorsGroundTruth` (SRS-SRT-010) runs 50 ms at 5 MBq. Exercise 10.1
holds your reference sorter to the same standard. `minidaq_sim` classifies every coincidence the
sorter finds as a true, a scatter or a random, for any configuration:

```
build/release/minidaq/apps/minidaq_sim --activity 20e6 --seconds 0.1 \
    --policy take_winner_of_goods --sectors 1 --fov 120
```

### By fuzzing

The fuzz target `fuzz/fuzz_sorter.cpp` builds a configuration and a stream from the fuzzer's
bytes: any mode and policy, windows from 0.1 to 25.6 ns, the delayed window and the cuts on or
off, and steps of 0 to 12.75 ns, so ties are common. For every input it checks that:

- the output and counters do not depend on where the input is split;
- the counters add up;
- every prompt is within the window, and every delayed pair within [D, D + τ];
- every pair passes the geometry gate;
- the merger, given the same singles over up to eight boards in uneven chunks, returns exactly
  the input times in order, with nothing late.

A ten-minute campaign on the book's VM ran 3,874,747 inputs, about 6,400 per second, with no
failure; coverage grew from 282 to 313 edges and found nothing new after 846,000 inputs
(`measurements/ch10/fuzz_sorter.txt`). It runs again whenever the sorter changes.

## Throughput

### The target

A clinical PET scanner can produce tens of millions of singles per second at high activity
(assumption: confirm with team your scanner's peak). This chapter's target is 30 M singles per
second on one core, with bounded latency; Chapter 11's count-rate curves derive the real number.

### The measurements

`benchmarks/bm_sorter.cpp` sorts 0.2 s of simulated 20 MBq singles, in batches of 4,096 as in
the pipeline. It counts every single offered, including the 55% the energy gate rejects
(`measurements/ch10/bench_sorter.txt`, means of five repetitions on the book's VM, GCC 13.3,
`-O2`):

| Configuration | Singles offered per second |
|:---|---:|
| Fixed windows, kill all, no delayed window | 89.1 M |
| Fixed windows, any policy, delayed window | 68.2 to 68.9 M |
| Fixed windows, kill all, delayed window, 120 mm field of view | 68.4 M |
| Per-single windows, kill all, delayed window | 67.3 M |

At 68 M offered per second, 31 M pass the energy window: the target is met with the delayed
window on, with no margin to spare. The policy hardly changes the cost, because multiples are
rare. The delayed window costs about a quarter, a second scan per window. The field-of-view cut
costs nothing measurable. Figure [](#fig-ch10-throughput) puts the measurements against the
target.

```{.figure #fig-ch10-throughput src="book/figures/plots/ch10/throughput.py" caption="The sorter's throughput on one core (means of five repetitions). Each bar is the singles offered per second; its dark part is the share inside the energy window, which the 30 M target counts." alt="Horizontal bars for seven configurations. Without the delayed window the sorter takes 89.1 million singles per second, 40.0 million of them inside the energy window. With the delayed window, every policy, the field-of-view cut and per-single windows lie between 67.3 and 68.9 million offered, 30.2 to 30.9 million inside the window, just past a dashed line at the 30 million target." width="100%" inputs="measurements/ch10/bench_sorter.txt"}
```

The latency is bounded by the data: a window closes when the first single beyond its 104 ns
horizon arrives. The last singles of a batch wait for the next batch, which the source publishes
within `max_batch_delay_us`. If the data stops altogether, they wait for `flush`. Since release
1.3.0 the sorter accepts time markers with `advance(t)`, as the merger does, and firmware 1.3
boards send them (Chapter 24, MDQ-PR-007).

### Where the time goes in a naive sorter

Exercise 10.4 gives you a correct, slow sorter written the obvious way, to make at least twice
as fast without changing a coincidence. Its profile: 53% of the time indexing a `std::deque`,
27% in `malloc` and `free` for two vectors per window, 12% in `sincos` for crystal positions.
The `std::function` call per coincidence, which many would suspect first, costs 0.5%. The
solution reaches 41 M singles per second inside the energy window, 2.5 times the baseline. (The
exercise's sorter keeps no counters and its harness differs; do not compare with the table
above.) Profile first.

### Parallel sorting by time slices

When one core is not enough, the stream can be cut into time slices sorted on separate threads.
The boundaries are the hard part. In fixed mode, which singles open windows depends on history:
a cut inside a run of close singles makes the second slice open windows the serial sorter never
opened. Figure [](#fig-ch10-cuts) shows the rule.

```{.figure #fig-ch10-cuts src="book/figures/tikz/ch10/cuts.tex" caption="Where to cut a stream into slices. A nominal boundary can fall inside a run of close singles; the actual cut moves to the first gap wider than τ after it, where no window can span the cut." alt="A time axis with singles as dots. A dashed vertical line, the nominal boundary, falls between singles that are close together. A solid vertical line further right, the actual cut, sits in the middle of a wide gap marked as larger than tau. Below the axis, slice 1 for thread A ends at the cut and slice 2 for thread B starts there." width="100%"}
```

History stops mattering at a gap: if two consecutive accepted singles are more than τ apart, the
second opens a new window whatever came before. So after each nominal boundary, cut at the first
gap wider than τ between singles that pass the energy window.

An opener near the end of a slice has its delayed window in the next slice. So each worker reads
ahead by D + τ and drops every coincidence whose opener is at or after the next slice's first
single. Exercise 10.3 implements this with a proof that nothing is lost or doubled. Its starter
cuts at equal sizes and passes a realistic test, because at 170 ns between singles a 4 ns window
rarely straddles a cut; the other tests build the cases that break it.

When the stream has no gaps, there is nowhere to cut. Per-single windows have no history, so any
cut works with the same read-ahead.

## Hardware or software sorting

**Sorting in hardware**, in FPGAs near the detector, is the traditional clinical design. Only
coincidences travel to the PC, 10 to 30 times fewer than singles at this chapter's rates, with
fast logic and fixed latency. The costs are flexibility and visibility: a new policy means new
firmware with its own verification, and the singles are gone, so no later question about the
sorter can be answered from the data.

**Sorting in software** needs a link that carries all singles: 14.8 M per second per Gigabit
link in MDQ-R1 packets (Chapter 9). In exchange, the sorter is ordinary C++, testable against a
simulator and changeable in a release, and the singles can be recorded and sorted again with
other rules. Research systems and several newer designs take this route (assumption: confirm
with team where your scanner sorts).

**Hybrid designs** are common: a coarse hardware trigger reduces the rate, and software does the
final sorting. Whatever the split, ask of the part you own: which rules, documented where,
verified how, and what the counters say when the rules discard data. Figure [](#fig-ch10-hwsw)
compares the three.

```{.figure #fig-ch10-hwsw src="book/figures/tikz/ch10/hwsw.tex" caption="Three places to sort. In hardware, only coincidences leave the detector; in software, every single crosses the link and the rules change with a release; a hybrid cuts the rate with a coarse trigger and keeps the policies in software." alt="Three rows of boxes and arrows. In hardware: detector boards feed an FPGA sorter, and coincidences, 10 to 30 times fewer, go to the acquisition PC. In software: detector boards feed an FPGA that forwards every single over the link to a software sorter. Hybrid: detector boards feed a coarse trigger, and candidate singles go to a software sorter. Notes on the right list the trade-offs of each." width="100%"}
```

::: box-mistakes
- **A sorter that only runs in the full system.** If the sorter is not a library that can be fed
  a recorded or simulated stream, it cannot be tested against ground truth. Keep it separate
  from its transport.
- **Throughput measured with everything inside the energy window.** Half or more of real singles
  fall outside it; say which singles your rate counts.
:::

::: box-regulated
The sorter turns detector data into the counts a clinical image is made from, so its
behavior is part of the device's intended performance.

- **Every rule is a requirement.** The window and its boundary, the energy and geometry gates,
  each multiples policy, the delayed window and the accounting identity are software
  requirements with tests (SRS-SRT-001 to 011 and SRS-MRG-001 to 005 in MiniDAQ). Changing a
  policy or a default changes the device's performance, with the verification and risk analysis
  that implies (IEC 62304 change control, Chapter 14).
- **The configuration belongs to the data.** Every acquisition must record the policy, the
  window, the gates and the delay (the list-mode header of Chapter 12), because the randoms
  correction and later analyses depend on them.
- **Validation against a simulator is evidence only if the simulator is fit for it.** The ground
  truth comes from a tool, and the argument that the tool fits the purpose belongs in the
  verification records, under your quality system's procedure for validating software tools (ISO
  13485 clause 4.1.6 for software used in the quality system).
- **Counters are risk controls.** Late, out-of-order and energy-rejected singles are counted,
  reported and, above a threshold, can fault a run. Whether lost coincidences can affect a
  clinical result is a hazard for the risk file (ISO 14971, Chapter 15).

:::

::: box-askteam
1. Where does our scanner sort coincidences: firmware, software, or both? Which rules does each
   part apply, and where are they specified?
2. Which window, energy window, multiples policy and geometry cuts do clinical acquisitions use,
   and who decided them, on what evidence?
3. How are randoms estimated (delayed window, singles rates, both)? Has the estimator's bias at
   clinical activities been measured against simulation or phantoms?
4. How many readout boards send data, do they send time markers, and how far out of step can
   their streams be? What happens today when one falls behind?
5. What peak singles rate must the sorter handle, and what is the current margin?
:::

## Exercises {.unnumbered}

**Exercise 10.1 (M): A reference sorter, checked against the truth.** *Goal:* the simplest
correct sorter (fixed windows, multiples discarded, an energy window), returning coincidences as
indices into the input so each can be classified from the simulator's truth as a true, a scatter
or a random. *Time:* 2 hours. Starter, acceptance tests and hints:
`exercises/ch10/e1_reference_sorter/`.

**Exercise 10.2 (M): Multiples policies.** *Goal:* implement the four policies as one function
that resolves one window, measure what each does to trues and randoms from 1 to 40 MBq, and
choose one for a brain scanner in one paragraph. *Time:* 2.5 hours. Starter, acceptance tests
and hints: `exercises/ch10/e2_multiples_policies/`.

**Exercise 10.3 (H): A parallel sorter that loses and doubles nothing.** *Goal:* split a
time-ordered stream into slices, sort each on its own thread with `CoincidenceSorter`, join the
results into exactly the serial result, and write down why the cut rule is correct. *Time:* 4
hours. Starter, acceptance tests and hints: `exercises/ch10/e3_parallel_slices/`.

**Exercise 10.4 (H): Reach the throughput target.** *Goal:* make a correct, slow sorter at least
twice as fast, and fast enough for 30 M singles per second inside the energy window on one core,
without changing a single coincidence; write a one-page performance report. *Time:* 4 hours plus
the report. Starter, acceptance tests and hints: `exercises/ch10/e4_fast_sorter/`.

**Exercise 10.5 (M, extra): Merge by time slices, and measure it against the heap.** *Goal:* a
slice merger whose output is identical to `StreamMerger`'s, ties included, and a measurement of
both for 4, 24 and 72 boards, with a sentence on what each costs in latency. *Time:* 2 hours.
Starter, acceptance tests and hints: `exercises/ch10/e5_slice_merge/`.

**Exercise 10.6 (E, extra): Randoms from the singles rates.** *Goal:* derive R = 2τS~1~S~2~ and
check it on simulated streams, with independent singles only and with true pairs added, where it
must agree with the delayed-window count. *Time:* 1 hour. Starter, acceptance tests and hints:
`exercises/ch10/e6_randoms_estimate/`.

## MiniDAQ milestone: the coincidence sorter {.unnumbered}

::: box-milestone
**Goal.** MiniDAQ sorts coincidences with a production-quality sorter: fixed or per-single
windows, four multiples policies selected by configuration, energy and geometry gates, a
delayed window, counters that account for every single, a merger for many boards, and a
validation report against the simulator's truth. **Start:** tag `ch09`. **End:** tag `ch10`.
:::

1. Add the sorter, `processing/coincidence_sorter.hpp` and `.cpp` in MiniDAQ's include and
   source trees: `SorterConfig`, `validate`, `SorterStats`, `CoincidenceSorter`, with
   `test_coincidence_sorter.cpp` (SRS-SRT-001 to 011).
2. Add `processing/stream_merger.hpp` and `.cpp`: `MergerConfig`, `MergerStats`,
   `StreamMerger` with watermark, time markers and `max_skew`, with `test_stream_merger.cpp`
   (SRS-MRG-001 to 005).
3. Replace the pipeline's placeholder pair stage with the sorter: `PipelineConfig::sorter`,
   the sorter created in the constructor, origin tracking for latency, the sorter's counters
   in atomics and in the service's status report.
4. Extend the configuration to schema 1.2 with the `sorter` object, the cross-field errors,
   the JSON Schema document and the configuration tests.
5. Give `minidaq_sim` the options `--mode`, `--policy`, `--delay`, `--sectors` and `--fov`
   and a report that classifies every coincidence by truth; add
   `measurements/ch10/validation.py` and its results.
6. Add `benchmarks/bm_sorter.cpp` and the fuzz target `fuzz/fuzz_sorter.cpp` with a seed
   corpus; run a ten-minute campaign and record it.

**Definition of done.** `ci/run_all.sh` is green on all six presets; `tools/static_analysis.sh`
reports nothing; `architecture.layers` passes (the sorter and the merger are in the core layer's
processing module and use nothing outside the core); with the Chapter 8 truth counter's rules, the
sorter finds exactly its prompts; the validation table is regenerated by one command; the benchmark
shows more than 30 M singles per second inside the energy window with the delayed window on; the
fuzz campaign finds nothing in ten minutes. Tag `ch10`.

## Summary {.unnumbered}

- A sorter pairs time-ordered singles within a window τ, in one pass with a bounded buffer; a
  merger with a watermark, time markers and a bounded wait puts many boards in order first.
- Multiples policies trade trues for randoms (at 40 MBq take all goods finds 5.7% more trues
  than kill all, at a randoms fraction of 22.5% against 18.6%), and the delayed-window estimate's
  bias depends on the policy: record it with the data.
- Geometry gates come from tables, squared, without divisions; randoms from the singles are
  R = 2τS~1~S~2~.
- A late board loses its own crystals' coincidences: an image artifact visible only in
  per-board counters.
- Validate exactly against ground truth and fuzz the properties. The sorter reaches 31 M singles
  per second inside the energy window; parallelize at gaps wider than τ.

## Further reading {.unnumbered}

- J. F. Oliver and M. Rafecas, "Modelling random coincidences in positron emission
  tomography by using singles and prompts: a comparison study", *PLoS ONE* 11(9) (2016)
  e0162096.
- S. Jan et al., "GATE: a simulation toolkit for PET and SPECT", *Physics in Medicine and
  Biology* 49 (2004) 4543–4561; and the GATE user documentation, section on the digitizer's
  coincidence sorter and its multiples policies.
- S. R. Cherry, J. A. Sorenson and M. E. Phelps, *Physics in Nuclear Medicine*, 4th ed.,
  Elsevier Saunders, 2012: the chapters on PET coincidence detection and randoms.
- D. L. Bailey, D. W. Townsend, P. E. Valk and M. N. Maisey (eds.), *Positron Emission
  Tomography: Basic Sciences*, Springer, 2005.
