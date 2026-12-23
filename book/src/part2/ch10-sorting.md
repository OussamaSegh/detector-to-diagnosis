# Coincidence sorting algorithms {#ch10}

::: box-why
The coincidence sorter is the heart of the DAQ: every number physicists and clinicians look at comes
from the pairs it keeps. On the same phantom, a collaborator's script finds 6% more trues and 34%
more randoms than the DAQ at 40 MBq, with the same 4 ns window. The script keeps every good pair of
a window with three singles, and the DAQ keeps none. The two count-rate curves differ by policy, not
by bug. This
chapter builds a streaming sorter, a merger for many boards, and their validation.
:::

**Before you start.** Chapter 3 (threads), Chapter 5 (benchmarks and profiling), Chapter 8 (the
physics of trues, scatters and randoms, the simulator and its truth counter) and Chapter 9 (time
stamps and board clocks). Reading: about 3.5 hours. Exercises: 12 to 16 hours. Milestone: 6 hours.

## The problem

A positron annihilates and sends two 511 keV photons in nearly opposite directions. Each detected
photon becomes a single: a time stamp, a crystal and an energy. The two singles of one annihilation
arrive within a few hundred picoseconds of each other, plus the detector's time resolution, and the
sorter pairs those close enough in time.

The sorter cannot tell Chapter 8's **trues**, **scatters** and **randoms** apart one by one. Its
rules keep many trues and few of the others, and it estimates how many randoms it kept.

### What the sorter is given

The input is the singles of all boards in one time-ordered stream. The rules are:

- A **coincidence window** τ: two singles are candidates if their times differ by at most τ.
  MiniDAQ uses 4 ns, inclusive: exactly 4,000 ps apart is a pair, 4,001 is not. Ask your team the
  window your scanner uses. With a coincidence time resolution of a few hundred picoseconds, a few
  nanoseconds is typical.
- An **energy window**, applied to each single first. MiniDAQ's default is 435 to 585 keV
  (ask your team), 76 and 74 keV on either side of the photopeak, which removes many scatters. Chapter
  8's counter used 435 to 650 keV; the tighter upper edge also rejects pile-up
  (Chapter 11).
- A **geometry gate** on the pair. Two crystals in one module, or in neighboring sectors, cannot
  see an annihilation inside the field of view, and a line of response outside it is useless.
- A **multiples policy** for windows with three or more singles, and a **delayed window** that
  counts pairs which cannot be trues, as a randoms estimate.

