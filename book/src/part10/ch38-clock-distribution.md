# Clock distribution and the scanner's time base {#ch38}

::: box-why
A coincidence compares time stamps from two boards, and time of flight reads meaning into a few
hundred picoseconds. Boards agree on time only because a clock is distributed to them and a common
pulse starts their counters. When that breaks during a run, every check of the data path still
passes. This chapter follows the clock to the time stamp and makes MiniDAQ watch its own time base
during every run.
:::

**A day in the life.** A short dip of the mains voltage resets nothing anyone notices. On one of
the scanner's 72 detector boards, the phase-locked loop of the sampling clock loses lock for a few
microseconds and locks again, 400 ps away. The coincidences are unchanged, since 400 ps is far
inside a 4 ns window, but time of flight moves every annihilation on that block's lines by 6 cm. The
next morning's phantom passes, because the overnight power cycle relocked the loop. Weeks later a
service engineer finds "PLL unlock" in the board's log. The software read the registers every
100 ms; the lock status was not one of them.

**Before you start.** Chapter 8 (coincidences and time of flight), Chapter 10 (the sorter and its
delayed window), Chapter 22 and Chapter 24 (the boards, their registers and the interface control
document) and Chapter 26 (the timing calibration and its least squares). Reading: about 3 hours.
Exercises: 7 hours. Milestone: 3 hours. If time is short, do Exercise 38.3.

## One time base for many boards

A time stamp is a count of picoseconds on one board's clock: a counter driven by the sampling clock
gives the coarse time, and a fine time measurement inside one period gives the rest. For two boards'
stamps to be comparable, three things must hold:

- **Frequency.** Two free-running crystals differ by tens of parts per million: tens of milliseconds
  after a 20-minute scan. Making clocks run at one rate is syntonization.
- **Phase.** Both counters hold the same value, apart from cable delays that a calibration removes.
  Making clocks agree on time is synchronization.
- **Start.** Both counters began at the same edge. A board that resets its counter alone is wrong by
  everything it counted before.

Chapter 26's calibration assumes all three hold during every run; nothing in MiniDAQ 1.x checked it.

**Jitter** is the short-term variation of each edge, picoseconds or less, and adds to the
coincidence time resolution (Chapter 8). **Wander** is slow variation, mostly from temperature.
**Offset** is a constant difference of phase, and **skew** the difference of offsets between two
places in a distribution. Jitter blurs; an offset that changes during a run moves.

A moved time base harms time of flight most: at 15 mm per 100 ps (Chapter 8), a block's clock off by
400 ps moves every event on its lines by 60 mm. MiniDAQ's 4 ns window holds trues within about 1.3 ns,
so a few hundred picoseconds lose few coincidences. Every later calibration made from such a run
inherits the error. A clock that steps backward far enough is caught, because the sorter counts
singles out of order and the run ends in a fault (RC-06 and RC-07 of hazard H-02). A step forward, a
drift or a small step backward is caught by nothing.

## The clock tree

