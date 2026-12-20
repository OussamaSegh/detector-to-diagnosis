# FPGA firmware and the interface contract {#ch24}

::: box-why
The last frame of every dynamic acquisition counts 1.5% fewer events, yet every run record says
complete. In 10 ms bins the singles rate is flat, then zero for the final 60 ms: the FIFO drains
after the trigger enable clears, and nobody read the FIFO_EMPTY bit added in firmware 1.2 because
nobody had written it down. Most hard DAQ bugs live at the firmware boundary. This chapter teaches
you to read firmware, write an interface control document, check firmware versions at run time, and
sequence a run's edges.
:::

**Before you start.** Chapter 9 (the readout link), Chapter 15 (the fault tree of H-01), Chapter 22
(registers and the slow control) and Chapter 23 (the receive path). No prior knowledge of hardware
description languages is needed. Reading: about 3 hours. Exercises: 3 to 4 hours. Milestone: 4
hours. If time is short, do Exercises 24.3 and 24.4.

## What an FPGA is, for a software engineer

### The intuition

A field-programmable gate array (FPGA) runs no instructions: it is a grid of small hardware blocks,
wired when the chip is configured at power-up, all working at once on every clock edge. Firmware
describes a circuit, not a program:

- **Lookup tables (LUTs)** compute any logic function of four to six inputs from a stored truth
  table.
- **Flip-flops** hold one bit each and change only at a rising clock edge. All state is flip-flops
  or memory.
- **Block RAM**: memories of tens of kilobits, read one clock edge after the address. MiniDAQ's
  board FIFO of 4,096 64-bit words is 256 kbit, a block RAM size, but the module below reads without
  a clock (`out_data = mem[rd_ptr]`), so synthesis builds it from LUTs (*distributed* or LUT RAM).
- **DSP blocks**, **clock managers** and **I/O**, including serial transceivers of many gigabits per
  second.

