# Clock distribution and the scanner's time base {#ch38}

::: box-why
A coincidence compares two time stamps taken by two different boards. The window is a few
nanoseconds wide, and time of flight reads meaning into a few hundred picoseconds. Boards agree on
time only because a clock is distributed to them and a common pulse starts their counters. When
that breaks during a run, every check of the data path still passes and the scan is stored as if
nothing happened. This chapter follows the clock to the time stamp and makes MiniDAQ watch its own
time base during every run.
:::

**A day in the life.** A short dip of the mains voltage during an afternoon list resets nothing
anyone notices. On one of the scanner's 72 detector boards, the phase-locked loop that makes the
sampling clock loses lock for a few microseconds and locks again, 400 ps away. The singles stay in
order and the sorter finds as many coincidences as before: 400 ps is far inside a window of 4 ns.
Time of flight moves every annihilation on that block's lines by 6 cm. The next morning's phantom
passes, because the overnight power cycle relocked the loop. Weeks later a service engineer finds
"PLL unlock" in the board's log. The software had read the board's registers every 100 ms; the
lock status was not one of them.

**Before you start.** Chapter 8 (coincidences and time of flight), Chapter 10 (the sorter and its
delayed window), Chapter 22 and Chapter 24 (the boards, their registers and the interface control
document) and Chapter 26 (the timing calibration and its least squares). Reading: about 3 hours.
Exercises: 7 hours. Milestone: 3 hours. If time is short, do Exercise 38.3.

## One time base for many boards

A time stamp in MiniDAQ is a count of picoseconds on one board's clock. The sampling clock, a few
hundred megahertz, drives a counter that gives the coarse time. A fine time measurement inside one
period gives the rest: a time-to-digital converter, or a fit to the sampled pulse. The board knows
nothing of any other board. For its time stamps to be comparable with another board's, three
things must hold:

- **Frequency.** Both clocks count at the same rate. Two free-running crystal oscillators differ
  by tens of parts per million: tens of microseconds after one second, tens of milliseconds after
  a scan of 20 minutes. Making clocks run at one rate is called syntonization.
- **Phase.** At any instant, both counters hold the same value, apart from cable delays that a
  calibration removes. Making clocks agree on time is synchronization.
- **Start.** Both counters began at the same edge. A board that resets its counter on its own
  keeps the right frequency and phase and is still wrong by everything it counted before.

Chapter 26 removed each crystal's fixed delay: cable lengths, the board's electronics, the
crystal's light collection. That calibration assumes the three properties hold during every run.
Nothing in MiniDAQ 1.x checked that they did.

Data sheets of clock parts use four words precisely. **Jitter** is the short-term variation of
each edge, picoseconds or less on a good clock; it adds to the coincidence time resolution of
Chapter 8 like any other noise. **Wander** is the slow variation over seconds to hours, mostly from
temperature. **Offset** is a constant difference of phase, and **skew** the difference of offsets
between two places in a distribution. Jitter blurs; an offset that changes during a run moves.

What a moved time base does depends on how far it moved and who reads the times:

- **Time of flight.** The difference of the two arrival times places the annihilation at
  c Δt / 2 from the line's middle: 15 mm for every 100 ps (Chapter 8). A block's clock off by
  400 ps moves every event on its lines by 60 mm. The next chapter builds on this.
- **The window.** A true coincidence moved toward the window's edge may leave it. MiniDAQ's window
  is 4 ns and its trues are within about 1.3 ns, so a few hundred picoseconds lose almost nothing.
  A narrow window loses more.
- **The calibration.** Every later step that trusts the delays of Chapter 26 inherits the error,
  including the next calibration if it is made from such a run.
- **The order.** A clock that steps backward can make a board's singles go back in time. The data
  path already catches that: the sorter counts singles out of order and the run ends in a fault
  (RC-06 and RC-07 of hazard H-02). A step forward, a drift, or a small step backward keeps the
  order, and nothing catches it.