Most scanners give every board the same clock by wire. A reference oscillator of 10 to 100 MHz
feeds a tree of fan-out buffers and a cable to each board, where a phase-locked loop (PLL)
multiplies it into the sampling clock. A start pulse travels the same tree, so all counters clear on
the same reference edge (assumption: confirm with team how the product's boards are clocked and
started). Figure [](#fig-ch38-tree) shows the tree.

```{.figure #fig-ch38-tree src="book/figures/tikz/ch38/tree.tex" caption="How a scanner shares one time base. The reference and the start pulse reach every board through a fan-out; each board's phase-locked loop multiplies the reference into the sampling clock its counter and fine time measurement count. A loop that loses lock and locks again can come back elsewhere." alt="Block diagram: a reference oscillator and a start pulse enter fan-out buffers; cables lead from the fan-out to boards 1, 2 and 72, each with a PLL times N, then a counter with fine time, then time stamps. A note under the fan-out says cables of matched lengths, or delays measured once. A note under the last PLL, in the alarm color, says lock lost, relocked elsewhere: the board's times move." width="95%"}
```

A PLL steers an oscillator until its divided output agrees in phase with the reference; while it
does, it is **locked**, and a lock detector says so. When the reference jumps, the loop loses lock
and later locks again, possibly a whole period away, or a fraction of one (assumption: confirm with
team what the product's boards do after a relock). The board's time stamps then move by an amount
nothing in its data stream records.

The tree gives every board the reference's frequency and fixed cable delays that a calibration
removes once. But a lost lock, a failed buffer or a replaced cable changes the time base silently.
Only the PLL's lock detector and the data know.

### When there is no clock cable: synchronizing over a network

Systems without a clock cable to every node synchronize over their network. In the **Precision
Time Protocol** (PTP, IEEE 1588), a master sends Sync at t1, received at t2 on the slave's clock;
the slave sends Delay_Req at t3, received at t4. If the path takes d each way and the slave is ahead
by θ, then t2 - t1 = d + θ and t4 - t3 = d - θ (Figure [](#fig-ch38-ptp)):

```{.figure #fig-ch38-ptp src="book/figures/tikz/ch38/ptp.tex" caption="One exchange of the Precision Time Protocol. Two time stamps on each clock give the offset and the delay, provided the path takes as long in both directions; the slave's turnaround time cancels." alt="Timeline diagram with the master's time line on the left and the slave's on the right. Sync goes from the master at t1 to the slave at t2; Delay_Req goes from the slave at t3 to the master at t4. Beside it: t2 minus t1 equals d plus theta, t4 minus t3 equals d minus theta, theta is half the difference and d half the sum. A note: a path slower one way by a errs by a over 2." width="90%"}
```

θ = ((t2 - t1) - (t4 - t3)) / 2 and d = ((t2 - t1) + (t4 - t3)) / 2, for a symmetric path. If one
direction is slower by a, half of a goes into θ, and no exchange can tell. PTP's accuracy comes from
equal directions and exact stamps:

- **Hardware time stamps**, taken as a message crosses the wire: tens of nanoseconds or better,
  against microseconds in software.
- **Switches that take part.** A transparent clock writes each message's residence time into it; a
  boundary clock is a slave on one side and a master on the other.
- **Filtering.** Queueing only adds delay, so a client keeps the exchanges with the shortest round
  trip (Exercise 38.1).

The slave steers its clock with a proportional-integral servo: the integral term learns the
frequency error, an offset too large to slew is stepped, and the integral must not wind up while
the answer is at its limit (Exercise 38.2). Linux's `ptp4l` works this way.

PTP with hardware stamps reaches tens of nanoseconds: enough to tie a scanner's time to the
hospital's, far from enough for a coincidence. **White Rabbit**, from CERN and now the high accuracy
profile of IEEE 1588-2019, also recovers the frequency from the Ethernet signal (synchronous
Ethernet) and measures its phase to picoseconds, giving sub-nanosecond time over kilometers of
fiber. Either way, the board ends up as in Figure [](#fig-ch38-tree): an oscillator steered to a
reference, with a lock that can be lost.

## What the boards report: register map 1.3

MiniDAQ's boards now say whether their clock is locked. Firmware 1.4 implements register map 1.3,
which adds one read-only register (`hw/feb.toml`, ICD-FEB version 5):

| Register | Address | Field | Meaning |
|---|---|---|---|
| `clock_status` | 0x034 | `pll_locked` (bit 0) | 1 while the loop that makes the sampling clock is locked |
| | | `lock_losses` (bits 16 to 31) | times the loop lost lock since `trigger_enable` was last set; stays at 65,535 |

A flag alone would miss a loop that relocks between two slow-control reads, 100 ms apart, so the
firmware counts losses in the loop's own clock domain. Like `datagrams_sent` of Chapter 24, the count
restarts at every trigger enable (assumption: confirm with team that the firmware counts a loss that
ends before the next read). The slow control reads it in every cycle, after switching the triggers:

```{.cpp include="minidaq/src/hw/slow_control.cpp" snippet="clock-status"}
```

A board without a locked clock keeps a run from starting: `not_ready()` says "board 3 (slot 7) has
no locked clock". A loss of lock during a run is a fault of the data, not of the board, so the bias
stays on; the service records an audit event the moment the count grows, and the integrity verdict
counts the losses:

```{.cpp include="minidaq/src/control/acquisition_service.cpp" snippet="clock-audit"}
```

The service looks only after the boards have confirmed their triggers, and a board with older
firmware reports `null`. This is risk control RC-54 of hazard H-02.

The lock status is blind to what the lock detector does not see: a drifting reference, a counter
restart, a cable delay that changes with temperature. For those, the software has to look at the
times themselves.

## Watching the time base from the data

The coincidences contain the test. A true coincidence of blocks a and b has a time difference
d = t_b - t_a: the photons' flight-time difference, plus the clocks' difference, plus noise. For a
static source the mean m_ab does not change during the run. If block b's clock moves by x, every
coincidence of (a, b) moves by +x and of (b, c) by -x. A change of a pair's mean is a change of
their clocks, measured for free.

Three details turn the idea into a measurement:

- **Trues, not prompts.** Randoms dilute a shift by the randoms fraction: with 30% randoms, a step
  of 300 ps looks like 210. Subtracting the delayed window's sums (Chapter 10) leaves the trues.
- **Only near the middle.** A random's noise grows with the square of its time difference, so the
  monitor uses only differences within ±2 ns. The trues of a 300 mm scanner are within about
  ±1 ns plus the resolution.
- **A reference per pair, not zero.** A pair's mean depends on where the activity is. The first
  intervals give each pair its reference r_ab, and later ones the shift s_ab = m_ab - r_ab. A
  constant offset from the start is the timing calibration's business.

The monitor sits in the pipeline's pair stage. Per coincidence it does two block numbers, a pair
lookup and three additions:

```{.cpp include="minidaq/src/processing/timing_monitor.cpp" snippet="record"}
```

The sums are whole picoseconds in 64-bit integers, and the pair's index comes from a 72 by 72
table. The first version accumulated doubles; CI's performance gate (Chapter 5's benchmark) found
the pipeline 7.4% slower, against a limit of 5%. Integers and the table brought the cost to about
3%, 9.7 ns per coincidence. Code that runs on every coincidence is hot-path code.

The defaults are in the configuration's `timing_monitor` object (schema 2.1, optional):

```{.cpp include="minidaq/include/minidaq/processing/timing_monitor.hpp" snippet="config"}
```

## From pairs to blocks

At the end of each interval the monitor has a shift and its variance for some hundreds of pairs.
One offset per block explains them: s_ab = o_b - o_a. That is Chapter 26's crystal-delay problem at
the scale of blocks, solved by the same weighted least squares: minimize the sum over pairs of
(s_ab - (o_b - o_a))² / var_ab.

Two properties matter more than the solver. A shift common to all blocks changes no pair, so the
normal equations L o = r, with L the Laplacian of the graph of pairs, are singular once per
connected group; the monitor fixes each group's mean at zero. And hundreds of shifts fix 72
offsets, so whether they agree is a test. Around any loop of pairs, block clock shifts sum to zero;
two swapped cables or a changed geometry do not (Figure [](#fig-ch38-closure)).

```{.figure #fig-ch38-closure src="book/figures/tikz/ch38/closure.tex" caption="The signature of a block clock. When block B's clock moves by x, its pairs move by +x and -x and the shifts around any loop sum to zero; when one pair alone is wrong, they do not, and no set of block offsets explains them." alt="Two triangles of blocks A, B and C. Left, B is highlighted; the pair A-B is labeled plus x, B-C minus x, A-C zero; the note says around the loop x minus x plus zero equals zero, one offset per block explains it. Right, only the pair A-B is highlighted, labeled plus y, the others zero; the note says around the loop y is not zero, no offsets explain it, chi2 grows." width="75%"}
```

Chi-square per degree of freedom (pairs used less observed blocks less one per group) is about 1
when block clocks explain the shifts, and larger otherwise. Radio astronomers use the same idea,
closure phase. The solver returns the offsets, their standard deviations, the groups and
chi-square:

```{.cpp include="minidaq/include/minidaq/processing/timing_monitor.hpp" snippet="solve"}
```

It adds J / n over each group (J a block of ones) to the 72 by 72 normal matrix and inverts it by
Gauss-Jordan elimination, in 0.3 ms per interval; the covariance is the inverse less J / n.
Chapter 26's 18,432 crystals needed conjugate gradients; 72 blocks can afford the covariance, which
turns an offset into a decision.

### Levels: a limit and a significance

With intervals of 0.5 s, each block's standard deviation was about 25 ps, so healthy offsets reach
tens of picoseconds. A limit alone would fire on noise; a significance alone would fire on a
harmless 20 ps at high counts. The monitor asks for both:

```{.cpp include="minidaq/src/processing/timing_monitor.cpp" snippet="close"}
```

A block is at alarm above 250 ps and 5 standard deviations, at warning above 100 ps with the same
significance. These limits suit a scanner without time of flight: 250 ps moves a time-of-flight
position by 37 mm, so a time-of-flight scanner needs tighter limits and more counts (assumption:
confirm with team the limits for the product).

The status reports each block's level, offset and standard deviation, and for the scanner the worst
level, chi-square per degree of freedom and the intervals at alarm. The integrity verdict counts
those intervals as a loss (RC-53), so a run whose clocks moved is stored as incomplete.

## What the monitor finds

`measurements/ch38/time_base.py` runs each case like a real run: `minidaq_send` simulates a 1.5 MBq
cylinder and sends the singles in real time to `minidaq_server`, which runs the monitor with 0.5 s
intervals. `minidaq_send --block-clock` gives block 29 an offset, a drift or a step, applied to every
single's time stamp as a real board would.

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
300 ps or more at 2.0 s is at alarm at 2.5 s, the end of the next interval. The drift's reference
already holds 50 ps of it, and it reaches the alarm limit at 3.5 s. No other block reaches a
warning, and chi-square per degree of freedom stays near 1. All runs use one seed, so the other
blocks' noise is the same in every row.

```{.figure #fig-ch38-steps src="book/figures/plots/ch38/steps.py" caption="What the monitor estimated for a step of block 29's clock, with five standard deviations, against the limits; the gray band is the largest offset any block reached in ten healthy runs." alt="Scatter plot of the offset estimated against the step injected, 50 to 600 ps, close to the diagonal. Points at 50 and 100 ps are normal, 150 and 200 ps warning, 300 and 600 ps alarm, each with an error bar of five standard deviations, about 130 ps. Dotted lines mark the warning limit at 100 ps and the alarm limit at 250 ps. A gray band from minus 115 to 115 ps is labeled healthy runs: every block within 115 ps." width="85%" inputs="measurements/ch38/time_base.txt"}
```

Ten healthy runs of 4 s, each with its own seed, gave 4,320 block intervals (60 intervals of 72
blocks) and no alarm. The largest offset, 115 ps, was above the warning limit but below 5 standard
deviations. Chi-square per degree of freedom was between 0.99 and 1.28. Ten runs bound the false
alarm rate only loosely, below about 1 in 1,400 block intervals with 95% confidence; the margin of
25 ps noise against a 250 ps limit says more.

An offset's standard deviation falls as one over the square root of its pairs' trues, so a clinical
rate allows shorter intervals, and the interval is also the alarm's delay. Pairs with fewer than 10
trues in an interval are left out.

The system tests check both directions through the whole server: a 600 ps step in block 29 names
that block alone and makes the run incomplete, and a healthy run raises no alarm:

```{.python include="minidaq/tests/system/test_readout_system.py" snippet="clock-step"}
```

## What it costs and what it cannot see

`bm_timing_monitor` measured 9.7 ns per coincidence and 0.3 ms per interval for the fit. At 200,000
coincidences per second that is 0.2% of one core, plus the fit.

What it cannot see is part of its specification, and H-02's residual risk says so:

- **A constant offset from the start**, such as a replaced board. The timing calibration and daily
  quality control cover it, and the lock status catches a board that starts unlocked.
- **A shift common to every block.** It changes no coincidence; only a time compared with the
  outside world notices.
- **A shift below the limits.** The monitor reports and does not repair: a run whose times moved is
  better repeated than mended.
- **A source that moves.** A moving bed or a redistributing tracer changes the pairs' means;
  chi-square shows it as unexplained, a reason to look, not proof (assumption: confirm with team;
  MiniDAQ has no reference per bed position, and its measurements use a static source).

RC-53, the monitor, and RC-54, the lock status, each cover what the other misses: the lock status
within a slow-control cycle, the monitor within an interval for any cause. A false alarm stores a
good run as incomplete; requiring both the limit and 5 standard deviations keeps it rare, and the
healthy runs are the evidence.

::: box-mistakes
- **Solving pair by pair, or along a spanning tree.** It discards the redundancy that lowers the
  noise and tells a block clock from something else.
- **Exact equality on the monitor's output in a test.** Check estimates against their standard
  deviations and ranges.
:::

## What this leaves out

PLL design, PTP profiles, the temperature drift of delays and correcting a drift during a run are
left out. D. Mills's book and the White Rabbit papers cover the network side; F. Gardner's book the
loops.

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

- Comparable times need a shared frequency, phase and start; a PLL that relocks can come back
  elsewhere, and nothing in the data stream records it.
- PTP is exact only for a symmetric path; White Rabbit reaches sub-nanosecond time.
- MiniDAQ starts no run without lock and counts each loss of lock during a run (RC-54).
- The trues' mean time difference per pair, fitted to one offset per block with chi-square,
  names a 300 ps step one interval later (RC-53).
- Alarm needs both 250 ps and 5 standard deviations; ten healthy runs gave none in 4,320 block
  intervals.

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

