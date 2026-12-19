# Readout electronics and the event stream {#ch09}

::: box-why
The readout is the boundary between the electronics team and the software. Everything the DAQ
knows about a photon arrives in a few bits of a hardware word, through ASICs, FPGAs and links that
each have their own clocks, buffers and failures. A 2% drop in coincidence rate can be physics, a
firmware threshold, a wrapped time stamp, a drifting clock, or a socket buffer the kernel quietly
made smaller. This chapter teaches you to read an event-word specification, reason about clocks
and rollover, and build a link that accounts for every packet.
:::

**A day in the life.** A long phantom acquisition shows short dips of a few percent in the
trues, at the highest activities only. The physicists suspect dead time. The link counters in the
status report say otherwise: a few hundred lost packets, and as many "receive buffer errors" in
the operating system. The configuration asked for an 8 MiB socket buffer, the kernel's limit was
4 MiB, and at peak rate the acquisition thread was descheduled just long enough to overflow it.
The fix is one line of system configuration and one line in the installation checklist.

**Before you start.** Chapters 1 and 2 (strong types, the MDQ-P1 word), Chapter 3 (threads and
queues), Chapter 6 (ports and adapters, the configuration format) and Chapter 8 (the detector chain
and the simulator). Basic familiarity with sockets helps; the chapter explains what it uses.
Reading: about 3 hours. Exercises: 6 to 8 hours. Milestone: 5 hours.

## From a pulse to a time stamp and an energy

### The intuition

Chapter 8 ended at the photodetector's pulse. Its *start* is the time of the interaction, and
its *size* the energy deposited. A front-end circuit reduces each pulse to these two numbers, at
tens of thousands of pulses per second per channel. How it does so decides which errors your
software must correct.

### Timing: leading edge, walk and constant fraction

The simplest timing circuit time-stamps the moment the pulse crosses a fixed threshold, the
*leading edge*. A small pulse rises more slowly, so it crosses later: *time walk*. Figure
[](#fig-ch09-time-walk) shows it on the pulse model of Exercise 9.4 (a 0.5 ns rise, a 40 ns
decay).

```{.figure #fig-ch09-time-walk src="book/figures/plots/ch09/time_walk.py" inputs="exercises/ch09/e4_time_walk/solution/time_walk.py" caption="Leading-edge timing walks with amplitude; constant-fraction timing does not. Pulse model of Exercise 9.4 (a 0.5 ns rise, a 40 ns decay), threshold exaggerated to 10% so that the walk is visible." alt="Two line charts of pulse amplitude against time from 0 to 3 ns for pulses of 150, 300 and 511 keV. Left: with a fixed threshold drawn as a dashed line, the three pulses cross it at visibly different times, the smallest pulse last. Right: with a constant-fraction trigger at 20% of each pulse's peak, all three trigger points line up at the same time." width="100%"}
```

With a threshold at 2% of a 511 keV pulse, a 100 keV pulse crosses 44 ps later: a large
fraction of a 300 ps coincidence time resolution, and a bias on every pair whose photons
deposited different energies. There are three remedies:

- A *walk correction* in software subtracts a measured, energy-dependent delay.
- A *constant fraction discriminator* (CFD) triggers at a fixed fraction of each pulse's own
  peak, which removes the walk for a fixed pulse shape.
- A *very low threshold*, at the first few optical photons, keeps the walk small.

Fast SiPM front ends commonly use the last and correct the rest in software.

### Energy: charge integration and time over threshold