## The clock tree

Most scanners give every board the same clock by wire. A reference oscillator in the gantry, a
temperature-compensated or oven-controlled crystal of 10 to 100 MHz, feeds a tree of fan-out
buffers, and a cable from the last buffer reaches each board. On the board, a phase-locked loop
(PLL) multiplies the reference into the sampling clock, cleans its jitter and keeps its phase fixed
to the reference. A start pulse (also called a sync or a timing reset) travels the same tree. Every
board receives it on the same reference edge and clears its counter, so all counters start
together (assumption: confirm with team how the product's boards are clocked and started). Figure
[](#fig-ch38-tree) shows the tree.

```{.figure #fig-ch38-tree src="book/figures/tikz/ch38/tree.tex" caption="How a scanner shares one time base. The reference and the start pulse reach every board through a fan-out; each board's phase-locked loop multiplies the reference into the sampling clock its counter and fine time measurement count. A loop that loses lock and locks again can come back elsewhere." alt="Block diagram: a reference oscillator and a start pulse enter fan-out buffers; cables lead from the fan-out to boards 1, 2 and 72, each with a PLL times N, then a counter with fine time, then time stamps. A note under the fan-out says cables of matched lengths, or delays measured once. A note under the last PLL, in the alarm color, says lock lost, relocked elsewhere: the board's times move." width="95%"}
```

A PLL compares the phase of its output, divided by N, with the reference, and steers a
voltage-controlled oscillator until they agree. While they do, it is **locked**, and a lock
detector in the chip says so. When the reference disappears or jumps, the loop loses lock; when it
returns, the loop locks again, and where depends on the design. A loop whose dividers are not reset
may settle a whole period away, or a fraction of one on a fine phase interpolator. A board whose
fine time is calibrated against its clock's phase loses that calibration (assumption: confirm with
team what the product's boards do after a relock). Either way, the board's time stamps move by an
amount nothing in its data stream records.

The tree has two virtues. Every board's frequency is exactly the reference's, and the cable delays
are fixed, so a calibration removes them once. Its weakness is this chapter's subject. A board that
loses lock, a failed buffer, or a cable replaced by one of another length changes the time base
silently. Only the PLL's lock detector and the data know.

### When there is no clock cable: synchronizing over a network

Systems that cannot run a clock cable to every node synchronize over their network. The
**Precision Time Protocol** (PTP, IEEE 1588) does it with an exchange of messages. A master sends a
Sync message at t1; the slave notes its arrival at t2, on its own clock. The slave sends a
Delay_Req message at t3, its time, and the master notes its arrival at t4. If the path takes d each
way and the slave is ahead by θ, then t2 - t1 = d + θ and t4 - t3 = d - θ (Figure
[](#fig-ch38-ptp)):

```{.figure #fig-ch38-ptp src="book/figures/tikz/ch38/ptp.tex" caption="One exchange of the Precision Time Protocol. Two time stamps on each clock give the offset and the delay, provided the path takes as long in both directions; the slave's turnaround time cancels." alt="Timeline diagram with the master's time line on the left and the slave's on the right. Sync goes from the master at t1 to the slave at t2; Delay_Req goes from the slave at t3 to the master at t4. Beside it: t2 minus t1 equals d plus theta, t4 minus t3 equals d minus theta, theta is half the difference and d half the sum. A note: a path slower one way by a errs by a over 2." width="90%"}
```

θ = ((t2 - t1) - (t4 - t3)) / 2 and d = ((t2 - t1) + (t4 - t3)) / 2. This assumes a symmetric
path. If one direction is slower by a, half of a goes into θ, and no exchange can tell: the
protocol measures only the round trip. PTP's accuracy comes from keeping the directions equal and
the stamps exact:

- **Hardware time stamps.** The network card stamps a message as it crosses the wire. Software
  stamps are good to microseconds; hardware stamps to tens of nanoseconds or better.
- **Switches that take part.** A switch queues messages for a time that differs by direction. A
  transparent clock in the switch writes each message's residence time into it; a boundary clock is
  a slave on one side and a master on the other.
- **Filtering.** Queueing only adds delay. The exchanges with the shortest round trip met the
  least of it, so a client keeps those (Exercise 38.1).

The slave steers its clock with a servo, usually proportional-integral. The proportional term
answers the offset now. The integral term learns the clock's frequency error, so a clock that runs
fast by a constant amount ends at offset zero. An offset too large to slew is stepped at once.
While the answer is at its limit, the integral must not keep growing, or the clock overshoots
afterwards (Exercise 38.2). Linux's `ptp4l` works this way.

PTP on Ethernet with hardware time stamps reaches tens of nanoseconds: enough to tie a scanner's
time to the hospital's, far from enough for a coincidence. **White Rabbit**, developed at CERN and
now the high accuracy profile of IEEE 1588-2019, adds two things. The frequency travels with the
data, recovered from the Ethernet signal (synchronous Ethernet), and the recovered clock's phase is
measured to picoseconds. It distributes sub-nanosecond time over kilometers of fiber, and suits a
scanner that wants clock and data on one fiber. Whatever the method, the board ends up as in Figure
[](#fig-ch38-tree): a local oscillator steered to a reference, with a lock that can be lost.

## What the boards report: register map 1.3

MiniDAQ's boards now say whether their clock is locked. Firmware 1.4 implements register map 1.3,
which adds one read-only register (`hw/feb.toml`, ICD-FEB version 5):

| Register | Address | Field | Meaning |
|---|---|---|---|
| `clock_status` | 0x034 | `pll_locked` (bit 0) | 1 while the loop that makes the sampling clock is locked |
| | | `lock_losses` (bits 16 to 31) | times the loop lost lock since `trigger_enable` was last set; stays at 65,535 |

A flag alone would not do: a loop that unlocks and relocks between two slow-control reads, 100 ms
apart, is never seen unlocked. The firmware keeps the count in the loop's own clock domain. Like
`datagrams_sent` of Chapter 24, it restarts at every trigger enable, so the count read during a run
is the run's (assumption: confirm with team that the firmware counts a loss that ends before the
next read).

The slow control reads the register in every cycle, after switching the triggers, so in the cycle
that starts a run the count is already the new run's:

```{.cpp include="minidaq/src/hw/slow_control.cpp" snippet="clock-status"}
```

Three decisions follow. A board without a locked clock keeps a run from starting: `not_ready()`
says "board 3 (slot 7) has no locked clock", and the service refuses the start as it would for a
ramping bias. A loss of lock during a run is not a fault of the board: the SiPMs are not at risk
and the bias stays on. It is a fault of the data, so the service records an audit event the moment
the count grows, and the run's integrity verdict counts the losses:

```{.cpp include="minidaq/src/control/acquisition_service.cpp" snippet="clock-audit"}
```

The service looks only after the boards have confirmed their triggers; before that, a count may
still be the previous run's. A board with older firmware has no clock status: the software reads
nothing, refuses nothing, and reports `null`. This is risk control RC-54 of hazard H-02.

The lock status is fast and specific, and blind to what the lock detector does not see. A
reference can drift while every loop follows it. A counter can restart without a loss of lock. A
cable's delay can change with temperature, or a board be replaced by one with another delay. For
those, the software has to look at the times themselves.

## Watching the time base from the data

The coincidences of a run already contain the test. Take two blocks, a and b, and their true
coincidences. Each has a time difference d = t_b - t_a: the photons' flight-time difference, plus
the difference of the two clocks, plus noise. For a source that does not move, the flight-time
differences between two blocks do not change during the run, so neither does their mean m_ab. If
block b's clock moves by x, every coincidence of (a, b) moves by +x, every coincidence of (b, c) by
-x, and nothing else changes. A change of a pair's mean time difference is a change of their
clocks, and the run measures it for free.

Three details turn the idea into a measurement:

- **Trues, not prompts.** The prompt window also holds randoms, whose time difference is anything
  in the window. Their mean is the window's middle, so they dilute a shift by the randoms fraction:
  with 30% randoms, a step of 300 ps looks like 210. The delayed window of Chapter 10 holds as many
  randoms on average and nothing else. Subtracting its sums from the prompt window's leaves the
  trues.
- **Only near the middle.** Each random adds noise in proportion to the square of its time
  difference, and the window is wider than the trues need. The monitor uses only differences within
  ±2 ns, prompts and delayeds alike. The trues of a 300 mm scanner are within about ±1 ns plus the
  resolution.
- **A reference per pair, not zero.** A pair's mean depends on where the activity is. The first
  intervals give each pair its reference r_ab, and later intervals give the shift s_ab = m_ab -
  r_ab. A constant offset present from the start is not seen; it is the timing calibration's
  business.

The monitor sits in the pipeline's pair stage, which hands it every batch of coincidences. Per
coincidence it does a handful of operations: two block numbers, a pair lookup, and three additions
to the sums of prompts or delayeds:

```{.cpp include="minidaq/src/processing/timing_monitor.cpp" snippet="record"}
```

The sums are whole picoseconds in 64-bit integers, exact for any run, and the pair's index comes
from a 72 by 72 table. The first version computed the index and accumulated doubles. The CI's
performance gate, which runs Chapter 5's pipeline benchmark on one CPU, found the pipeline 7.4%
slower, against a limit of 5%. Integers and the table brought the cost to about 3%, 9.7 ns per
coincidence measured alone. A monitor that runs on every coincidence is hot-path code, and is
measured like it.

The defaults are in the configuration's `timing_monitor` object (schema 2.1, optional):

```{.cpp include="minidaq/include/minidaq/processing/timing_monitor.hpp" snippet="config"}
```

## From pairs to blocks

At the end of each interval the monitor has a shift and its variance for every pair with enough
trues: some hundreds of pairs for 72 blocks. One offset per block explains all of them at once:
s_ab = o_b - o_a. That is the crystal-delay problem of Chapter 26 at the scale of blocks, and the
same least squares solves it: minimize the sum over pairs of (s_ab - (o_b - o_a))² / var_ab.

Two properties matter more than the solver. First, a shift common to all blocks changes no pair,
so it cannot be estimated. The normal equations L o = r, with L the Laplacian of the graph of
pairs, are singular once per connected group of blocks. The monitor fixes each group's mean at
zero: a statement about what can be known, not an assumption about the scanner. A block in no pair,
or in a group of one, is unobserved. Second, redundancy. Hundreds of shifts fix 72 offsets, so the
shifts must agree, and whether they do is a test. Around any loop of pairs, the shifts of block
clocks sum to zero. A fault that is not a block clock does not: two swapped cables, or a changed
geometry (Figure [](#fig-ch38-closure)).

```{.figure #fig-ch38-closure src="book/figures/tikz/ch38/closure.tex" caption="The signature of a block clock. When block B's clock moves by x, its pairs move by +x and -x and the shifts around any loop sum to zero; when one pair alone is wrong, they do not, and no set of block offsets explains them." alt="Two triangles of blocks A, B and C. Left, B is highlighted; the pair A-B is labeled plus x, B-C minus x, A-C zero; the note says around the loop x minus x plus zero equals zero, one offset per block explains it. Right, only the pair A-B is highlighted, labeled plus y, the others zero; the note says around the loop y is not zero, no offsets explain it, chi2 grows." width="75%"}
```

The weighted residual, chi-square, measures it. Its degrees of freedom are the pairs used less the
unknowns (the observed blocks less one per group). Divided by them, chi-square is about 1 when
block clocks explain the shifts, and larger when something else is going on. Radio astronomers use
the same idea, closure phase, to see through each antenna's phase errors.

The solver takes the pairs and returns the offsets, their standard deviations, the groups and
chi-square:

```{.cpp include="minidaq/include/minidaq/processing/timing_monitor.hpp" snippet="solve"}
```

For 72 blocks it builds the 72 by 72 normal matrix, adds J / n over each group (J a block of
ones), inverts it by Gauss-Jordan elimination, and takes the offsets' covariance from the inverse
less J / n. That costs 0.3 ms per interval. Chapter 26's 18,432 crystals needed conjugate gradients
instead. The 72 blocks can afford the covariance, and the covariance turns an offset into a
decision.

### Levels: a limit and a significance

An offset is a number with an uncertainty. With intervals of 0.5 s at the measurement's activity,
each block's standard deviation was about 25 ps. Across 72 blocks and many intervals, healthy
offsets reach tens of picoseconds and some reach more. A limit alone would fire on noise. A
significance alone would fire on a real but harmless 20 ps once the counts were high. The monitor
asks for both:

```{.cpp include="minidaq/src/processing/timing_monitor.cpp" snippet="close"}
```

A block is at alarm when its offset is above 250 ps and above 5 standard deviations, at warning
above 100 ps with the same significance, and normal otherwise. The limits are assumptions for a
scanner without time of flight: 250 ps is well inside the 1.3 ns spread of the trues, and moves a
time-of-flight position by 37 mm. A time-of-flight scanner needs tighter limits and more counts per
interval (assumption: confirm with team the limits for the product).

The status reports per block the level, the latest offset and its standard deviation, the run's
largest offset, and the intervals at alarm with the time of the first. For the scanner it reports
the worst level, the pairs and groups used, chi-square per degree of freedom, and the intervals and
blocks at alarm. The integrity verdict counts those intervals as a loss (RC-53). A run whose clocks
moved is stored as incomplete, in the same field a consumer reads for lost packets.

## What the monitor finds

The measurement `measurements/ch38/time_base.py` runs each case like a real run. `minidaq_send`
simulates the scanner with a 1.5 MBq cylinder source and sends the singles over UDP in real time to
`minidaq_server`, whose pipeline sorts them and runs the monitor with 0.5 s intervals.
`minidaq_send --block-clock` gives block 29 a clock error: an offset, a drift and a step at a given
time. The error is applied where a real board would apply it: to every single's time stamp, after
the physics and before the software.

| Fault of block 29 | Level at the end | Its offset, ps | First alarm, s | Others' largest, ps | chi2/dof |
|---|---|---:|---:|---:|---:|
| step of 50 ps at 2.0 s | normal | 59 ± 26 | never | 103 | 1.08 |
| step of 100 ps | normal | 108 ± 26 | never | 102 | 1.08 |
| step of 150 ps | warning | 157 ± 26 | never | 101 | 1.08 |
| step of 200 ps | warning | 207 ± 26 | never | 100 | 1.08 |
| step of 300 ps | alarm | 305 ± 26 | 2.5 | 100 | 1.08 |
| step of 600 ps | alarm | 601 ± 26 | 2.5 | 104 | 1.08 |
| drift of 0.1 ppb (100 ps/s) from the start | alarm | 327 ± 26 | 3.5 | 100 | 1.08 |

The offsets are within one standard deviation of the steps (Figure [](#fig-ch38-steps)). A step of
300 ps or more at 2.0 s is at alarm at 2.5 s, the end of the next interval. Steps of 150 and 200 ps
are at warning, smaller ones normal. The drift runs from the start, so the first second's reference
already holds 50 ps of it; it reaches the alarm limit at 3.5 s. No other block reaches a warning:
their largest offset, about 100 ps, is within 5 standard deviations. Chi-square per degree of
freedom stays near 1, as it should when one block's clock explains the shifts. All runs use the
same seed, so the other blocks' noise is the same in every row.

```{.figure #fig-ch38-steps src="book/figures/plots/ch38/steps.py" caption="What the monitor estimated for a step of block 29's clock, with five standard deviations, against the limits; the gray band is the largest offset any block reached in ten healthy runs." alt="Scatter plot of the offset estimated against the step injected, 50 to 600 ps, close to the diagonal. Points at 50 and 100 ps are normal, 150 and 200 ps warning, 300 and 600 ps alarm, each with an error bar of five standard deviations, about 130 ps. Dotted lines mark the warning limit at 100 ps and the alarm limit at 250 ps. A gray band from minus 115 to 115 ps is labeled healthy runs: every block within 115 ps." width="85%" inputs="measurements/ch38/time_base.txt"}
```

Then ten healthy runs of 4 s, each with its own seed: 60 evaluated intervals of 72 blocks, 4,320
block intervals. None was at alarm, and no block ended a run at warning. The largest offset was
115 ps: above the warning limit, below 5 standard deviations. The significance kept it normal.
Chi-square per degree of freedom was between 0.99 and 1.28. Ten runs bound the false alarm rate
only loosely, below about 1 in 1,400 block intervals with 95% confidence. The noise shows the
margin better: a standard deviation of about 25 ps against a limit of 250 ps, plus the requirement
of 5 standard deviations.

Two numbers set the trade-off. An offset's standard deviation falls as one over the square root of
its pairs' trues, so it falls with activity and with interval length. The interval length is also
the alarm's delay. A scanner at a clinical rate has many more trues per pair, and can use shorter
intervals or tighter limits at the same false alarm rate. The minimum of 10 trues per pair and
interval keeps sparse pairs out of the fit; the weights already give them little say.

The system tests check both directions through the whole server. A step of 600 ps in block 29
names that block alone, at the expected time, and makes the run incomplete. A healthy run raises no
alarm and connects every block in one group:

```{.python include="minidaq/tests/system/test_readout_system.py" snippet="clock-step"}
```

## What it costs and what it cannot see

`bm_timing_monitor` measured 9.7 ns per coincidence in the pair stage, and 0.3 ms per interval for
the fit, on the same thread. At 200,000 coincidences per second that is 2 ms of every second, 0.2%
of one core, plus the fit.

What it cannot see is part of its specification, and H-02's residual risk says so:

- **A constant offset from the start.** The reference is the run's own first intervals. A board
  that starts off, because it was replaced or its cable changed, looks normal. The timing
  calibration and the daily quality control cover it, and the lock status catches a board that
  starts unlocked.
- **A shift common to every block.** It changes no coincidence. It matters only to a time stamp
  compared with the outside world, such as a gated acquisition's start; that is the network's
  synchronization, above.
- **A shift below the limits, and the interval in which a shift happens.** The monitor reports; it
  does not repair. Correcting the times would be a much larger change with its own verification,
  and a run whose times moved is better repeated than mended.
- **A source that moves.** The reference assumes the activity's distribution does not change. A
  moving bed or a redistributing tracer changes the pairs' means without any clock moving.
  Chi-square shows such shifts as unexplained by block clocks: a reason to look, not proof. A
  scanner with several bed positions needs a reference per position (assumption: confirm with
  team; MiniDAQ does not implement it, and its measurements use a static source).

The risk file adds two controls to H-02 for the sequence "the time base of one block moves during
a run": RC-53, the monitor, and RC-54, the lock status. Each covers what the other misses. The lock
status reacts within a slow-control cycle, and only to what the loop's detector sees. The monitor
reacts within an interval, to any cause that moves the times beyond its limits. They bring a new
failure mode: a false alarm stores a good run as incomplete. Requiring both the limit and 5
standard deviations keeps it rare, and the healthy runs are the evidence.

::: box-mistakes
- **Trusting a lock flag read every 100 ms.** A loop that relocks between reads is never seen; the
  firmware must count losses.
- **Treating a lost lock as a fault of the board.** Switching off a healthy bias loses the scan
  for nothing. It is a fault of the data.
- **Watching prompts instead of trues.** Randoms dilute every shift; subtract the delayed window.
- **Comparing with zero instead of the run's own reference.** A pair's mean depends on where the
  activity is; only its change says anything about clocks.
- **Solving pair by pair, or along a spanning tree.** It discards the redundancy that lowers the
  noise and tells a block clock from something else.
- **A limit without a significance, or the reverse.** One fires on noise, the other on harmless
  shifts at high counts.
- **Exact equality on the monitor's output in a test.** Check estimates against their standard
  deviations and ranges.
- **An unmeasured monitor on the hot path.** It cost the pipeline 7.4% before the gate saw it.
- **Correcting the data from the monitor's estimate.** That is a change with its own
  verification; report, and decide whether to repeat the scan.
:::

## What this leaves out

PLL and clock-cleaner design, clock recovery on the data fiber, PTP profiles and the hospital's
time service (Chapter 35 for DICOM time stamps) are left out. So are cable-delay calibration with a
dedicated source, the temperature drift of delays, and correcting a drift during a run. D. Mills's
book and the White Rabbit papers in the further reading cover the network side; F. Gardner's book
the loops.

::: box-regulated
- **Risk control.** ISO 14971 clause 7.1: RC-53 (the monitor) and RC-54 (the clock status) are
  protective measures for H-02's new sequence, "the time base of one block moves during a run",
  verified by tests and `measurements/ch38/`. A false alarm only loses a good scan; the healthy runs
  are the evidence that it is rare.
- **Requirements.** IEC 62304 clause 5.2: SRS-TIM-001 to SRS-TIM-006 and SRS-CFG-016, each with
  its test. The limits are requirements with assumptions to confirm, not constants in code.
- **Interfaces.** ICD-FEB version 5 records the new register, the firmware that implements it, and
  what the software does with it; the register map is generated from `hw/feb.toml` (Chapter 22).
- **Change control.** CR-0031: control API 3.1 and schema 2.1 add fields only (ADR 0003), and
  register map 1.3 adds a register without changing any.
- **Records of this chapter.** CR-0031, ADR 0037, SRS version 34, H-02 with RC-53 and RC-54,
  ICD-FEB version 5, `measurements/ch38/`.
:::

::: box-askteam
1. How are our boards clocked: a reference by cable, a recovered clock on the data fiber, or PTP?
   Where is the reference, and what is its stability?
2. What does a board's PLL do after a loss of lock: does it come back on the same phase, and does
   the firmware recalibrate the fine time?
3. Does the firmware count losses of lock, in which clock domain, and since when? Is the count in
   the data stream, in a register, or only in a log?
4. Which events reset a board's time counter, and does the software learn about each?
5. What timing limits does our time-of-flight reconstruction need, per block and per crystal, and
   who owns them?
6. How is a scan with several bed positions handled by anything that compares a run with its own
   beginning?
7. When the time base is found to have moved, is the scan repeated, corrected, or read with a
   caveat? Who decides, and how is it recorded?
8. Which daily quality control would find a constant offset of one block that started with a board
   replacement?
:::

## Exercises {.unnumbered}

**Exercise 38.1 (E): A clock's offset from four time stamps.** *Goal:* compute a slave clock's
offset and the path delay from one PTP exchange, and estimate the offset from many exchanges whose
delays include queueing. *Time:* 1 hour. The starter, the acceptance tests and the hints are in
`exercises/ch38/e1_ptp_offset/`.

**Exercise 38.2 (M): The servo that keeps a clock on time.** *Goal:* a proportional-integral servo
that brings a clock's offset to zero, steps an offset too large to slew, and does not wind up at its
limit. *Time:* 2 hours. The starter, the acceptance tests and the hints are in
`exercises/ch38/e2_clock_servo/`.

**Exercise 38.3 (H): Block offsets with closure.** *Goal:* one clock offset per block from the
shifts of pairs, with uncertainties, groups and chi-square, as MiniDAQ's `solve_block_offsets` does.
*Time:* 3 hours. The starter, the acceptance tests and the hints are in
`exercises/ch38/e3_closure/`.

**Exercise 38.4 (M): Jitter, wander and the Allan deviation.** *Goal:* the overlapping Allan
deviation of a clock from its time error, checked on clocks whose answer is known. *Time:* 1 hour.
The starter, the acceptance tests and the hints are in `exercises/ch38/e4_allan/`.

## MiniDAQ milestone: a time base that is watched {.unnumbered}

::: box-milestone
**Goal.** Every run reports each block's clock offset with its uncertainty and each board's clock
lock; a run whose time base moved is stored as incomplete and named in the audit trail.
**Start:** tag `ch37`. **End:** tag `ch38`.
:::

1. Write change request CR-0031 and ADR 0037; add SRS-TIM-001 to SRS-TIM-006 and SRS-CFG-016 (SRS
   version 34), and RC-53 and RC-54 to H-02.
2. Add the time base monitor (`processing/timing_monitor`) and its tests; record every batch of
   the pair stage in it and flush it at the end of the run.
3. Add `timing_monitor` to the configuration (schema 2.1) and `timing` to the status (control API
   3.1); count the intervals at alarm in the integrity verdict.
4. Give the simulator a clock per block and `minidaq_send --block-clock`; add the two system tests.
5. Add `clock_status` to `hw/feb.toml` (register map 1.3), regenerate the header and the table, and
   update ICD-FEB; read it in the slow control, refuse a start without lock, and record a loss
   during a run.
6. Measure (`measurements/ch38/`), check the pipeline benchmark against the performance gate, and
   add Exercises 38.1 to 38.4.

**Definition of done.** The unit and system tests pass, including the two of the time base;
`docs.srs`, `docs.trace`, `docs.baseline`, `docs.changes`, `docs.risk` and `docs.regmap` pass; the
performance gate passes; every starter of the chapter fails. Tag `ch38`.

## Summary {.unnumbered}

- Boards stamp comparable times only if they share a frequency, a phase and a start. Each board's
  PLL locks its sampling clock to a distributed reference.
- A loop that relocks can come back elsewhere: the singles stay in order, the coincidences stay in
  the window, and the times are wrong by an amount nothing records.
- PTP synchronizes clocks from four time stamps, exact for a symmetric path. White Rabbit adds the
  frequency on the data link for sub-nanosecond time.
- Register map 1.3 reports each board's lock and lock losses. MiniDAQ starts no run without lock
  and counts a loss during a run in the audit trail and the integrity verdict (RC-54).
- A pair's mean time difference of trues changes only when their clocks do. The monitor measures
  it per interval, against the run's own first intervals.
- Weighted least squares gives one offset per block, up to a constant per connected group;
  chi-square says whether block clocks explain the shifts.
- Alarm needs 250 ps and 5 standard deviations. A 300 ps step was named one interval later; ten
  healthy runs gave no alarm in 4,320 block intervals (RC-53).
- The monitor cannot see a constant offset from the start, a common shift, or a shift below its
  limits, and it assumes a static source.
- It costs 9.7 ns per coincidence, after the performance gate caught a first version 7.4% slower.

## Further reading {.unnumbered}

- IEEE 1588-2019, *IEEE Standard for a Precision Clock Synchronization Protocol for Networked
  Measurement and Control Systems*, IEEE, 2020: the protocol, its delay mechanisms and the high
  accuracy profile.
- J. C. Eidson, *Measurement, Control, and Communication Using IEEE 1588*, Springer, 2006: the
  protocol's design and its uses by one of its authors.
- M. Lipinski, T. Wlostowski, J. Serrano and P. Alvarez, "White Rabbit: a PTP application for
  robust sub-nanosecond synchronization", IEEE ISPCS 2011.
- D. L. Mills, *Computer Network Time Synchronization: The Network Time Protocol on Earth and in
  Space*, 2nd edition, CRC Press, 2011: clock filters and servos for network time.