An FPGA does in one cycle, with fixed latency, what software does in a loop.
Figure [](#fig-ch24-fabric) draws these blocks.

```{.figure #fig-ch24-fabric src="book/figures/tikz/ch24/fabric.tex" caption="Inside an FPGA, schematically: columns of logic cells, block RAM and DSP blocks, a clock manager, transceivers and I/O on the edge. A readout design uses two clock domains, and a FIFO in block RAM is the only path between them. Not any vendor's layout." alt="A chip outline with pins on its edges. Inside, a grid of columns: most are small logic cells, each a lookup table and a flip-flop, and some are tall block RAM or DSP blocks. The left half is shaded as domain A, the detector clock for time stamps and event words; the right half as domain B, the link clock for packets out. Between them sit a clock manager and a FIFO, labeled the only path between them, a FIFO with synchronized pointers. Transceivers sit on the right edge." width="95%"}
```

### From source to bitstream

Firmware is written in a hardware description language (HDL), VHDL or SystemVerilog, and built in
steps:

1. **Simulation.** A testbench drives the inputs and checks the outputs cycle by cycle; inside the
   chip almost nothing can be observed.
2. **Synthesis** maps the description to LUTs, flip-flops and memories.
3. **Place and route** puts them on the chip and wires them.
4. **Timing analysis** checks that every flip-flop-to-flip-flop path settles within one clock
   period. A design that fails "timing closure" works in simulation and fails on the chip.
5. The **bitstream** goes to flash, from which the FPGA loads at power-up.

Steps 2 to 4 take minutes to hours, and a one-line change can fail timing. So:

- Agree the interface before either side builds on it.
- Ask for the testbench, not only the bitstream.
- A firmware version is a configuration item: identify, record and check it (Chapter 20).

### Reading a small module

The listing below is the body of the output FIFO of MiniDAQ's front-end board
(`hw/rtl/feb_out_fifo.sv`). Above it the file declares the ports (the clock, the reset,
`trigger_enable`, the input, the link, and `fifo_empty`, `level` and `overflow` for the registers)
and the state: the memory `mem`, the pointers `wr_ptr` and `rd_ptr`, and `count`. MiniDAQ does not
build it; the test `hw.rtl` simulates it against its testbench with Icarus Verilog where installed
(tool TL-26).

```{.verilog include="hw/rtl/feb_out_fifo.sv" from="wire full = count == Depth;" to="endmodule"}
```

Read it with four rules in mind:

- **`always_ff @(posedge clk)`** describes flip-flops: the whole block happens at the rising edge.
  Right-hand sides are the values *before* the edge; `<=` schedules new values for after it, so
  `count <= count + 1'b1` and `if (pop) rd_ptr <= ...` both read the old state.
- **`assign`** and **`wire`** describe logic without memory: `full`, `push`, `pop` and `out_valid`
  follow the current state.
- **Parameters** (`WIDTH`, `DEPTH_LOG2`) are fixed at build.
- **Every decision is a fact the software depends on**, so each belongs in the interface control
  document:
  - the FIFO refuses an event when full even if the link takes a word in the same cycle (`push`
    uses the old `full`);
  - a lost event sets `overflow` even if software clears it in the same cycle (the set comes
    first);
  - nothing enters while `trigger_enable` is 0;
  - `fifo_empty` is simply "the count is zero".

### A timing diagram

Here is the FIFO with a depth of 2, triggers on: each row shows the inputs before an edge and the
state after it.

| Edge | `in_valid` (data) | `out_valid` before | `out_ready` | `overflow_clear` | Word taken | `level` after | `overflow` after |
|---:|---|---|---|---|---|---:|---|
| 1 | 1 (A) | 0 | 0 | 0 | none | 1 | 0 |
| 2 | 1 (B) | 1 | 0 | 0 | none | 2 | 0 |
| 3 | 1 (C) | 1 | 1 | 0 | A | 1 | 1 |
| 4 | 0 | 1 | 1 | 1 | B | 0 | 0 |
| 5 | 1 (D) | 0 | 1 | 0 | none | 1 | 0 |
| 6 | 0 | 1 | 1 | 0 | D | 0 | 0 |

At edge 3 the FIFO is full, so C is lost and the flag is set, although A leaves in the same cycle.
D, written at edge 5, leaves only at edge 6. Figure [](#fig-ch24-waves) draws the same six edges as
waveforms.

```{.figure #fig-ch24-waves src="book/figures/tikz/ch24/waves.tex" caption="The table above as a timing diagram, the form firmware engineers draw. Inputs are shown in the clock period before the edge that samples them; level and overflow show the state after each edge." alt="Waveforms over six clock edges for in_valid carrying words A, B, C and D, out_valid, out_ready, overflow_clear, the FIFO level as a bus reading 0, 1, 2, 1, 0, 1, 0, and the overflow flag, high between edges 3 and 4. Words A, B and D leave at edges 3, 4 and 6; a note marks C lost at edge 3 because the FIFO was full." width="75%"}
```

### Checking firmware without the hardware

The testbench `hw/rtl/feb_out_fifo_tb.sv` drives the FIFO with 20,000 cycles of random events and
link, in four phases of 2,500 cycles, run twice (a slow link, a fast link twice, then the triggers
off), checks every output against a plain model, and caught both planted defects (a clear that wins
over a set, a push into a full FIFO). Exercise 24.3 writes the model in C++ for a firmware review.

`FakeBoard` (Chapter 22) does the same for the whole board. Verilator compiles SystemVerilog into
C++, so MiniDAQ's tests could run against the real RTL; cocotb gives Python testbenches
(assumption: confirm with team which simulators the firmware team uses and whether a shared
co-simulation is worth setting up).

## Handshakes and back-pressure

### Valid and ready

FPGA streams move data with a two-signal handshake: the sender drives `valid` and the data, the
receiver drives `ready`. Arm's AXI4-Stream specification states the rules for `TVALID` and `TREADY`:

1. A word moves in a cycle where `valid` and `ready` are both 1.
2. Once `valid` is 1, it stays 1 until the word has moved.
3. While `valid` is 1 and the word has not moved, the data does not change.
4. The sender does not wait for `ready` before raising `valid`; the receiver may wait for `valid`.

Rule 4 prevents a deadlock, which looks idle in a trace. Exercise 24.1 checks rules 2 and 3.

### Back-pressure, and where it must stop

A receiver that lowers `ready` pushes back, upstream, until something can wait. A photon cannot wait
for a network switch, so the board's output FIFO is where back-pressure becomes loss: it drops
events and counts them, and everything after it pushes back or counts its own drops (Chapters 3 and
23).

## Clock domains

### Metastability

A flip-flop needs its input stable in a short window around the clock edge (setup and hold). A
signal from another clock eventually changes inside that window, and the flip-flop goes
*metastable*: its output hovers between 0 and 1 for an unbounded time.

The remedy for one bit is a synchronizer: two flip-flops in a row on the receiving clock, the second
sampling the first a period later, when it has almost certainly settled. R. Ginosar's tutorial
(Further reading) gives the failure rate.

### Multi-bit values

A synchronized bit is caught old or new. A binary counter going from 7 (`0111`) to 8 (`1000`)
changes four bits, each caught on its own, so the receiver can read any of 16 values, 14 of which
the counter never held. Three remedies:

- **Gray code** for counters such as FIFO pointers: consecutive values differ in one bit. An
  asynchronous FIFO passes its pointers this way (C. Cummings' paper); Exercise 24.2 shows a late
  pointer is harmless.
- **A handshake** for an arbitrary value: hold it stable, synchronize one request bit.
- **An asynchronous FIFO** for a stream.

Figure [](#fig-ch24-gray) shows the problem and the two remedies.

```{.figure #fig-ch24-gray src="book/figures/tikz/ch24/gray.tex" caption="Crossing a clock domain. From 7 to 8, four bits of a binary counter change and a sample can read any of 16 values; in Gray code one bit changes. A two-flip-flop synchronizer gives the one changing bit time to settle." alt="Left, the binary codes 0111 and 1000 with all four bits highlighted as changing. Middle, the Gray codes 0100 and 1100 with only the first bit highlighted. Right, two flip-flops in a row on the receiving clock: the first may hover, the second has settled." width="95%"}
```

### The same problem, seen from the bus

Software meets the same problem: a 64-bit counter exposed as two 32-bit registers can carry between
the two reads, and the value is 2^32^ counts off, 67 seconds at 64 MHz. Read high, low, high, and
retry when the high half changed (Exercise 24.4), or have the firmware latch the high half when the
low half is read.

A status read made *before* a control write says nothing about the board *after* it. The run stop
depends on this.

## FIFOs: filling, draining and depth

With words arriving at rate *in* and leaving at rate *out*, a FIFO of depth *D*:

- fills from empty in *D* / (*in* - *out*) when *in* is larger;
- drains *n* words in *n* / *out* once nothing comes in;
- survives a burst of length *T* when *D* is at least (*in* - *out*) *T*.

The board's FIFO holds 4,096 words, and its link, in this book's simulation, sends 25,000 words per
second. Events at 50,000 words per second fill it in 164 ms; at 27,000 words per second, in 2.05 s;
a full FIFO drains in 164 ms once the triggers are off. That bounds how long a stop waits, so the
depth is part of the interface (Exercise 24.3). Figure [](#fig-ch24-fifo) plots both rates.

```{.figure #fig-ch24-fifo src="book/figures/plots/ch24/fifo.py" caption="The board's FIFO through a burst, from the arithmetic above. At twice the link's rate it is full in 164 ms and loses every new event; once the triggers are off it drains in 164 ms." alt="FIFO level in words against milliseconds. At 50,000 words per second the level rises linearly to the 4,096-word limit at 164 ms, stays full until the triggers go off at 400 ms, and drains to zero by 564 ms. At 27,000 words per second it rises slowly to about 800 words and drains quickly." width="75%"}
```

If the average rate in exceeds the rate out, no depth is enough.

## The interface control document

### What it contains

An interface control document (ICD) is the contract both sides are built and tested against.
MiniDAQ's is `docs/hw/icd-feb.md` (ICD-FEB), a controlled document (Chapter 16) the software lead
owns and the firmware lead co-signs:

| Section | Answers |
|---|---|
| Scope | Which interfaces (control path, data path, sequences, versions), and what is out of scope |
| Terms | What a word, the output FIFO, "drained" and a cycle mean |
| Versions and compatibility | Which firmware implements which register map and data format, and which the software accepts |
| Control path | Access width and alignment, access types, what an absent board looks like, timing |
| Sequences | Power-up, run start, run stop, fault and acknowledgment, step by step, with who does what |
| Data path | The datagram format, order and numbering, what happens when the FIFO is full |
| Responsibilities | For each failure, what the firmware does and what the software does |
| Open items | What is not yet decided, with an owner |
| Verification | Which test shows each statement |

A useful ICD is **specific** ("sets `fifo_empty` only when the last word has left the board" is
testable), **lists what is open** (whether `fifo_empty` includes the link's own buffer) and is
**traced**: section 9 names the test of every statement, and SRS-HW-011 to SRS-HW-015 point back to
it.

### Three versions

The ICD relates three versions:

- the **firmware version** in `fw_version`, MAJOR.MINOR.PATCH;
- the **register map version** in `hw/feb.toml`, which this chapter moves to 1.1 with
  `status.fifo_empty`, `error_flags.fifo_overflow` and the register `fifo_level`;
- the **data format version** in every datagram's header (Chapter 9).

Firmware 1.0 and 1.1 implement register map 1.0, without FIFO status; firmware 1.2 and later 1.x
implement map 1.1. MiniDAQ 0.5 accepts 1.2 and later 1.x only.

### Checking the firmware at run time

The slow control reads `fw_version` from every board in every cycle and latches a fault on
unsupported firmware before it believes any other register of that board (SRS-HW-011, risk control
RC-31):

```{.cpp include="minidaq/src/hw/slow_control.cpp" snippet="firmware-check"}
```

Three choices are deliberate:

- **Every cycle**, because a board can be reflashed while the software runs
  (`SlowControl.RefusesFirmwareItWasNotWrittenFor`).
- **Another major version is not believed at all**: the same address may hold another quantity.
- **The supported versions are compiled in** (`SlowControlSettings`); a configuration could widen
  them to firmware nobody verified.

Release notes name the supported firmware; the status reports each board's.

::: box-regulated
- **The ICD is a design output**, controlled like the SRS: IEC 62304 expects the requirements and
  the architecture to identify hardware interfaces.
- **Firmware is part of the device.** Whether FPGA firmware follows IEC 62304 or the hardware design
  process decides which records the firmware team keeps (assumption: confirm with team). Either way,
  the firmware and software versions verified together are a configuration item, and the software's
  check enforces it.
- **A refused board is a safe state**: bias and triggers off, the reason shown ("firmware 1.1.3 is
  not supported: this software needs 1.2 or a later 1.x"), and no run starts.
:::

## A run's edges

### Start: the pipeline first, then the triggers

A board sends data while `trigger_enable` is set, and data that arrives before the pipeline reads
can overflow the socket buffer (Chapter 23). So start the pipeline, then the triggers; the slow
control owns the registers, so the service asks it.

```{.cpp include="minidaq/src/control/acquisition_service.cpp" snippet="start-sequence"}
```

```{.cpp include="minidaq/include/minidaq/hw/slow_control.hpp" snippet="trigger-api"}
```

`set_triggers` wakes the slow control at once instead of after up to a period (100 ms). The monitor
waits for `triggers_are(true)` and faults the run after the trigger timeout, 2 s by default
(SRS-HW-012); otherwise boards that ignored the request would give an empty run judged complete
(`HardwareService.ARunWhoseBoardsDoNotSwitchTheirTriggersOnEndsInAFault`).

### Stop: the triggers off, then wait for the boards

At a stop: triggers off, wait until every board has drained, then stop the pipeline.

```{.cpp include="minidaq/src/control/acquisition_service.cpp" snippet="stop-sequence"}
```

The monitor, every 20 ms, watches for the drain:

```{.cpp include="minidaq/src/control/acquisition_service.cpp" snippet="board-sequence"}
```

The subtle part is "drained". A cycle reads every register, then writes, so the cycle that switches
the triggers off read `fifo_empty` *before* the write; it marks the FIFO unknown, and only a later
cycle can say the board is drained. From the cycle of `minidaq/src/hw/slow_control.cpp`:

```{.cpp include="minidaq/src/hw/slow_control.cpp" from="if (triggers != s.triggers) {" to="=}"}
```

`SlowControl.SwitchesTheTriggersWhenAskedAndSaysWhenItHasDone` checks that `drained()` stays false
after the write although the FIFO was empty. Figure [](#fig-ch24-edges) shows both sequences.

```{.figure #fig-ch24-edges src="book/figures/tikz/ch24/edges.tex" caption="A run's edges. At a start the pipeline comes first; at a stop the triggers go off and a later cycle, not the one that wrote, confirms the drain." alt="Two rows of four steps. Start: start the pipeline, set triggers on, a cycle writes trigger_enable, triggers_are on and running, with a fault if not within 2 s. Stop: set triggers off, a cycle writes off and marks the FIFO unknown because its read came before its write, a later cycle reads fifo_empty, stop the pipeline, with incomplete if the drain times out." width="90%"}
```

### What the stop costs

`measurements/ch24/run_sequence.py` runs the server with two simulated boards, five runs of about 1
s per scenario, and times each stop from `stop` to `configured` in the audit trail. Board 1's link
is always 50 times faster than its events; board 2 has the scenario's rates.

| Scenario | Stop to configured, ms (min / median / max) | Board 1's FIFO at stop, words | FIFO overflows | Drain timeouts | Complete runs |
|------------------------------|---------------------:|--------------:|------------:|-----------:|-----------|
| No hardware | 3 / 15 / 21 | n/a | n/a | n/a | 5 of 5 |
| Link 50 times faster than the events | 123 / 137 / 140 | 0 | 0 | 0 | 5 of 5 |
| Backlog of 2,000 words | 123 / 132 / 138 | 2,000 | 0 | 0 | 5 of 5 |
| FIFO overflows (50,000 in, 25,000 out) | 221 / 224 / 236 | 4,096 | 11 | 0 | 0 of 5 |
| Link stalled (drain timeout 500 ms) | 523 / 538 / 539 | 4,096 | 10 to 12 | 5 | 0 of 5 |

- Without boards: the pipeline's drain plus up to one 20 ms monitor period.
- With boards, the woken cycle switches the triggers off and the next, 100 ms later, confirms the
  drain: about 120 ms. A backlog of 2,000 words drains in 80 ms, inside that period.
- A full FIFO takes 164 ms to drain, so the second cycle confirms it: about 220 ms.
- A stalled link never drains: the stop waits for the drain timeout and marks the run incomplete.

All 20 runs with boards were judged correctly. Figure [](#fig-ch24-stops) shows the steps.

```{.figure #fig-ch24-stops src="book/figures/plots/ch24/stops.py" caption="How long a stop takes, five runs per scenario. The steps are the slow control's cycles: one for a drained board, two for a full FIFO, the timeout for a stalled link." alt="Range plot of the time from stop to configured for five scenarios: no hardware about 15 ms; a fast link and a backlog of 2,000 words about 135 ms; FIFO overflows about 224 ms; link stalled about 538 ms. The first three are complete runs, the last two incomplete. Dotted lines mark one and two slow-control cycles." width="80%" inputs="measurements/ch24/run_sequence.txt"}
```

ADR 0019 accepts at least one slow-control period per stop.

### Losses the board reports

Two more losses now count in the integrity verdict (SRS-HW-015, risk control RC-30): each board's
FIFO overflows since its triggers went on, counted and cleared every cycle, and a drain that ran out
of time, shown as `/hardware/boards/N/fifo_overflows` and `/hardware/drain_timeouts` next to
Chapter 23's `socket_drops`. The overflow count is a lower bound: one flagged cycle may stand for
one lost event or a thousand.

### Register map 1.2: time markers and the datagrams sent

Two gaps share one remedy, because the board knows what the host cannot. A silent detector leaves
its last coincidences waiting in Chapter 10's sorter until the run ends (MDQ-PR-007), and loss after
the last datagram leaves no trace on the host (Chapter 23). Firmware 1.3 adds register map 1.2 for
both (CR-0026, ADR 0033): a bit `control.marker_enable`, a register `marker_interval` in
microseconds, and a read-only counter `datagrams_sent`, all additions that older boards ignore.

A **time marker** is a word that says no later word of this board has an earlier time. MDQ-P1 has
room: crystal IDs go up to 32,767 and the scanner has 18,432 crystals, so a word with crystal 32767
and the saturated energy code is never a single (MDQ-P1 revision 1.1):

```{.cpp include="minidaq/include/minidaq/format/packed_single.hpp" snippet="marker"}
```

An older decoder drops it as an invalid crystal. The new one reads its time through the same
unwrapper, keeps the latest (SRS-FMT-014), and counts markers apart from invalid words, which the
verdict counts as a loss. `StreamDecoder::decode`, in `minidaq/src/format/packed_single.cpp`, hands
every word that is not a single to `not_a_single`, which tells a marker from an invalid crystal:

```{.cpp include="minidaq/src/format/packed_single.cpp" from="std::size_t StreamDecoder::decode(" to="=}"}
```

The first version tested for a marker before the crystal ID, and the release checks of 1.3.0
measured the decoder 16% slower than in 1.2.0, failing Chapter 20's regression gate (MDQ-PR-070).
Behind the crystal test it was still more than 10% slower: the compiler assumed a store through
`out` might write a decoder member (a `Single` holds a `std::uint32_t`, like `num_crystals_`) and
reloaded the state every word. The version above works on local copies, a cost no functional test
sees.

The marker travels as a field of the batch, never as a single. Calibration moves each single by its
crystal's offset, so a single stamped after the marker can come out earlier; the sort stage moves
the marker back by the largest offset and releases the singles below it (SRS-PIPE-013). The pair
stage then tells the sorter:

```{.cpp include="minidaq/src/processing/coincidence_sorter.cpp" snippet="advance"}
```

Figure [](#fig-ch24-marker) follows one marker through the board, the calibration and the sorter.

```{.figure #fig-ch24-marker src="book/figures/tikz/ch24/marker.tex" caption="A time marker from the board to the sorter. The calibration moves each single by its crystal's offset, so a single stamped after the marker can come out earlier than it; the sort stage moves the marker back by the largest offset, and the sorter closes every window that ends before it." alt="Three time lines. The board's words in raw time: singles as thin ticks and a thick marker t m, with the note no later word of this board is earlier. After the calibration: the singles have moved a little each way, one single stamped after the marker now lies before the marker's old place, and an arrow moves the marker back by the largest offset. The sorter's windows: three windows that end before the moved marker are closed by advance; one window that reaches past it stays open." width="95%"}
```

`advance` closes the windows that no single at or after the promised time could join, and moves no
window boundary, so the coincidences and counters are those without markers (SRS-SRT-014).
`Pipeline.MarkersChangeNoCoincidence` tests that, with and without a calibration whose offsets
differ; without the shift it fails with 246 singles out of order. A wrong promise ends the run in a
fault, a single below a marker being out of order (RC-07). ICD-FEB version 3 asks the firmware team
to confirm that the marker is inserted after any reordering of the board's words.

The slow control switches markers on with the triggers and reads `datagrams_sent`, reset at
trigger-on, every cycle (SRS-HW-016); the verdict compares the boards' sum with what the link
delivered or found missing (SRS-HW-017, RC-30). After `assess_integrity`
(`minidaq/src/control/run_integrity.cpp`) has summed every board's `datagrams_sent` into `sent`:

```{.cpp include="minidaq/src/control/run_integrity.cpp" from="const json& delivered = (*det)[\"packets_delivered\"];" to="=}"}
```

Two choices are deliberate:

- It runs only when every board reports a count, so firmware 1.2 keeps the old checks.
- A tail drop is counted twice, as `socket_drops` and here; the run is incomplete either way.

Each board's status shows `markers` and `datagrams_sent` (control API 2.5), null without map 1.2.
The simulated board counts datagrams from its FIFO model, 182 words each, not from `minidaq_send`'s
link, so it reports firmware 1.2.0 unless told otherwise (open in ICD-FEB);
`minidaq_send --marker-interval-us N` puts markers on the simulated link.

## What belongs on which side

Moving a function across the boundary later changes the ICD and both code bases, so decide once, by
five criteria:

- **Time scale.** Nanoseconds from an event or microseconds from a fault: firmware. A 100 ms loop:
  software.
- **Data rate.** Firmware turns a pulse into one word; raw samples would multiply the link's rate.
- **Change.** Calibration, policies and formats change more cheaply in software.
- **Independence.** A protection that must work when software has crashed goes in firmware or
  hardware, with a stricter software limit on top.
- **Visibility.** A function that must be explained afterwards favors software, or firmware that
  reports what it did.

Applied to MiniDAQ's board:

| Function | Where | Why |
|---|---|---|
| Timestamp, energy, crystal of each single | firmware | nanoseconds, and the data reduction |
| Output FIFO, drop-and-count on overflow | firmware | the front cannot be back-pressured |
| Overtemperature (60 C) and overcurrent cut-off | firmware | works without software; independent layer |
| Temperature alarm (40 C), bias law, setpoint limits | software | slow, calibrated, configurable, a second layer |
| Run sequencing | software, with firmware status bits | orchestration across boards; firmware reports its state |
| Coincidence sorting across boards | software in MiniDAQ | needs every board's singles; many scanners do it in a central FPGA instead |
| Loss accounting | both | each side counts what only it can see; the software judges |

::: box-mistakes
- **Keeping the interface in people's heads.** If it is not in the ICD, it does not exist for the
  other team.
- **Accepting a bitstream without its testbench.** The simulations are the firmware's evidence.
:::

::: box-askteam
1. Is there an interface control document with the firmware, who owns it, and when was it last
   reviewed against what is built?
2. How does the software know each board's firmware, and what does it do with an unverified version?
3. In which order does a run stop, and how does the software know a board has sent everything?
4. Which firmware counters of lost events are in the integrity verdict?
5. Which simulator does the firmware team use, and can the software's tests run against the RTL?
6. Which values cross clock domains or are wider than a register, and how is each read safely?
:::

## Exercises {.unnumbered}

**Exercise 24.1 (M): Check a valid/ready handshake.** *Goal:* from a recorded stream, count the
transfers, stalls and idle cycles and the longest back-pressure, and report every violation of the
handshake's rules 2 and 3 with its cycle. *Time:* 45 minutes. Files: `exercises/ch24/e1_handshake/`.

**Exercise 24.2 (E): Gray code across clock domains.** *Goal:* encode and decode Gray code, count
the bits that change, and compute how many words the read side of an asynchronous FIFO may read from
a synchronized write pointer. *Time:* 30 minutes. Files: `exercises/ch24/e2_gray_code/`.

**Exercise 24.3 (M): The board's output FIFO, cycle by cycle.** *Goal:* model
`hw/rtl/feb_out_fifo.sv` in C++, edge by edge, and compute the time to fill, the drain time and the
depth for a burst. *Time:* 60 minutes. Files:
`exercises/ch24/e3_out_fifo/`.

**Exercise 24.4 (M): A counter wider than a register.** *Goal:* read a 64-bit counter exposed as two
32-bit registers while it keeps counting, without ever returning a torn value. *Time:* 45 minutes.
Files: `exercises/ch24/e4_split_counter/`.

## MiniDAQ milestone: the boards' firmware under contract {.unnumbered}

::: box-milestone
**Goal.** The boards' firmware interface is written down and checked: an ICD, register map 1.1, a
firmware check every cycle, triggers on after the pipeline starts, a stop that waits for every board
to drain, and a verdict that counts the boards' losses. **Start:** tag `ch23`. **End:** tag `ch24`.
:::

1. Write change request CR-0010 and ADR 0019; add SRS-HW-011 to SRS-HW-015 and extend SRS-HW-004,
   SRS-HW-007 and SRS-HW-010 (SRS version 13); add risk controls RC-30 (H-01) and RC-31 (H-10);
   update the architecture description (version 10).
2. Write `docs/hw/icd-feb.md` and add it to the controlled documents of the design file.
3. Move `hw/feb.toml` to version 1.1 and regenerate the header and the table; give `FakeBoard` a
   firmware version, an output FIFO with its rates and the fault `stalled_link`.
4. In the slow control: the firmware check, `set_triggers` with a wake-up, `triggers_are`, `drained`
   with the reading after the write, the overflow count, and bias and triggers off in one write on a
   fault.
5. In the service: the start and stop sequences with their timeouts, triggers off at a fault, at the
   end of a finite run and at a reset, the new status fields (control API 2.3), the losses in the
   verdict, and the hardware description 1.1 with the run's timeouts.
6. Add the measurement `measurements/ch24/run_sequence.py`, the listing `hw/rtl/` with its
   testbench and the test `hw.rtl`, and Exercises 24.1 to 24.4.

**Definition of done.** `ci/run_all.sh` is green on all six presets and static analysis reports
nothing; the trace matrix shows SRS-HW-011 to SRS-HW-015 tested; the measurement judges every run
correctly; every starter of the chapter fails. Tag `ch24`.

## Summary {.unnumbered}

- An FPGA is a circuit and firmware changes are slow: agree the interface first; ask for the
  testbench.
- Back-pressure becomes counted loss at the first FIFO, which fills in D / (in - out) and drains in
  n / out, bounding a stop.
- A multi-bit value crossing clocks tears, and so does a counter wider than a register: read high,
  low, high.
- An ICD records versions, sequences, responsibilities and open items, each with a test. Check the
  firmware version every cycle.
- Start the pipeline before the triggers; stop it after every board has drained, judged from a
  reading made after the triggers went off.

## Further reading {.unnumbered}

- Arm, *AMBA 4 AXI4-Stream Protocol Specification*, ARM IHI 0051A, 2010: the valid/ready
  handshake rules in their most widely used form.
- C. E. Cummings, "Simulation and Synthesis Techniques for Asynchronous FIFO Design", SNUG San
  Jose 2002: Gray-coded pointers and the full and empty conditions, with code.
- C. E. Cummings, "Clock Domain Crossing (CDC) Design & Verification Techniques Using
  SystemVerilog", SNUG Boston 2008: synchronizers, multi-bit crossings and how to verify them.
- R. Ginosar, "Metastability and Synchronizers: A Tutorial", *IEEE Design & Test of Computers*
  28(5), 2011: the failure rate of a synchronizer, with the formula.