The output is prompts (trues, scatters and randoms) and delayed coincidences (randoms only) for the
randoms correction (Chapter 27). Figure [](#fig-ch10-rules) shows the rules in the order they apply.

```{.figure #fig-ch10-rules src="book/figures/tikz/ch10/rules.tex" caption="The sorter's rules in the order they apply. Every rule removes pairs; the delayed branch applies the same gates to windows shifted by D and counts only randoms." alt="A flow from left to right: singles of all boards in time order pass the energy window (435 to 585 keV), the coincidence window (4 ns), the geometry gate (sectors and field of view) and the multiples policy, and leave as prompts, which are trues plus scatters plus randoms. A branch after the energy window goes through a delayed window with the same gates and leaves as delayed coincidences, an estimate of the randoms in the prompts." width="100%"}
```

### Why the stream must be in time order

A streaming sorter holds only the singles of the open windows. With singles in time order, the first
single later than t + τ proves the window opened at t complete; out of order, no single proves
anything. So put the singles in order first, with a bounded buffer, then sort them in one pass.
Figure [](#fig-ch10-order) shows the proof, and what happens to a single that comes too late.

```{.figure #fig-ch10-order src="book/figures/tikz/ch10/order.tex" caption="Why order matters. The first single later than t + τ proves the window opened at t complete; a single that arrives after that is counted in `out_of_order` and dropped." alt="A time axis with singles as dots. A shaded window opened at time t is 4 ns wide and holds three singles. The first single after the window ends, marked in green, proves the window complete, and its singles are paired. A late single, drawn above the axis with a dashed arrow, arrives after the window closed and is counted in out_of_order and dropped." width="100%"}
```

A single that arrives out of order anyway is counted in `out_of_order` and dropped, so the output
depends on the data, not on when it arrived. The merger makes such singles rare.

::: box-mistakes
- **Applying the energy window after pairing.** A single outside the energy window that opens a
  window, or sits in one, changes which pairs are found. Filter each single first.
- **A window that is silently exclusive on one side.** Singles exactly τ apart are rare but occur:
  choose, document and test the boundary.
:::

## Windows: fixed or per single

### Two definitions of "close enough"

Two common ways to open windows give different answers on the same stream. In a **fixed window**,
the first single not yet in a window opens one, and every single up to τ later joins it. Every
single is in exactly one window, which does not extend, so it is non-paralyzable (Chapter 11). In a
**per-single window**, every single opens its own window, so a single can be in several.

The GATE simulation toolkit offers both; hardware sorters often use the fixed window, a simple state
machine.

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

The per-single sorter found an extra pair. But the single at 3.5 ns was also in a multiple with 0
and 2.5, so (3.5, 6) is at least as likely a random as a true. Per-single windows find more pairs at
high rates, more of them randoms. With fixed windows, the counts of windows with one, two and three
or more singles add up to the number of singles. MiniDAQ uses fixed windows by default, and
per-single windows as an option.

Per-single windows are easy to get wrong: (3.5, 6) lies in the windows opened at 2.5 and at 3.5, so
keeping every good pair in every window keeps it twice. In MiniDAQ a window's candidate pairs
contain its opener, and a unit test with three singles 1 ns apart pins the bug down.

### Multiples

A window with three or more singles is a **multiple**. One annihilation makes at most two photons,
so at most one of the three pairs is a true. The GATE documentation lists the common policies (names
differ between versions):

- **Kill all**: discard the window, losing the true pair some multiples contain.
- **Take all goods**: keep every pair that passes the geometry gate.
- **Take the winner of goods**: keep the good pair with the highest summed energy, since a
  scattered photon has lost energy. MiniDAQ breaks ties by keeping the earlier pair, so the result
  is deterministic.
- **Keep if only one good**: keep the good pair if exactly one pair is good. Without a geometry cut
  it behaves like kill all.

Another single falls in a window of width τ with probability about Sτ, for an uncorrelated singles
rate S. At 20 MBq, 4.0 M singles per second inside the energy window give Sτ = 0.016. Multiples grow
with the square of activity. There are 16 per second at 1 MBq, 7,180 at 20 MBq and 29,000 at 40 MBq
(`measurements/ch10/validation.txt`). Policies are measured after the geometry gate, because "good"
depends on it.

::: box-mistakes
- **Calling a window of two "a coincidence" before the geometry gate.** Its pair may not be good;
  MiniDAQ counts it in `geometry_rejected`.
- **A nondeterministic policy.** "The winner" needs a tie rule that does not depend on memory
  addresses or hash order.
:::

## Geometry acceptance

### Sectors

A pair from inside the field of view hits two crystals far apart around the ring. Two crystals in
the same or adjacent modules are hit together only by an annihilation outside the field of view, or
by inter-crystal scatter (Chapter 8). The **minimum sector difference**, counted the short way
around, rejects such pairs.

MiniDAQ's model scanner has 24 blocks of 16 crystals (384 crystals), and the sectors are the blocks.
A minimum of 1 rejects pairs within one block; 2 also rejects neighbors. The distance is min(|s~a~ −
s~b~|, 24 − |s~a~ − s~b~|), so blocks 0 and 23 are neighbors. The configuration accepts at most 12.
Ask your team how your scanner's sectors are defined, since the axial direction can have its own
rule. Figure [](#fig-ch10-geometry) shows both gates on the model scanner.

```{.figure #fig-ch10-geometry src="book/figures/tikz/ch10/geometry.tex" caption="The two geometry gates on MiniDAQ's ring of 24 blocks. Left: with a minimum sector difference of 2, a pair of block 0 with block 1 or 23 is rejected. Right: a 120 mm field of view accepts two crystals 96 apart (the chord passes 106 mm from the axis) and rejects two crystals 60 apart." alt="Two rings of 24 blocks. In the left ring, block 0 on the right side is highlighted, its two neighbors are marked as rejected partners, and a line to a block on the far side is accepted. In the right ring, a shaded circle of radius 120 mm marks the field of view; a solid line between crystals a quarter ring apart crosses the circle 106 mm from the center, and a dashed line between crystals 60 apart stays outside the circle near the edge of the ring." width="90%"}
```

### Field of view

The second gate asks whether the line of response passes within radius r of the axis. The distance
from the axis to the line through crystal faces p and q is |p × q| / |q − p|.

**Worked example.** The crystal faces sit on a circle of radius R = 150 mm. Two crystals 96
positions apart are 90° apart, and their chord is R cos(45°) = 106.1 mm from the axis: it passes a
120 mm cut. For crystals Δ apart the distance is R cos(πΔ/384), below 120 mm when cos(πΔ/384) ≤ 0.8,
at Δ ≥ 79. So a 120 mm cut rejects every pair less than 79 crystals apart, almost five blocks:
stronger than any sector cut you would set. A pair 192 apart passes through the axis.

MiniDAQ compares (p × q)² with r² |q − p|², without a square root or a division, and takes
crystal positions from Chapter 1's compile-time table:

```{.cpp include="minidaq/src/processing/coincidence_sorter.cpp" snippet="good"}
```

Two crystals at the same transaxial position in different rings have no transaxial line (|q − p| =
0); the function rejects them. Ask how your sorter treats such pairs.

## What the policy does: measurements

On simulated data the truth says which pair is a true, a scatter or a random.
`measurements/ch10/validation.py` runs `minidaq_sim` from 1 to 40 MBq with each policy on the same
singles. It uses a 4 ns fixed window, 435 to 585 keV, a delayed window at 100 ns, sector cut 1 and a
120 mm field of view. The file also has the run without cuts. "Delayed error" is the delayed count
against the true
randoms, ± one standard deviation.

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

Figure [](#fig-ch10-policies) plots the table. At 1 MBq the policy does not matter: 16 multiples per
second against 9,400 trues.

**At high activity the policy trades trues for randoms.** At 40 MBq, take all goods finds 20,000
more trues per second than kill all (5.7% more) and 38,000 more randoms; the winner of goods sits
between. Whether the extra trues are worth it is answered by Chapter 11's noise-equivalent count
rate.

**The delayed-window estimate depends on the policy**, as the next section explains.

## Randoms

### Why randoms can be estimated

A random pairs two uncorrelated singles, so its rate depends only on the singles rates and the
window, and can be estimated in two ways.

### The singles-rate estimate

Take two detectors with singles rates S~1~ and S~2~. A single in detector 1 at time t pairs with
any single in detector 2 between t − τ and t + τ, an interval of 2τ. That interval holds 2τS~2~
singles on average, and detector 1 has S~1~ singles per second, so the random pair rate is

R~12~ = 2τ S~1~ S~2~.

The factor 2 is easy to lose: the window looks τ long, but either detector can fire first.
Exercise 10.6 derives the formula; its starter makes this mistake twice, so that the two halves agree and are
both wrong.

For a whole scanner with total singles rate S, summing over crystal pairs and halving gives about
τS². At 20 MBq, S = 4.0 M/s and τ = 4 ns give 64,000 randoms per second, against 63,200 measured
with take all goods and no geometry cut. The estimate uses per-crystal singles rates, which the DAQ
counts anyway, and its statistical noise is small. But dead time and the multiples policy change
what the sorter keeps; Oliver and Rafecas (2016) compare corrected forms that use singles and
prompts.

### The delayed window

The delayed window measures randoms directly. Each opener also opens a second window of the same
width, delayed by D, far beyond any correlation in the data: in MiniDAQ, D = 100 ns, 25 times the
window. Every pair found there, with the same rules, is a random. Figure [](#fig-ch10-delayed) draws
the two windows.

```{.figure #fig-ch10-delayed src="book/figures/tikz/ch10/delayed.tex" caption="The delayed window. The opener at t opens the prompt window of width τ and a delayed window of the same width D later. The prompt window can hold the opener's true partner or an uncorrelated single; the delayed window can hold only uncorrelated singles, so its pairs count the randoms." alt="A horizontal time line with tick marks for singles. At the left, a tall dark tick labeled opener t starts a shaded prompt window of width tau, holding a colored tick for the true partner and a gray tick for another single. Far to the right, a dashed delayed window of the same width tau starts a distance D later and holds one gray tick. Notes say that only uncorrelated singles can be in the delayed window, and that with the same opener, width and rules the delayed count estimates the prompt randoms." width="100%"}
```

In MiniDAQ the delayed window is [t + D, t + D + τ], inclusive, and the multiples policy applies to
its pairs (opener, delayed single), output with `CoincidenceKind::delayed`.

### Why the estimate depends on the policy

Why then +5% with kill all and −8% with take all goods at 40 MBq? The delayed window does not see
what the prompt window held. Take an opener whose prompt window holds a true partner and one random
single:

- **Kill all** discards the prompt window and its random, but the delayed window counts one: too
  high.
- **Take all goods** adds the true and up to two random pairs, the delayed window one: too low.
- **Winner of goods** usually drops the random: high, slightly less so.
- **Keep if only one good** reads highest: the multiples it keeps mostly yield the true pair, while
  delayed windows with two singles, one good, count a random. At 40 MBq its delayed count is 10%
  above kill all's, its true randoms only 0.1% above.

The unit test `TheDelayedWindowEstimateDependsOnTheMultiplesPolicy` (SRS-SRT-011) requires that at
40 MBq kill all reads high and take all goods low, with a difference above four standard deviations.
It tests the physics, not a number. A randoms correction must model the policy it was measured with.
Ask which estimator your reconstruction uses, and whether its bias at clinical activity has been
measured.

::: box-mistakes
- **A delay that is too short.** A delay comparable with the time spread of prompt pairs, or with
  periodic structure in the data, puts correlated pairs in the delayed window. Check the delayed
  time spectrum for structure.
:::

## Merging the boards

### The problem

The sorter needs one time-ordered stream; a scanner delivers one per readout board, each in order
but not in step. What breaks if one board's data arrives 10 µs late?

### A k-way merge with a watermark

Chapter F7 builds the k-way merge: each stream's head in a min-heap, O(log k) per single. A
streaming merger must also know when a single is safe to release: only when no board can still send
an earlier one. A board that has sent a single at time t will send nothing earlier, so the merger
computes the **watermark**:

watermark = min over boards of (latest time reported by the board).

Every single earlier than the watermark is safe to release (a term from stream processing: Akidau et
al., the Dataflow Model). Two refinements make it work for a DAQ.

**Time markers.** A board that sees no photons sends nothing, and the watermark stops. Readout
firmware therefore sends periodic time markers, which MiniDAQ's merger accepts with
`advance(board, t)`: a promise that nothing earlier than t will follow. (ask your team whether your
scanner's readout sends time markers, and how often.)

**A bound on the wait.** So that a failed link cannot hold the scanner back forever, the watermark
never lags the most advanced board by more than `max_skew`, 100 µs by default. A single that arrives
after its time was released is counted in `late` and dropped. `skew_releases` counts the drains in
which the bound set the watermark, so an operator sees a lagging board before its data is lost.
Figure [](#fig-ch10-merge) shows the watermark on three boards.

```{.figure #fig-ch10-merge src="book/figures/tikz/ch10/merge.tex" caption="A k-way merge with a watermark. Each board's stream is in order; the watermark is the smallest of the boards' latest times, and every single before it is released in time order." alt="Three horizontal timelines, one per board, with singles as dots and the latest reported time of each board marked with a tick. Board 1 has reported the least, so a vertical line at its latest time is the watermark. Everything to the left of the line is shaded as safe and released in time order; everything to the right is held, because a board may still send earlier singles. A note says the watermark moves as boards report or send time markers, and never lags the most advanced board by more than max_skew." width="100%"}
```

The watermark is the smallest of the boards' latest times, bounded by `max_skew`:

```{.cpp include="minidaq/src/processing/stream_merger.cpp" snippet="watermark"}
```

Releasing is the heap merge, limited by the watermark:

```{.cpp include="minidaq/src/processing/stream_merger.cpp" snippet="release"}
```

**Ties.** Equal times from two boards are ordered by `TimeOrder` (time, then crystal), then by board
number, never by packet arrival; equal singles from one board keep that board's order
(`TiesComeOutInADeterministicOrder`, SRS-MRG-005).

### The 10 µs late board

**With a merger that may wait 100 µs**, nothing is lost. It holds about 10 µs of the other boards'
singles, about 80 at 8 M singles per second, and coincidences come out 10 µs later.

**With a bound shorter than the delay**, say 5 µs, almost all the late board's singles are counted
late and dropped. `ASlowBoardLosesOnlyItsLateSingles` (SRS-MRG-003) builds this case with 90 singles
from the late board: more than 80 are counted late, the output stays in order, and every single is
delivered or counted.

**Without a merger**, the late board's singles are out of order, and a sorter without the order
check pairs them with whatever is near.

The lost coincidences all involve one board, so the lines of response through one region of the ring
are missing. They show as diagonal bands in a sinogram and an artifact in the image, not merely a
lower count.
Per-board counters show the cause at once. Figure [](#fig-ch10-late-board) shows it for one lost
block of MiniDAQ's ring.

```{.figure #fig-ch10-late-board src="book/figures/plots/ch10/late_board.py" caption="The sinogram of a uniform cylinder in MiniDAQ's ring, normalized, with every board in time (left) and with all the singles of block 5 lost (right). The loss is two diagonal bands, the lines of response through one block, not a uniformly lower count." alt="Two sinograms side by side, distance s from minus 120 to 120 mm against angle from 0 to 180 degrees. The left one is a smooth band, brightest at s equal zero and fading to the edge of the cylinder at plus and minus 100 mm. The right one is the same except for two empty diagonal stripes that cross it from the upper left and the upper right, the lines of response that pass through block 5." width="100%"}
```

### Merging by time slices

A **slice merger** takes every board's singles in [T, T + Δ), stable-sorts them together, emits
them, and moves on. A sort over a small array caches well; a heap operation per single over 72
boards does not. Exercise 10.5 builds it with output identical to the heap's, measured on 0.1 s of
simulated 20 MBq data split by block (`measurements/ch10/bench_slice_merge.txt`, medians of five
repetitions on the book's VM):

| Boards | Heap merger | Slice merger |
|---:|---:|---:|
| 4 | 30.4 M singles/s | 48.4 M singles/s |
| 24 | 13.3 M singles/s | 28.4 M singles/s |
| 72 | 10.1 M singles/s | 20.6 M singles/s |

```{.figure #fig-ch10-slices src="book/figures/plots/ch10/slices.py" caption="The table as a chart: singles per second through the heap merger and the slice merger, by number of boards (medians of five repetitions)." alt="A grouped bar chart. For 4 boards the heap merger handles 30.4 and the slice merger 48.4 million singles per second; for 24 boards 13.3 and 28.4; for 72 boards 10.1 and 20.6. Both fall as boards are added, and the slice merger stays about twice as fast." width="62%" inputs="measurements/ch10/bench_slice_merge.txt"}
```

The slices are about twice as fast for many boards (Figure [](#fig-ch10-slices)), at up to Δ more
latency. MiniDAQ keeps the heap merger, which is easier to specify single by single (ADR 0010); a team with
72 boards should switch.

The merger handles 14 M singles per second for 24 boards (`measurements/ch10/bench_sorter.txt`), the
sorter 68 M: the merger is the pipeline's limit.

::: box-mistakes
- **A watermark that ignores silent boards.** It releases singles that a silent board could still
  precede. MiniDAQ releases nothing until every board has reported once.
- **No bound on the wait.** One dead link stops the scanner, and the first symptom is memory growth.
- **Unstable tie order.** `std::sort` does not keep the order of equal elements. Use
  `std::stable_sort` or make the comparison total.
:::

## MiniDAQ's sorter

### The design

The sorter has two operations and counters. `push` takes time-ordered singles in chunks of any size
and appends the coincidences they complete; `flush` closes every open window at the end of a run.
The configuration is a value type, checked by `validate`:

```{.cpp include="minidaq/include/minidaq/processing/coincidence_sorter.hpp" snippet="config"}
```

The constraints are these:

- a window in (0, 1 µs];
- a delay of zero (off), or more than the window and at most 1 ms;
- a finite energy window with low ≤ high (so that NaN fails);
- a sector difference of at most 12;
- a field of view smaller than the ring.

A bad configuration throws from the constructor.

### One pass, one buffer

The sorter keeps accepted singles in a vector with three indices: the oldest single still needed
(`first_`), the next opener (`opener_`), and the first single that can be in the next delayed window
(`delayed_begin_`). Each incoming single passes the energy gate and the order check. It closes every
window it proves complete, then joins the buffer:

```{.cpp include="minidaq/src/processing/coincidence_sorter.cpp" snippet="push"}
```

A window opened at t is complete when a single later than t + horizon arrives; the horizon is the
window, plus the delay when the delayed window is on. Closing a window resolves the prompts, finds
the delayed window by scanning forward, and moves the opener:

```{.cpp include="minidaq/src/processing/coincidence_sorter.cpp" from="void CoincidenceSorter::close_window(" to="=}"}
```

`close_ready`, which calls it for each complete window, is in the same file,
`minidaq/src/processing/coincidence_sorter.cpp`.

No window is copied: a window is an index range, and one `erase` compacts the buffer from time to
time. The buffer holds about one horizon, 104 ns: a handful of singles. The multiples policies are
one loop over the candidate pairs:

```{.cpp include="minidaq/src/processing/coincidence_sorter.cpp" from="for (std::size_t i = b; i < last_first; ++i) {" to="=}"}
```

The windows of one and two singles, and the choice of the winner after the loop, are in
`resolve_prompts`, in `minidaq/src/processing/coincidence_sorter.cpp`.

### Chunking does not matter

A window closes only when a later single proves it complete, never because a chunk ended. So one
chunk of a million singles or a million chunks of one give the same coincidences in the same order.
That makes the sorter testable against a reference and lets Exercise 10.3 split the work across
threads. `ChunkingDoesNotChangeTheResult` (SRS-SRT-008) tests it with random chunk sizes, and the
fuzzer on every input.

### Every single is accounted for

```{.cpp include="minidaq/include/minidaq/processing/coincidence_sorter.hpp" snippet="stats"}
```

As with Chapter 9's link counters, everything that enters is accounted for. In fixed mode, after
`flush`, singles_in = energy_rejected + out_of_order + singles_alone + 2 × pair_windows +
singles_in_multiples, exactly. `EverySingleIsAccountedFor` (SRS-SRT-009) checks it on simulated
data, and the fuzzer on every input. A sorter whose counters do not add up has a bug, even if its
coincidences look right.

### In the pipeline

The sorter replaces Chapter 3's placeholder pair stage. The pipeline creates it from
`PipelineConfig::sorter` in its constructor, so a bad configuration throws before any thread runs.
The pair stage pushes each batch into the sorter and copies the result:

```{.cpp include="minidaq/src/pipeline/acquisition_pipeline.cpp" from="sorter.push(in->view(), found);" to="lat.record("}
```

The whole of `run_pair`, with `publish`, which copies the coincidences into output batches and the
counters into atomics, is in `minidaq/src/pipeline/acquisition_pipeline.cpp`.

- **Latency origin.** A coincidence can come out one batch after its singles. But it must carry its
  first single's batch origin for Chapter 4's latency histogram. So the stage keeps a small ring of
  recent batches keyed by their last single's time (`OriginTrack`).
- **Counters across threads.** The counters are copied into atomics after every batch. Two
  `static_assert`s check that the copy has one entry per field, so a counter added later cannot be
  forgotten.

The status report gains the eleven counters as `"sorter_counters"` (since API 3.0), beside
`detector_counters` and `sink_counters`; singles dropped before windowing count as `items_filtered`,
so Chapter 3's conservation check holds.

### The configuration's sorter section

The configuration file gains a `sorter` object, schema version 1.2, a minor version because every
1.0 and 1.1 file stayed valid. The changelog notes the behavior change: a file without a `sorter`
object now gets an energy gate and a delayed window.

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
(CR-0030). Cross-field errors are reported at the value a user would change: a delay not more than
the window at `/sorter/delay_ps`, low above high at `/sorter/energy_low_kev`. The configuration test
walks `docs/architecture/acquisition-config.schema.json` and checks that every property it names is
read and written.

## Validation

### Against the ground truth

Chapter 8's truth counter classifies the pairs of a simple fixed-window sorter. With the same rules
(fixed window, kill all, no geometry cut), MiniDAQ's sorter must find exactly the same prompts and
multiples. A 0.5% tolerance would hide a bug that loses one pair in a thousand.
`MatchesTheSimulatorsGroundTruth` (SRS-SRT-010) runs 50 ms at 5 MBq, and Exercise 10.1 holds your
reference sorter to the same standard. `minidaq_sim` classifies every coincidence by truth, for any
configuration:

```
build/release/minidaq/apps/minidaq_sim --activity 20e6 --seconds 0.1 \
    --policy take_winner_of_goods --sectors 1 --fov 120
```

### By fuzzing

The fuzz target `fuzz/fuzz_sorter.cpp` builds a configuration and a stream from the fuzzer's bytes.
It covers any mode and policy, windows from 0.1 to 25.6 ns, the delayed window and the cuts on or
off, and steps of 0 to 12.75 ns, so ties are common. For every input it checks the properties in
the box, which are the ones to check for any sorter you change.

::: {.box-steps #steps-ch10 title="On the job: check a sorter's properties"}
1. Check that the output and counters do not depend on where the input is split.
2. Check that the counters add up.
3. Check that every prompt is within the window, and every delayed pair within [D, D + τ].
4. Check that every pair passes the geometry gate.
5. Give the merger the same singles over up to eight boards in uneven chunks. Check that it
   returns exactly the input times in order, with nothing late.
:::

A ten-minute campaign on the book's VM ran 3,874,747 inputs, about 6,400 per second, with no
failure; coverage grew from 282 to 313 edges, with nothing new after 846,000 inputs
(`measurements/ch10/fuzz_sorter.txt`). It runs again whenever the sorter changes.

## Throughput

### The target

A clinical PET scanner can produce tens of millions of singles per second (ask your team your scanner's peak). The target here is 30 M singles per second on one core; Chapter 11
derives the real number.

### The measurements

`benchmarks/bm_sorter.cpp` sorts 0.2 s of simulated 20 MBq singles in batches of 4,096. It counts
every single offered, including the 55% the energy gate rejects. The table gives means of five
repetitions on the book's VM, GCC 13.3, `-O2` (`measurements/ch10/bench_sorter.txt`):

| Configuration | Singles offered per second |
|:---|---:|
| Fixed windows, kill all, no delayed window | 89.1 M |
| Fixed windows, any policy, delayed window | 68.2 to 68.9 M |
| Fixed windows, kill all, delayed window, 120 mm field of view | 68.4 M |
| Per-single windows, kill all, delayed window | 67.3 M |

At 68 M offered per second, 31 M pass the energy window: the target is met with the delayed window
on, with no margin to spare. The policy hardly changes the cost, because multiples are rare. The
delayed window, a second scan per window, costs about a quarter. The field-of-view cut costs nothing
measurable. Figure [](#fig-ch10-throughput) puts the measurements against the target.

```{.figure #fig-ch10-throughput src="book/figures/plots/ch10/throughput.py" caption="The sorter's throughput on one core (means of five repetitions). Each bar is the singles offered per second; its dark part is the share inside the energy window, which the 30 M target counts." alt="Horizontal bars for seven configurations. Without the delayed window the sorter takes 89.1 million singles per second, 40.0 million of them inside the energy window. With the delayed window, every policy, the field-of-view cut and per-single windows lie between 67.3 and 68.9 million offered, 30.2 to 30.9 million inside the window, just past a dashed line at the 30 million target." width="100%" inputs="measurements/ch10/bench_sorter.txt"}
```

Latency is bounded by the data. A window closes when the first single beyond its 104 ns horizon
arrives. The last singles of a batch wait for the next batch, published within `max_batch_delay_us`.
Since release 1.3.0 the sorter also accepts time markers with `advance(t)`, which firmware 1.3
boards send (Chapter 24, MDQ-PR-007).

### Where the time goes in a naive sorter

Exercise 10.4 gives you a correct, slow sorter to make at least twice as fast. Its profile shows 53%
of the time indexing a `std::deque`, 27% in `malloc` and `free` for two vectors per window, and 12%
in `sincos` for crystal positions. The suspected `std::function` call per coincidence costs 0.5%.
The solution reaches 41 M singles per second inside the energy window, 2.5 times the baseline. It
uses another harness, so do not compare it with the table above. Profile first.

### Parallel sorting by time slices

When one core is not enough, cut the stream into time slices sorted on separate threads. In fixed
mode, which singles open windows depends on history: a cut inside a run of close singles makes the
second slice open windows the serial sorter never opened. Figure [](#fig-ch10-cuts) shows the rule.

```{.figure #fig-ch10-cuts src="book/figures/tikz/ch10/cuts.tex" caption="Where to cut a stream into slices. A nominal boundary can fall inside a run of close singles; the actual cut moves to the first gap wider than τ after it, where no window can span the cut." alt="A time axis with singles as dots. A dashed vertical line, the nominal boundary, falls between singles that are close together. A solid vertical line further right, the actual cut, sits in the middle of a wide gap marked as larger than tau. Below the axis, slice 1 for thread A ends at the cut and slice 2 for thread B starts there." width="100%"}
```

History stops mattering at a gap: if two consecutive accepted singles are more than τ apart, the
second opens a new window whatever came before. So cut at the first gap wider than τ after each
nominal boundary.

An opener near the end of a slice has its delayed window in the next slice. So each worker reads
ahead by D + τ, and drops every coincidence whose opener is at or after the next slice's first
single. Exercise 10.3 implements this and proves nothing is lost or doubled. Its starter cuts at
equal sizes and passes a realistic test, because at 170 ns between singles a 4 ns window rarely
straddles a cut.

With no gaps there is nowhere to cut. Per-single windows have no history, so any cut works with the
same read-ahead.

## Hardware or software sorting

**Sorting in hardware**, in FPGAs near the detector, is the traditional clinical design. Only
coincidences travel to the PC, 10 to 30 times fewer than singles at this chapter's rates, with fixed
latency. But a new policy means new firmware, and the singles are gone, so no later question about
the sorter can be answered from the data.

**Sorting in software** needs a link that carries all singles: 14.8 M per second per Gigabit link in
MDQ-R1 packets (Chapter 9). In exchange, the sorter is ordinary C++, testable against a simulator,
and recorded singles can be sorted again with other rules (ask your team where your
scanner sorts).

**Hybrid designs** are common: a coarse hardware trigger reduces the rate, and software does the
final sorting. Of the part you own, ask which rules, documented where, verified how, and what the
counters say when data is discarded. Figure [](#fig-ch10-hwsw) compares the three.

```{.figure #fig-ch10-hwsw src="book/figures/tikz/ch10/hwsw.tex" caption="Three places to sort. In hardware, only coincidences leave the detector; in software, every single crosses the link and the rules change with a release; a hybrid cuts the rate with a coarse trigger and keeps the policies in software." alt="Three rows of boxes and arrows. In hardware: detector boards feed an FPGA sorter, and coincidences, 10 to 30 times fewer, go to the acquisition PC. In software: detector boards feed an FPGA that forwards every single over the link to a software sorter. Hybrid: detector boards feed a coarse trigger, and candidate singles go to a software sorter. Notes on the right list the trade-offs of each." width="100%"}
```

::: box-mistakes
- **A sorter that only runs in the full system.** A sorter that cannot be fed a recorded or
  simulated stream cannot be tested against ground truth. Keep it separate from its transport.
- **Throughput measured with everything inside the energy window.** Half or more of real singles
  fall outside it. Say which singles your rate counts.
:::

::: box-regulated
The sorter's behavior is part of the device's intended performance.

- **Every rule is a requirement.** The window and its boundary, the gates, each multiples policy,
  the delayed window and the accounting identity are software requirements with tests (SRS-SRT-001
  to 011 and SRS-MRG-001 to 005 in MiniDAQ). Changing a policy or a default needs verification and
  risk analysis under IEC 62304 change control (Chapter 14).
- **The configuration belongs to the data.** Every acquisition records the policy, the window, the
  gates and the delay (the list-mode header of Chapter 12), because the randoms correction depends
  on them.
- **Validation against a simulator is evidence only if the simulator is fit for it.** That argument
  belongs in the verification records, under your procedure for validating software tools (ISO 13485
  clause 4.1.6).
- **Counters are risk controls.** Late, out-of-order and energy-rejected singles are counted,
  reported and, above a threshold, can fault a run. Whether lost coincidences can affect a clinical
  result is a hazard for the risk file (ISO 14971, Chapter 15).

:::

::: box-askteam
1. Where does our scanner sort coincidences, which rules does each part apply, and where are they
   specified?
2. Which window, energy window, multiples policy and geometry cuts do clinical acquisitions use, and
   on what evidence?
3. How are randoms estimated, and has the estimator's bias at clinical activities been measured?
4. How many readout boards send data, with time markers or not, and what happens when one falls
   behind?
:::

## Exercises {.unnumbered}

**Exercise 10.1 (M): A reference sorter, checked against the truth.** *Goal:* the simplest correct
sorter (fixed windows, multiples discarded, an energy window). It returns coincidences as indices
into the input, so each can be classified from the simulator's truth as a true, a scatter or a
random. *Time:* 2 hours. Files:
`exercises/ch10/e1_reference_sorter/`.

**Exercise 10.2 (M): Multiples policies.** *Goal:* implement the four policies as one function that
resolves one window. Measure what each does to trues and randoms from 1 to 40 MBq, and choose one
for a brain scanner in one paragraph. *Time:* 2.5 hours. Files:
`exercises/ch10/e2_multiples_policies/`.

**Exercise 10.3 (H): A parallel sorter that loses and doubles nothing.** *Goal:* split a
time-ordered stream into slices, and sort each on its own thread with `CoincidenceSorter`. Join the
results into exactly the serial result, and write down why the cut rule is correct. *Time:* 4
hours. Files: `exercises/ch10/e3_parallel_slices/`.

**Exercise 10.4 (H): Reach the throughput target.** *Goal:* make a correct, slow sorter at least
twice as fast, and fast enough for 30 M singles per second inside the energy window on one core,
without changing a single coincidence. Write a one-page performance report. *Time:* 4 hours plus
the report. Files: `exercises/ch10/e4_fast_sorter/`.

**Exercise 10.5 (M, extra): Merge by time slices, and measure it against the heap.** *Goal:* a
slice merger whose output is identical to `StreamMerger`'s, ties included. Measure both for 4, 24
and 72 boards, with a sentence on what each costs in latency. *Time:* 2 hours.
Files: `exercises/ch10/e5_slice_merge/`.

**Exercise 10.6 (E, extra): Randoms from the singles rates.** *Goal:* derive R = 2τS~1~S~2~ and
check it on simulated streams, with independent singles only and with true pairs added, where it
must agree with the delayed-window count. *Time:* 1 hour. Files:
`exercises/ch10/e6_randoms_estimate/`.

## MiniDAQ milestone: the coincidence sorter {.unnumbered}

::: box-milestone
**Goal.** MiniDAQ sorts coincidences with a production-quality sorter. It has fixed or per-single
windows, four multiples policies selected by configuration, energy and geometry gates, and a delayed
window. Its counters account for every single. A merger handles many boards, and a validation report
checks it against the simulator's truth. **Start:** tag `ch09`. **End:** tag `ch10`.
:::

1. Add the sorter, `processing/coincidence_sorter.hpp` and `.cpp` in MiniDAQ's include and
   source trees: `SorterConfig`, `validate`, `SorterStats`, `CoincidenceSorter`, with
   `test_coincidence_sorter.cpp` (SRS-SRT-001 to 011).
2. Add `processing/stream_merger.hpp` and `.cpp`: `MergerConfig`, `MergerStats`, `StreamMerger` with
   watermark, time markers and `max_skew`, and `test_stream_merger.cpp` (SRS-MRG-001 to 005).
3. Replace the placeholder pair stage with the sorter: `PipelineConfig::sorter`, created in the
   constructor, origin tracking for latency, the counters in atomics and in the status report.
4. Extend the configuration to schema 1.2 with the `sorter` object, the cross-field errors,
   the JSON Schema document and the configuration tests.
5. Give `minidaq_sim` the options `--mode`, `--policy`, `--delay`, `--sectors` and `--fov` and a
   truth report; add `measurements/ch10/validation.py` and its results.
6. Add `benchmarks/bm_sorter.cpp` and the fuzz target `fuzz/fuzz_sorter.cpp` with a seed
   corpus; run a ten-minute campaign and record it.

**Definition of done.**

- `ci/run_all.sh` is green on all six presets, and `tools/static_analysis.sh` reports nothing.
- `architecture.layers` passes: the sorter and the merger are in the core layer's processing
  module.
- With the Chapter 8 truth counter's rules, the sorter finds exactly its prompts.
- One command regenerates the validation table.
- The benchmark shows more than 30 M singles per second inside the energy window with the delayed
  window on.
- The fuzz campaign finds nothing in ten minutes.

Tag `ch10`.

## Summary {.unnumbered}

- A sorter pairs time-ordered singles within a window τ in one pass. A merger with a watermark,
  time markers and a bounded wait puts many boards in order first.
- Multiples policies trade trues for randoms. At 40 MBq take all goods finds 5.7% more trues than
  kill all, at 22.5% randoms against 18.6%. The delayed-window estimate's bias depends on the
  policy, so record it with the data.
- Geometry gates use tables and squared distances, without divisions. Randoms from the singles are
  R = 2τS~1~S~2~.
- A late board loses its own crystals' coincidences. That is an image artifact that per-board
  counters show and a global count hides.
- Validate exactly against ground truth and fuzz the properties. The sorter reaches 31 M singles per
  second inside the energy window. Parallelize at gaps wider than τ.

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