The pulse's *charge*, integrated over a gate and digitized, is a *QDC* (charge-to-digital
converter) measurement: close to linear until the SiPM saturates. A cheaper alternative is *time
over threshold* (ToT): how long the pulse stays above the threshold, which needs only a second
time stamp. On the exponential tail it grows with the logarithm of the amplitude: doubling the
energy adds τ_decay · ln 2 (27.7 ns for a 40 ns decay) at 30 keV as at 300 keV. A ToT energy
needs a per-channel calibration curve before an energy window means anything (Figure
[](#fig-ch09-tot)).

```{.figure #fig-ch09-tot src="book/figures/plots/ch09/tot.py" inputs="exercises/ch09/e4_time_walk/solution/time_walk.py" caption="Time over threshold on the same pulse model, with a threshold at 2% of a 511 keV pulse. Left: how long three pulses stay above it. Right: ToT against energy is logarithmic, so a ToT energy needs a calibration curve per channel." alt="Left: three exponentially decaying pulses of 100, 250 and 511 keV above a low dashed threshold, with double arrows below marking how long each stays above it, from about 91 ns to about 156 ns. Right: a curve of time over threshold against deposited energy from 0 to 700 keV that rises steeply and then flattens, with marked points at 100 keV 91 ns, 200 keV 119 ns and 400 keV 147 ns." width="100%"}
```

### Front-end ASICs

A front-end ASIC serves tens of channels. PETsys Electronics' TOFPET2 has 64 and gives a time
stamp and either a charge or a ToT value per event (Bugalho et al. 2019); Weeroc's PETIROC family
is another. Per event, any such ASIC outputs a channel number, a coarse and a fine time, an
energy value, and sometimes flags. An FPGA collects many ASICs and packs the events into the
words and packets the acquisition PC receives.

::: box-mistakes
- **Treating a time stamp as the photon's arrival time.** It has a channel-dependent delay as
  well as the walk. Calibrate both before comparing channels.
- **Calibrating once.** Photodetector gains change with temperature and bias voltage. A
  calibration is a function of operating conditions, and the DAQ must record which calibration
  was applied to which data.
:::

## Time stamps: coarse, fine and clocks

### The intuition

A time stamp's coarse part counts clock ticks of a few nanoseconds, and a *fine* part
interpolates within a tick. A counter wraps. And every board has its own oscillator, so two
boards agree only if something makes them agree. Each fact causes bugs that look like physics.

### Coarse counters and fine interpolation

A *time-to-digital converter* (TDC) measures where within a tick an edge arrived: with a tapped
delay line, a ring oscillator, or a capacitor charged until the next clock edge. Its bins are not
equally wide (*differential nonlinearity*), and the widths drift with temperature. A fine-time
calibration measures each bin by feeding random edges and counting each code. The decoder then
computes

> time = coarse × tick + calibrated_fine(code)

MDQ-P1 (Chapter 2) is idealized: a 28-bit coarse counter with a 5.12 ns tick and 1,024 equal 5
ps fine bins. Exercise 9.1 decodes a word with a 40-bit coarse part, closer to a real TDC. Figure
[](#fig-ch09-timestamp) puts the two parts together.

```{.figure #fig-ch09-timestamp src="book/figures/tikz/ch09/timestamp.tex" caption="A time stamp in two parts: the coarse counter says in which clock tick the pulse's edge arrived, the fine code where in that tick." alt="A square-wave clock with ticks numbered 0 to 6 above a detector pulse whose rising edge falls between ticks 3 and 4. Below, a bar spanning tick 3 is filled up to the edge and labeled fine code, where in the tick, with the note 1,024 bins of 5 ps in MDQ-P1. The formula below reads time equals coarse times tick plus calibrated fine of code, 3 times 5.12 ns plus 3.55 ns equals 18.91 ns." width="100%"}
```

### Rollover

MDQ-P1's 38-bit time code wraps every 2^38^ × 5 ps = 1.374 s. Exercise 9.1's wraps every 2^40^
ticks of 5.12 ns: 5,629.5 s, about 94 minutes. The rare wrap is the dangerous one: a bug that
appears only after 94 minutes survives every one-hour test.

The rule "the counter went backwards, so it wrapped" fails as soon as words arrive slightly out of
order, as they do when an FPGA merges an ASIC's channels. One word 5 µs late would add a full
wrap period to every later time stamp. The correct rule compares the step with half the range:

- A step back of more than half the range is a wrap.
- A smaller step back is a late word.
- A step forward of more than half the range is a late word from before the latest wrap.

This is MiniDAQ's `TimeUnwrapper` from Chapter 2:

```{.cpp include="minidaq/include/minidaq/format/packed_single.hpp" snippet="unwrap"}
```

The rule holds while the stream is ordered to within half a wrap period (0.69 s for MDQ-P1), and
while less than that is lost at once. Figure [](#fig-ch09-halfrange) draws it; sequence numbers
use the same rule.

```{.figure #fig-ch09-halfrange src="book/figures/tikz/ch09/halfrange.tex" caption="The half-range rule for any counter that wraps: the difference, taken modulo the range and read as a signed number, says ahead or behind. It holds while the data are in order to within half the range." alt="A circle stands for the whole range of a wrapping counter, with the last value seen at the top. The right half is shaded green and labeled ahead, a forward step of less than half the range. The left half is shaded orange and labeled behind, a backward step of less than half the range, such as a late word or a reordered packet. A dashed vertical line through the circle marks the limit at half the range." width="85%"}
```

### Clocks across boards

Two boards' counters can differ by an *offset* and a *drift*. Crystal oscillators are accurate
to tens of parts per million: two boards 20 ppm apart disagree by 20 µs after one second, 5,000
coincidence windows. Most scanners distribute a common reference clock, lock each board to it
with a phase-locked loop, and reset all counters with a sync pulse; only a fixed offset per board
remains for calibration. Larger systems synchronize over the network with IEEE 1588 PTP or White
Rabbit (Serrano et al. 2009). Either way, the software must *detect* a loss of synchronization.
Exercise 9.3 corrects two boards 20 ppm apart from periodic sync pulses, and estimates the drift
from the coincidences alone:

```{.cpp include="exercises/ch09/e3_clock_drift/solution/clock_drift.cpp" snippet="correct"}
```

The second half is the more useful. True coincidences average to zero time difference, so the
peak of t~B~ − t~A~ sits at the boards' relative offset, and moves if one drifts. A histogram per
second shows a drift of 1 ns per second (1 part per billion) at once. The DAQ can run this check
on every acquisition (Figure [](#fig-ch09-drift)).

```{.figure #fig-ch09-drift src="book/figures/plots/ch09/drift.py" caption="A drifting board seen in the data: the peak of t~B~ − t~A~ for coincidences between two boards, one histogram per second, for a drift of 1 ns per second. An illustration (Gaussian peaks of 300 ps FWHM on a flat background), not a measurement." alt="Four histograms of the time difference between two boards, each a narrow peak about 300 ps wide on a flat background, labeled 1 to 4 for the first four seconds of a run. The peaks sit at about minus 600, 400, 1,400 and 2,400 picoseconds: each second the peak moves by 1 ns, much more than its own width." width="85%"}
```

::: box-mistakes
- **"The counter went backwards, so it wrapped."** True only for perfectly ordered data. Use the
  half-range rule, and test it with late words on both sides of a wrap.
- **Testing rollover by waiting for it.** Every decoder needs a test hook that starts the
  counter just before the wrap.
- **Unit drift.** Times in 5 ps codes, in coarse ticks and in picoseconds are all integers. Keep
  them in different types (Chapter 1's strong types) and convert in one place.
:::

## Reading a hardware event-word specification

### What a specification must say

Before writing a decoder, check that the firmware's specification answers every question below.
The unanswered ones become bugs.

- **Bit numbering and field boundaries.** Which bit is bit 0? "Bits 49 to 10" is unambiguous;
  "the next 40 bits" is not.
- **Byte order.** Network protocols traditionally use big-endian; many FPGAs and every x86 host
  use little-endian.
- **Units and scale**, including whether the fine time is calibrated and energy is in ADC counts
  or keV.
- **Word types:** data, status, sync, error, and what the decoder does with each.
- **Reserved bits.** Accepting non-zero reserved bits today makes a future format change
  undetectable.
- **Ranges and invalid values**, such as a saturated energy.
- **Versioning**, and which changes need a new version.
- **Ordering guarantees:** per channel, per ASIC, per board, and by how much.

### MDQ-R1: MiniDAQ's readout packet

MiniDAQ's simulated boards send MDQ-P1 words in UDP datagrams, one MDQ-R1 *packet* each. Its
specification, the header comment of `readout_packet.hpp`, answers every question above:

```{.cpp include="minidaq/include/minidaq/format/readout_packet.hpp" snippet="header"}
```

Each field has a reason:

- The *magic* "MDQR" makes a stray datagram fail on its first four bytes.
- The *version* lets old readers refuse new packets.
- The *flags* carry the end of stream; undefined bits must be zero.
- The *source* identifies the link.
- The *sequence number* increases by one per packet per source, which makes loss, reordering and
  duplication visible.
- The *word count* must agree exactly with the datagram length, and the reserved field must be
  zero.

The parser checks each, in that order, and never reads past the end of the datagram:

```{.cpp include="minidaq/src/format/readout_packet.cpp" snippet="parse"}
```

### Worked example: a packet by hand

The start of a datagram, as a packet capture shows it:

```text
4d 44 51 52  01  00  02 00  f0 ff ff ff  02 00  00 00
e8 03 00 00 00 fe 01 07  01 a0 0f 00 c0 ff a8 48
```

Bytes 0 to 3 are "MDQR". Byte 4 is version 1, byte 5 the flags (0). Bytes 6 and 7,
little-endian, are source 2. Bytes 8 to 11 are sequence number 0xFFFFFFF0, sixteen packets before
the wrap. Bytes 12 and 13 say two words follow, so the datagram must be exactly 16 + 2 × 8 = 32
bytes; a 33-byte datagram is rejected as `bad_length`. Bytes 14 and 15 are the reserved zeros.
The first word, read little-endian from byte 23 down to byte 16, is 0x0701FE00000003E8: crystal
896, energy code 2,040 (1,020 keV, almost saturated), and time code 0x3E8 = 1,000, 5,000 ps after
the last wrap. (The first attempt to type these bytes by hand was wrong, which is the point.)
Decoding one packet by hand is the fastest way to learn whether you and the firmware engineer
read the table the same way. Figures [](#fig-ch09-packet) and [](#fig-ch09-word) show the same
bytes as fields.

```{.figure #fig-ch09-packet src="book/figures/tikz/ch09/packet.tex" caption="The worked example's datagram: the 16-byte MDQ-R1 header and its two words. The parser checks the fields from left to right and never reads past the end." alt="A row of boxes for the bytes of an MDQ-R1 datagram with byte offsets above them: magic MDQR at 0 to 3, version 1 at 4, flags 0 at 5, source 2 at 6 and 7, sequence 0xFFFFFFF0 at 8 to 11, count 2 at 12 and 13, reserved 0 at 14 and 15, then word 0 from byte 16 and word 1 from byte 24. A brace marks the 16-byte little-endian header, another the count times 8 bytes of words, with the note that the length must be exactly 16 plus 8 times count." width="100%"}
```

```{.figure #fig-ch09-word src="book/figures/tikz/ch09/word.tex" caption="The first word of the worked example as an MDQ-P1 single: 15 bits of crystal, 11 of energy and 38 of time code, bit 63 on the left." alt="A 64-bit word drawn as a bar with bit 63 on the left and bit 0 on the right, split into three fields: crystal, 15 bits, from bit 63 to 49; energy, 11 bits, from bit 48 to 38; and time code, 38 bits in 5 ps units, from bit 37 to 0. Below, the example value 0x0701FE00000003E8 decodes to crystal 896, energy 2,040 which is 1,020 keV, and time code 1,000 which is 5,000 ps after the last wrap." width="100%"}
```

::: box-mistakes
- **C++ bit-fields for a wire format.** Their layout, order and padding are
  implementation-defined. Use shifts and masks on fixed-width unsigned integers (Chapter 2).
- **`reinterpret_cast` of the datagram buffer to a struct.** It assumes byte order, padding and
  alignment, and breaks the aliasing rules. Assemble integers from bytes, as `load_le` does.
- **Accepting unknown versions or flags "to be robust".** Here, robustness means refusing what
  you do not understand, and counting it.
:::

## Data links

### The intuition

The link's bandwidth, whether it can lose or reorder data, and what happens when the receiver
is slow all shape your software. Gigabit and 10-Gigabit Ethernet carrying UDP are common: an FPGA
can send UDP without a network stack, and standard tools work. PCIe and optical links are the
alternatives. Figure [](#fig-ch09-hardware) shows where the link sits.

```{.figure #fig-ch09-hardware src="book/figures/tikz/ch09/hardware.tex" caption="The readout in hardware, drawn, not to scale. Each front-end board measures its blocks' pulses in ASICs, packs event words in an FPGA and sends UDP packets on its own Ethernet link; a switch gathers the links onto the acquisition PC's 10 GbE network card. A clock board gives every board the same reference (Chapter 38)." alt="A block diagram. On the left, front-end boards numbered 1 to n, each holding detector blocks of crystals and SiPMs, two ASICs, an FPGA and an Ethernet port. A clock board above sends a dashed line to every board. Each board's port has its own link to an Ethernet switch in the middle, and one 10 GbE link runs from the switch to the network card of the acquisition PC on the right, which has two CPUs and runs the sorter, the writer and the rest of MiniDAQ." width="100%"}
```

### Why UDP

UDP (RFC 768) does not retransmit, reorder, slow the sender down, or guarantee delivery. TCP's
guarantees cost what a DAQ cannot pay: a retransmission stalls all data behind the lost segment
(head-of-line blocking), and the FPGA would have to buffer every unacknowledged byte while photons
keep arriving. So readout links use UDP and make loss *visible*: every packet has a sequence
number, and the receiver counts what is missing.

### The link budget

Each Ethernet frame adds 14 bytes of header, 4 of checksum, 8 of preamble and 12 of inter-frame
gap; IPv4 adds 20 and UDP 8. A full MDQ-R1 packet of 182 words, 1,472 bytes of UDP payload, takes
1,538 bytes of wire time. Exercise 9.5 turns that into the numbers that matter:

```{.python include="exercises/ch09/e5_link_budget/solution/link_budget.py" snippet="wire"}
```

| Words per packet | Wire bytes per single | Singles/s, 1 Gbit/s | Singles/s, 10 Gbit/s | Packets/s at 10 M singles/s |
|---------:|----------:|----------:|----------:|-------------:|
| 182 | 8.45 | 14.8 M | 148 M | 54,945 |
| 32 | 10.56 | 11.8 M | 118 M | 312,500 |

: Ethernet link budget for MDQ-R1 (8-byte words, 16-byte header, IPv4, no VLAN tag).

At 10 M singles/s, one Gigabit link is 68% full: too little margin. A scanner of that class
uses 10 GbE, several links, or coincidence filtering in the FPGA. The packet rate matters as much
as the byte rate, because the CPU pays per packet. Jumbo frames (a 9,000-byte MTU) hold over a
thousand words, which is why MDQ-R1 allows up to 1,024. Figure [](#fig-ch09-wire) shows where the
1,538 bytes go.

```{.figure #fig-ch09-wire src="book/figures/tikz/ch09/wire.tex" caption="One full MDQ-R1 packet on the Ethernet wire, to scale, with the overhead enlarged above it. The overhead is small per packet; the packet rate is what costs the receiving CPU." alt="A long bar to scale shows a 1,538-byte Ethernet frame almost filled by 182 MDQ-P1 words, 1,456 bytes of singles. An enlarged strip above shows the thin slices at its edges: preamble 8 bytes, Ethernet header 14, IPv4 header 20, UDP 8 and MDQ-R1 header 16 at the start, and the frame checksum 4 and inter-frame gap 12 at the end. The total works out to 8.45 bytes of wire time per single." width="100%"}
```

### Sequence numbers and serial arithmetic

A 32-bit sequence number at 55,000 packets per second wraps after 21 hours; a 16-bit one after
1.2 seconds. *Serial number arithmetic* (RFC 1982) works across the wrap: subtract modulo 2^32^
and read the result as signed:

```{.cpp include="minidaq/include/minidaq/format/readout_packet.hpp" snippet="serial"}
```

Since C++20 that conversion is defined as modular. Exercise 9.2 builds a monitor on the same
idea for a 16-bit counter:

```{.cpp include="exercises/ch09/e2_link_monitor/solution/link_monitor.cpp" snippet="monitor"}
```

::: box-mistakes
- **Unsigned gap arithmetic.** `uint16_t(seq - expected)` for a packet one behind is 65,535, and
  a naive monitor counts 65,534 lost packets. Convert to signed, then compare.
- **Choosing TCP "to be safe".** When the receiver falls behind, the detector's buffers overflow
  instead, where nobody counts.
- **Ignoring IP fragmentation.** A datagram larger than the path's MTU is split into fragments,
  and losing one loses the whole datagram. Keep packets within the MTU, which is why MDQ-R1's
  default is 182 words.
:::

## Failure modes of a readout link

### What can go wrong

Each failure has a signature in the data, and its first report will come from someone who sees
only an image. Figure [](#fig-ch09-failures) shows the signatures in the sequence numbers.

```{.figure #fig-ch09-failures src="book/figures/tikz/ch09/failures.tex" caption="The signature of each link failure in the sequence numbers, packets in order of arrival. Loss at the end leaves no gap at all." alt="Six rows of numbered packet boxes in order of arrival. Normal: 41 to 48 in order. Loss: 43 is followed by 45, and 44 never comes. Reordering: 44 arrives before 43. Duplication: 43 appears twice. Board reset: after 43 the numbers restart at 0, 1, 2. Loss at the end: 41 to 44 arrive, followed by empty dashed boxes and nothing else." width="100%"}
```

- **Loss**, most often a full socket buffer on the PC: a sequence gap that never fills.
- **Reordering**, through switches or several transmit queues: a gap that fills shortly after.
- **Duplication:** a sequence number seen again.
- **Corruption:** packets that fail the format checks, or values out of range.
- **Clock drift and lost synchronization:** a coincidence time peak that moves or broadens.
- **A board reset:** a long run of "stale" sequence numbers, and time going backwards.
- **Loss at the end:** nothing in the sequence numbers. Only an end-of-stream marker, or the
  sender's own count, reveals it.

### What the DAQ must do about them

The receiver's job is *detect, count, never hide*. It must not invent data for lost packets or
pass on data that breaks time order, and every decision must show in its counters. Whether 0.01%
loss is good enough for a clinical image is application policy, which needs the numbers.

## MiniDAQ's UDP readout

### The design

The readout path has three parts, each in the layer where it belongs (Chapter 6):

- `readout::SequenceTracker` (core layer, no I/O) restores sequence order for one source and
  counts everything, with an injectable clock.
- `control::UdpDetector` (adapters layer) owns the socket and delivers the words through
  `DetectorPort`. Configuration alone replaces Chapter 6's simulated detector with it.
- `sim::Packetizer` and `sim::LinkFaults` (core layer) play the sending side for tests and for
  the tool `minidaq_send`.

```{.dot include="docs/architecture/components.dot" caption="MiniDAQ's components after this chapter: UdpDetector joins the adapters, and minidaq_send plays a readout board over UDP." width="100%"}
```

The tracker's statistics list what can happen to a packet:

```{.cpp include="minidaq/include/minidaq/format/readout_packet.hpp" snippet="stats"}
```

### Restoring order

The service faults a run on singles out of time order (Chapter 6), and a link is time-ordered
only packet by packet. So the tracker holds early packets until the gap before them fills. It
gives up on a gap when the *window* (64 packets) is full or the gap has waited `max_hold_ns` (1
ms), counts it as lost, and delivers what follows. A packet that arrives later is *stale*:
counted and dropped, like a duplicate. Figure [](#fig-ch09-tracker) shows the tracker at work.

```{.figure #fig-ch09-tracker src="book/figures/tikz/ch09/tracker.tex" caption="The sequence tracker. Early packets wait in the window until the gap before them fills; a gap that waits too long is counted as lost, and a packet that arrives after that is stale." alt="Packets 48, 46 and 45 arrive on the left and go into a window of slots. In the window, a dashed slot marks the gap where packet 44 is missing, and packets 47 and 49 are held. Packets 40 to 43 have been delivered in order below. A text box explains that the gap is given up when the window is full or after 1 ms and counted as lost, that a packet arriving afterwards is stale and dropped, and that many stale packets in a row mean the board restarted." width="100%"}
```

```{.cpp include="minidaq/include/minidaq/format/readout_packet.hpp" snippet="offer"}
```

Three details took more thought than the code suggests:

- **The window must be a power of two**, so that `sequence % window` stays one-to-one across the
  wrap.
- **Large jumps** are counted in one step, so a corrupted sequence number cannot make the
  receiver loop. A jump of more than `max_gap_packets` (2^24^) is a restart, not loss. Without
  that limit, the fuzz target `fuzz_packet` found within seconds a jump of about 2^31^ that
  counted two billion lost packets.
- **Board resets.** More than one window of stale packets in a row is a restart: the tracker
  counts a *resync* and follows the new numbering. The run then faults on time order, which is
  right for a board reset mid-scan.

### The adapter

The adapter receives with `recvmmsg`, up to 32 datagrams per system call, into buffers allocated
when it opens. `read()` receives only when everything delivered before has been read, so its
buffer always has room:

```{.cpp include="minidaq/src/control/udp_detector.cpp" snippet="read"}
```

The socket's receive buffer is where packets wait while the acquisition thread is descheduled,
and Linux makes it easy to get wrong. `SO_RCVBUF` is capped at `net.core.rmem_max` without an
error, and the value read back is doubled for bookkeeping (socket(7)). The adapter reports the
useful size and warns when it is smaller than requested:

```{.cpp include="minidaq/src/control/udp_detector.cpp" snippet="rcvbuf"}
```

The counters reach the status report under `detector_counters`, through a new, optional
`DetectorPort::counters()`. The configuration gained a link section, schema minor version 1.1 by
Chapter 6's rule. In today's schema, 3.0, the address and port belong to the readout node,
since a larger scanner has several (Chapter 41):

```json
{
  "schema_version": "3.0",
  "source": {
    "type": "udp",
    "udp": { "receive_buffer_bytes": 8388608, "reorder_window_packets": 64, "max_hold_us": 1000 }
  },
  "topology": {
    "nodes": [{ "name": "node-0", "blocks": [[0, 71]],
                "udp": { "address": "127.0.0.1", "port": 7701 } }]
  }
}
```

### The sending side and the fault injector

`minidaq_send` plays a readout board: it runs Chapter 8's simulator, packs the singles, and
damages the stream on purpose, reproducibly for a seed. It sends paced in detector time or as
fast as possible:

```{.cpp include="minidaq/include/minidaq/sim/readout_link.hpp" snippet="faults"}
```

The injector reports what it did, so the tests demand exact agreement. In
`AccountsForEveryPacketThroughAFaultyLink`, 2,000 packets cross a link with 1% loss, 2%
reordering and 0.5% duplication, and the tracker's counts match exactly.

### Measured on the loopback interface

`measurements/ch09/udp_runs.py` sends one simulated second per scenario: 895,956 singles in
4,923 packets at 2 MBq, 2,236,860 singles in 12,291 packets at 5 MBq. Loopback has no physical
link, so this measures the software, not a network.

| Scenario | Sent | Received | Delivered | Lost | Reordered | Stale |
|------------|------------:|------------:|------------:|------------:|--------------:|------------:|
| 2 MBq, clean | 4,923 | 4,923 | 4,923 | 0 | 0 | 0 |
| 2 MBq, faults, 1 ms hold | 4,927 | 4,927 | 4,920 | 3 | 5 | 7 |
| 2 MBq, faults, 5 ms hold | 4,927 | 4,927 | 4,922 | 1 | 7 | 5 |
| 5 MBq burst, 4 MiB | 12,291 | 12,291 | 12,291 | 0 | 0 | 0 |
| 5 MBq burst, 64 KiB | 12,291 | 5,037 | 5,037 | 7,090 | 0 | 0 |
| 5 MBq burst, 32 words | 69,902 | 69,902 | 69,902 | 0 | 0 | 0 |

: MiniDAQ's UDP readout on the loopback interface (measurements/ch09/udp_runs.txt). "2 MBq" runs are paced in real time; "burst" runs send as fast as possible, with the receive buffer or packet size given. Injected faults: 1 packet lost, 7 delayed by up to 8 positions, 5 duplicated.

Four results are worth reading slowly.

*The hold time is a trade-off you can measure.* With a 1 ms hold, the receiver counted 3 lost
and 7 stale against 1 injected loss and 5 duplicates: two packets delayed by 8 positions (1.6 ms)
arrived after their gaps were given up. With a 5 ms hold the counts match exactly. A longer hold
costs latency only when there is a gap.

*The receive buffer decides whether a burst survives.* At full speed the sender pushed 12,291
packets (18 MB) in 26 ms, about 470,000 packets per second. With the 4 MiB the kernel granted (8 MiB requested), nothing was lost;
with 64 KiB, 7,090 packets (58%).

*Loss at the end is invisible.* In the 64 KiB run, 164 packets were neither delivered nor counted
lost: the stream's last ones, end-of-stream packet included. Only the sender's count reveals
them, so a production system needs an end-of-run handshake or a running count from the sender.

*The software keeps up with far more than one Gigabit link carries.* The full-speed run moved 5.6
Gbit/s through loopback without loss, against 58 Mbit/s at 2 MBq. Measure the real network card
on the target PC.

### What the measurements found

Measuring the real path found three problems no unit test had found (the fuzzer found the
fourth, the 2^31^ jump):

- **A second run on the same port could not start**, because the service created the new
  detector before releasing the old one, which held the port. `ASecondRunOnTheSamePortStarts`
  keeps the fix.
- **"Reordered" counted the wrong thing:** every packet that waited behind a gap, so one lost
  packet made 39 good ones look reordered. It now counts packets that arrived after a higher
  sequence number.
- **The receive buffer report misled:** "8 MiB granted" was the kernel's doubled value of a
  buffer capped at 4 MiB.

::: box-mistakes
- **A blocking receive in the source thread.** It cannot see a stop request or expire a gap.
- **Trusting the configuration for the socket buffer.** During acceptance tests, check
  `RcvbufErrors` in the `Udp` lines of `/proc/net/snmp` (or `netstat -su`).
- **Measuring only on loopback.** A real NIC adds interrupts, driver queues and its own drop
  counters.
:::

::: box-regulated
- **Data integrity is a requirement, with tests.** "Every packet is delivered, counted as lost,
  counted as stale or rejected with a reason" is a software requirement (SRS-RDO-007 in
  MiniDAQ's tests). The counters are the evidence that it holds in a given acquisition. Whether
  lost data can affect a clinical result is a hazard for the risk analysis (ISO 14971, Chapter
  15); the loss counters and any threshold that faults a run are its risk controls.
- **The list-mode file must carry the link counters** (Chapter 12), so an analysis or complaint
  investigation can tell a run with loss from a clean one without the DAQ's logs.
- **An open UDP port accepts datagrams from anyone who can reach it.** MDQ-R1 has no
  authentication. That is acceptable only on a dedicated, physically separated readout network.
  The threat model (IEC 81001-5-1, Chapter 17) must say so, and say what happens when the
  assumption fails: the magic, version and length checks reject garbage, the counters show it,
  and nothing in a packet can make the receiver read out of bounds.
- **The operating system's network stack is SOUP.** Its configuration (`rmem_max`, interrupt
  affinity, the NIC's ring sizes) belongs in the installation and verification records, not in
  someone's memory.

:::

::: box-askteam
1. Where is the specification of the event words and packets our readout sends? Which version is
   current, and who approves changes?
2. Which link carries the data to the acquisition PC (Ethernet, PCIe, optical), at what
   bandwidth, and is the network dedicated?
3. How are the boards' clocks distributed and synchronized? How is a loss of synchronization
   detected, and what does the DAQ do then?
4. How does the current DAQ detect and report lost data, and what loss rate, if any, is accepted
   for a clinical acquisition?
5. Which fine-time, walk and energy calibrations does the firmware apply, and which the
   software? Where are the calibration tables stored, and how is their version recorded with the
   data?
:::

## Exercises {.unnumbered}

**Exercise 9.1 (M): Decoding a TDC word with rollover.** *Goal:* decode a made-up 64-bit word
(4-bit type, 10-bit channel, 40-bit coarse time in 5.12 ns ticks, 10-bit fine time in 5 ps bins)
into absolute times across the 94-minute rollover, while words arrive a few microseconds out of
order. *Time:* 1.5 hours. Starter, acceptance tests and hints: `exercises/ch09/e1_tdc_word/`.

**Exercise 9.2 (M): Counting loss and reordering on a link.** *Goal:* a monitor that counts
lost, reordered and duplicated packets from a board's 16-bit sequence numbers without holding
packets, checked against MiniDAQ's fault injector at 0.1% loss and 0.2% reordering. *Time:* 1.5
hours. Starter, acceptance tests and hints: `exercises/ch09/e2_link_monitor/`.

**Exercise 9.3 (H): Two boards, 20 ppm apart.** *Goal:* correct two drifting board clocks to
global time from periodic sync pulses, and estimate the relative drift from the coincidences
alone. *Time:* 2.5 hours. Starter, acceptance tests and hints: `exercises/ch09/e3_clock_drift/`.

**Exercise 9.4 (E, extra): Time walk and time over threshold.** *Goal:* on a model scintillator
pulse, measure leading-edge walk, show that constant-fraction timing removes it, and show that
time over threshold is logarithmic in energy. *Time:* 45 minutes. Starter, acceptance tests and
hints: `exercises/ch09/e4_time_walk/`.

**Exercise 9.5 (E, extra): A link budget.** *Goal:* how many singles per second fit on Gigabit
and 10-Gigabit Ethernet in MDQ-R1 packets, counting every byte of wire time, and what small
packets cost. *Time:* 30 minutes. Starter, acceptance tests and hints:
`exercises/ch09/e5_link_budget/`.

## MiniDAQ milestone: the UDP readout link {.unnumbered}

::: box-milestone
**Goal.** MiniDAQ acquires from a UDP readout link: packets with sequence numbers, restored to
order within a window, every packet delivered or counted, link counters in the status report,
and a sender that plays the detector with reproducible faults. **Start:** tag `ch08`.
**End:** tag `ch09`.
:::

1. Add `minidaq/include/minidaq/format/readout_packet.hpp` and `.cpp`: the MDQ-R1 header,
   `encode_packet`, `parse_packet`, serial arithmetic and `SequenceTracker`, with
   `test_readout_packet.cpp`.
2. Add `sim::Packetizer` and `sim::LinkFaults` (`sim/readout_link.hpp` and `.cpp`).
3. Add `control::UdpDetector` (`control/udp_detector.hpp` and `.cpp`) and select it in
   `make_default_detector` for source type `"udp"`; add `DetectorPort::counters()` and copy
   the counters into the status report.
4. Extend the configuration to schema 1.1 (`source.type`, `source.udp`), the JSON Schema
   document and the configuration tests; make the schema test walk nested objects.
5. Add `test_udp_detector.cpp`: open errors, exact accounting over the loopback interface, a
   full acquisition through the service, and a second run on the same port.
6. Add the tool `minidaq_send`, the configuration `minidaq/configs/udp-loopback.json` and the
   measurement script `measurements/ch09/udp_runs.py` with its results.

**Definition of done.** `ci/run_all.sh` is green on all six presets; `tools/static_analysis.sh`
reports nothing; `architecture.layers` passes (the tracker is in the core layer, the socket
only in the adapters layer); `minidaq_send --activity 2e6 --seconds 1 --loss 0.001 --reorder
0.001` into a running server with a 5 ms hold time gives link counters that match the
sender's injected faults exactly. Tag `ch09`.

## Summary {.unnumbered}

- A front end reduces each pulse to a time stamp and an energy. Leading-edge timing walks with
  energy, constant fraction does not, and ToT energy is logarithmic.
- Counters wrap; the half-range rule unwraps time stamps and sequence numbers even when data
  arrive late. Boards must count the same time, and the coincidence time peak shows when they do
  not.
- A hardware specification states bit numbering, byte order, units, word types, reserved bits,
  versioning and ordering. Decode with shifts and masks, and check every field.
- Readout links use UDP, so sequence numbers make loss visible. Budget a link in bytes and in
  packets per second.
- MiniDAQ's tracker counts every packet as delivered, lost, stale or rejected; measuring the real
  path early found three bugs the unit tests had not.

## Further reading {.unnumbered}

- R. Bugalho et al., "Experimental characterization of the TOFPET2 ASIC", *Journal of
  Instrumentation* 14 (2019) P03029.
- R. Lecomte, "Novel detector technology for clinical PET", *European Journal of Nuclear
  Medicine and Molecular Imaging* 36 Suppl 1 (2009) S69–S85.
- D. R. Schaart, "Physics and technology of time-of-flight PET detectors", *Physics in
  Medicine and Biology* 66 (2021) 09TR01.
- S. Gundacker et al., "Experimental time resolution limits of modern SiPMs and TOF-PET
  detectors exploring different scintillators and Cherenkov emission", *Physics in Medicine
  and Biology* 65 (2020) 025001.
