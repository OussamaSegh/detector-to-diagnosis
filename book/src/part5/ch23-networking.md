# High-throughput networking {#ch23}

::: box-why
Chapter 9 left one result open: the last packets of a burst could vanish with no counter saying so.
On a scanner the link is a card, a driver, a softirq, IP, UDP and a socket, and each can drop a
datagram with its own counter. The engineer who can say *where* data was lost fixes it in an hour.
This chapter names every queue and its counter, makes MiniDAQ count its socket's drops, sizes a
buffer from measurement, and decides about kernel bypass with numbers.
:::

**A day in the life.** On the second day of a new scanner's acceptance tests, the count-rate test at
the highest activity is 3% short of the reference. Every run is marked complete: no `packets_lost`,
no fault. You compare `netstat -su` before and after a run: 2,041 more `receive buffer errors`.
At each stop the boards flush their FIFOs in a few milliseconds. The buffer, sized for the steady
rate, overflowed, and the dropped datagrams were the run's last, so no sequence gap showed it. By
the afternoon MiniDAQ counts its socket's drops in the verdict, and the buffer is sized for the
flush.

**Before you start.** Chapter 4 (scheduling and latency), Chapter 5 (measuring performance), Chapter
9 (the readout link and MDQ-R1), Chapter 15 (the fault tree of H-01) and Chapter 22 (how Linux
exposes hardware). Descriptors, short reads and writes, `poll` and `epoll` are introduced from zero
in Chapter F4; read it first if you have not written an event loop. Reading: about 3 hours.
Exercises: 3.5 to 4.5 hours. Milestone: 4 hours. If time is short, do Exercises 23.1 and 23.3.

## The receive path, from the wire to `read()`

### The intuition

A datagram waits in a row of queues on its way to MiniDAQ. Each has a size, a filler, an emptier,
and a counter for what did not fit. A drop happens where filling outpaces emptying for longer than
the queue absorbs, and that counter is its only record. To find a loss, read the counters in path
order. To prevent one, make the stalling queue larger or its emptying more regular.

| Where | Filled by | Emptied by | Counter of what did not fit | Sized by |
|---|---|---|---|---|
| Card's receive ring | the card, by DMA, as frames arrive | the driver's poll in the softirq | `rx_missed_errors`, `rx_fifo_errors` (driver names vary; `ethtool -S`) | `ethtool -G IF rx N` |
| Per-CPU backlog (with RPS, or loopback) | the softirq of the receiving CPU | the softirq of the target CPU | `/proc/net/softnet_stat`, column 2 | `net.core.netdev_max_backlog` |
| Socket's receive buffer | the softirq, after IP and UDP | your `recv` calls | `RcvbufErrors` in `/proc/net/snmp`; this socket's drops in `/proc/net/udp` | `SO_RCVBUF`, capped at `net.core.rmem_max` |
| Your pipeline | your receiving thread | your pipeline's stages | your own counters (Chapter 3) | your configuration |

: The queues of the Linux receive path, and where each records its drops.

Figure [](#fig-ch23-path) draws the table as the row of queues a datagram passes.

```{.figure #fig-ch23-path src="book/figures/tikz/ch23/path.tex" caption="The receive path as a row of queues: what sizes each one, and the counter that records what did not fit." alt="From the wire, four queues in a row: the card's ring filled by DMA, the per-CPU backlog, the socket buffer after IP and UDP, and your pipeline, joined by arrows labelled softirq, softirq and recvmmsg. Above each queue the setting that sizes it; below, its drop counters, such as rx_missed_errors, softnet_stat, RcvbufErrors and SO_RXQ_OVFL." width="100%"}
```

### The card and its ring

The driver gives the card a *ring* of receive descriptors, each pointing to a buffer. The card
writes each frame into the next free buffer by DMA and interrupts at most as often as its
*interrupt coalescing* allows (`ethtool -c`). The handler only schedules the *NAPI* poll, which runs
in a softirq and empties the ring until it is empty or its budget is spent. When the ring is full,
the card drops frames and counts them. Rings hold a few hundred to a few thousand descriptors
(`ethtool -g`). At a million frames per second, a ring of 1,024 is one millisecond of traffic.

A card with several queues spreads flows over them by a hash of addresses and ports (*receive
side scaling*, RSS). A readout link from one board is one flow, so it lands on one queue and one
CPU. Several boards are several flows and can be spread.

### The softirq and the backlog

The NAPI poll runs in the `NET_RX` softirq, on the CPU that took the interrupt. Each softirq run has
a budget: `net.core.netdev_budget` packets (300 by default) and `net.core.netdev_budget_usecs`
microseconds (8,000 on the book's machine). When it runs out with packets waiting, it counts a
`time_squeeze` in the third column of `/proc/net/softnet_stat`: a warning before the ring
overflows.

With *receive packet steering* (RPS, software spreading for one-queue cards) and on loopback,
packets reach a CPU through a per-CPU *backlog* of
`net.core.netdev_max_backlog` packets (1,000 by default). A full backlog drops the packet and counts
it in the second column of `/proc/net/softnet_stat`.

### IP, UDP and the socket buffer

The softirq checks the IP and UDP headers and checksum (`InCsumErrors`) and looks up the socket
bound to the port (`NoPorts` when there is none yet). Then the datagram joins the socket's receive
queue, unless it is full. That drop is counted as `RcvbufErrors` in `/proc/net/snmp` for the host,
and in the drops column of the socket's line in `/proc/net/udp`.

The queue's size, `SO_RCVBUF`, is not what it seems. Chapter 9 found that the kernel caps it at
`net.core.rmem_max` and stores twice the value granted. And the limit is compared with each
datagram's *truesize*, the memory the kernel holds for it, not with the payload. This chapter
filled a socket that nobody read and counted what it kept:

| Datagram | Buffer granted | Datagrams queued | Bytes charged per datagram |
|---:|---:|---:|---:|
| 1,472 B | 65,536 B | 56 | 2,341 B |
| 1,472 B | 1,048,576 B | 910 | 2,305 B |
| 1,472 B | 4,194,304 B | 3,640 | 2,305 B |
| 8,208 B | 1,048,576 B | 126 | 16,644 B |
| 8,208 B | 4,194,304 B | 504 | 16,644 B |

: How many datagrams a receive buffer holds, on the loopback interface of the book's machine
(measurements/ch23/buffer_footprint.txt).

A full-size MDQ-R1 packet of 182 words is charged 2,305 bytes, 57% more than its payload. A jumbo
datagram of 1,024 words is charged twice its payload, because its allocation is rounded up to
16 KiB. A real card's driver allocates differently (often a page or half a page per frame), so run
`measurements/ch23/buffer_footprint.py` on the target PC with its card before you size a buffer.

### The application

Your receiving thread copies datagrams out with `recv`, `recvmsg` or `recvmmsg`, and your own
counters take over (Chapter 3). A receiving thread that is not scheduled lets the socket buffer
fill: a higher-priority thread, the softirq or a virtual machine's host holds its CPU. This is the
most common cause of loss on a DAQ PC.

## Every drop has a counter

### The host's counters

The counters are in files any user can read, cumulative since boot, so a run is judged by the
difference of two readings. `netstat -su` and `nstat` print them. `/proc/net/snmp` has a pair of
lines per protocol, names then values; find columns by name, because kernels add them:

```{.cpp include="minidaq/src/net/host_counters.cpp" snippet="snmp"}
```

MiniDAQ's module `minidaq/net/host_counters` (core layer, no socket header) parses the four
sources of the table into these structures:

```{.cpp include="minidaq/include/minidaq/net/host_counters.hpp" snippet="counters"}
```

Two rules shape it:

- **An unreadable counter is left out, never reported as zero.** A zero claims a measurement
  nobody made. The difference of two readings holds only the counters both have.
- **The host's counters are host-wide.** They explain a loss; they do not decide whether *this*
  run lost data.

### One socket's drops

MiniDAQ has two exact sources for its own socket. The first is `/proc/net/udp`, one line per UDP
socket, ending with its drop count, found by the inode that `fstat` gives:

```{.cpp include="minidaq/src/net/host_counters.cpp" snippet="proc-net-udp"}
```

The second travels with the data. With `SO_RXQ_OVFL` (socket(7), since Linux 2.6.33), the kernel
attaches the socket's drop count to every queued datagram as a control message:

```{.cpp include="minidaq/src/control/udp_detector.cpp" snippet="rxq-ovfl"}
```

```{.cpp include="minidaq/src/control/udp_detector.cpp" snippet="dropped-so-far"}
```

It costs no system call and says *where* the drops happened: right before the first datagram with
a larger count. But no datagram carries the drops after the last one queued.

### The tail of a burst

That is the hole Chapter 9 found: the last datagrams of a burst leave no sequence gap and no
`SO_RXQ_OVFL` count. So the UDP adapter reports the larger of its two sources, because
`/proc/net/udp` has the count at any time:

```{.cpp include="minidaq/src/control/udp_detector.cpp" snippet="socket-drops"}
```

and the integrity verdict of Chapter 15 now counts `socket_drops` as a loss, next to
`packets_lost` (SRS-RDO-013, SRS-RDO-015, risk control RC-29 of H-01):

```{.cpp include="minidaq/src/control/run_integrity.cpp" snippet="assess"}
```

The deciding measurement repeats Chapter 9's burst: 12,291 datagrams of 182 words (one second at
5 MBq), sent over loopback as fast as possible into four buffer sizes, three times each. One
repetition:

| Scenario | Buffer granted | Sent | Delivered | Lost (gaps) | Socket drops | Delivered + drops |
|----------------------|----------:|-------:|----------:|--------:|---------:|----------:|
| real time, 2 MBq | 65,536 | 4,923 | 4,923 | 0 | 0 | 4,923 |
| burst, 5 MBq | 65,536 | 12,291 | 8,004 | 2,216 | 4,287 | 12,291 |
| burst, 5 MBq | 262,144 | 12,291 | 8,542 | 2,043 | 3,749 | 12,291 |
| burst, 5 MBq | 1,048,576 | 12,291 | 10,331 | 1,960 | 1,960 | 12,291 |
| burst, 5 MBq | 4,194,304 | 12,291 | 12,291 | 0 | 0 | 12,291 |
| burst, 1,024 words | 1,048,576 | 2,185 | 478 | 1,667 | 1,707 | 2,185 |

: Where the datagrams of a burst go, on the loopback interface
(measurements/ch23/drop_accounting.txt, run 2 of 3). The host's RcvbufErrors equaled the socket
drops in every run.

*Every datagram is accounted for.* In all 18 runs, delivered plus socket drops equals sent,
exactly. Loopback could still lose in the per-CPU backlog, but the exact sum says it did not: the
socket buffer was the only place of loss.

*The sequence gaps undercount, by the tail.* In the 64 KiB run, the gaps showed 2,216 lost packets
and the socket dropped 4,287: the other 2,071 were the end of the burst, after the last queued
datagram. A run whose drops were *all* at the end, as a flush at the stop produces, would have
been judged complete.

*A buffer does not make a burst safe.* The 4 MiB buffer that kept all 12,291 datagrams in runs 2
and 3 dropped 180 in run 1 (82 in gaps, 98 in the tail). The 1 MiB buffer kept everything in run 1
and dropped 5,109 in run 3. What varies is how long the receiving thread was not reading, on four
virtual CPUs shared with the sender, the pipeline and the softirq. Figure [](#fig-ch23-drops) shows
all twelve burst runs, with the tail drawn apart from the gaps.

```{.figure #fig-ch23-drops src="book/figures/plots/ch23/drops.py" caption="Where the datagrams of a burst went, every run of every buffer size. Delivered plus dropped is always the number sent; the red tail is what the sequence gaps never show." alt="Stacked bars for twelve runs, three per buffer size of 64 KiB, 256 KiB, 1 MiB and 4 MiB, each totalling 12,291 datagrams. Green is delivered, orange hatched is dropped with a sequence gap, red dotted is dropped at the tail. Small buffers lose 3,000 to 5,000 per run; the same buffer size varies widely between runs, and even 4 MiB lost 180 once." width="85%" inputs="measurements/ch23/drop_accounting.txt"}
```

### What the counters cannot see

No host counter sees a switch drop a run's last packets. The only remedy is the sender's own
count. ADR 0018 recorded this as a residual of H-01; register map 1.2 closes it with a counter of
the datagrams each board sent, read by the slow control every cycle (Chapter 24, release 1.3.0).

## Sizing the socket buffer

The socket buffer must hold everything that arrives during the receiving thread's longest pause,
at the rate *during* the pause:

    capacity (datagrams) = 2 x granted / bytes charged per datagram
    longest stall        = capacity / datagram rate during the stall

At the measured 2,305 bytes per datagram, a 4 MiB buffer holds 3,639 datagrams:

- For Chapter 9's real-time link at 2 MBq, 4,923 datagrams per second, that is 0.74 s of stall,
  far above Chapter 4's worst wake-up of 8.4 ms under load on the book's virtual machine (bare
  metal with `PREEMPT_RT` reaches tens of microseconds).
- For a burst at 470,000 datagrams per second, it is 7.7 ms, less than that worst case. That is why
  the bursts dropped data on some runs and not on others.

Exercise 23.3 turns the formulas into code, including the smallest request for a given stall.
Figure [](#fig-ch23-stall) draws both rates against the buffer size.

```{.figure #fig-ch23-stall src="book/figures/plots/ch23/stall.py" caption="The longest stall of the receiving thread a buffer absorbs, at 2,305 bytes charged per datagram. For the real-time link a 4 MiB buffer covers the worst wake-up by far; for a burst it does not." alt="Log-log chart of the longest stall absorbed in milliseconds against the receive buffer from 64 KiB to 8 MiB, for two rates. The real-time link's line runs from about 11 ms to 1.5 s; the burst's from about 0.1 to 15 ms. A dotted line at 8.4 ms marks Chapter 4's worst wake-up; a vertical line marks rmem_max at 4 MiB, where the burst line is just under 8 ms." width="70%"}
```

So ask the firmware team for the longest burst and its rate; a switch may add bursts of its own.
The stall is yours to bound, as Chapter 4 showed: `SCHED_FIFO` on a CPU that runs nothing else.
MiniDAQ's receiving thread is the source stage, which Chapter 4's real-time profile places.

`net.core.rmem_max` caps every request (4 MiB on the book's machine, 212,992 bytes on many
default installations). Raising it is a controlled platform setting (Chapter 25); MiniDAQ reports
the granted size and warns when it is smaller (Chapter 9). `SO_RCVBUFFORCE` needs
`CAP_NET_ADMIN`, which MiniDAQ's server does not have, and should not.

## The cost of receiving

A receive costs a system call, freeing the kernel's memory, and a copy. Chapter 9 uses
`recvmmsg`, 32 datagrams per call, assuming system calls are expensive. The benchmark
`bm_udp_receive` fills a loopback socket with 128 datagrams with the timer stopped, then drains them
with `recv` or `recvmmsg`.

| Call | Datagram | ns per datagram (min / median / max) | Payload at the median |
|---|---:|---|---:|
| `recv` | 1,472 B | 291 / 318 / 356 | 37.0 Gbit/s |
| `recvmmsg`, 8 | 1,472 B | 272 / 302 / 403 | 39.1 Gbit/s |
| `recvmmsg`, 32 | 1,472 B | 276 / 301 / 332 | 39.1 Gbit/s |
| `recvmmsg`, 64 | 1,472 B | 266 / 320 / 365 | 36.8 Gbit/s |
| `recv` | 8,208 B | 535 / 622 / 664 | 105.5 Gbit/s |
| `recvmmsg`, 8 | 8,208 B | 504 / 638 / 770 | 103.1 Gbit/s |
| `recvmmsg`, 32 | 8,208 B | 581 / 742 / 943 | 88.6 Gbit/s |
| `recvmmsg`, 64 | 8,208 B | 611 / 741 / 844 | 88.6 Gbit/s |

: The receiving thread's cost per datagram, 10 repetitions of 128 datagrams, release build, 4
virtual CPUs at 2.1 GHz (measurements/ch23/receive_cost.txt). The kernel's work of queuing the
datagrams is not included.

Batching saved about 5% for full-size MDQ-R1 packets and nothing for jumbo ones, where batches of
32 and 64 were slower: 32 buffers of 8 KiB no longer fit in the first-level cache. Per-datagram
work, not the system call, sets the cost. Two conclusions follow.

*The cost is per datagram, so larger datagrams are the lever.* A 1,024-word datagram costs about
twice a 182-word one and carries 5.6 times the words: 0.6 ns per word instead of 1.7. Jumbo
frames need every device on the path to accept them, and each lost frame costs more data; ask
before you assume them.

*At MiniDAQ's rates, receiving is cheap.* Chapter 9's link budget gives 54,945 datagrams per second
at 10 M singles per second. At 300 ns each, the receiving thread spends 16 ms per second, under 2%
of one core: not the bottleneck. Batching stays, because it costs nothing and helps on CPUs whose
security mitigations make a system call several times dearer (measure with `bm_udp_receive`).
Figure [](#fig-ch23-cost) shows the spread behind the medians.

```{.figure #fig-ch23-cost src="book/figures/plots/ch23/cost.py" caption="The receiving thread's cost per datagram. Batching changes little; the size of the datagram decides." alt="Dot and range chart of nanoseconds per datagram for recv and recvmmsg with batches of 8, 32 and 64. Datagrams of 1,472 bytes cost about 300 ns in every case; datagrams of 8,208 bytes cost 620 to 740 ns, with larger batches slightly slower and wider ranges." width="70%" inputs="measurements/ch23/receive_cost.txt"}
```

## Tuning a receive host

Tuning is a loop: run the highest rate, read the counters in path order, change the first queue
that drops, run again. The settings, in that order:

- **The card's ring** (`ethtool -G IF rx N`): raise it when `rx_missed_errors` or
  `rx_fifo_errors` grow.
- **Interrupt coalescing** (`ethtool -C`): less CPU for more latency. A millisecond budget
  (Chapter 4) affords tens of microseconds; measure end-to-end latency after a change.
- **Interrupt affinity** (`/proc/irq/N/smp_affinity_list`, with `irqbalance` kept away): the
  softirq runs on that CPU. Measure whether the receiving thread does better on it or beside it,
  and keep both off the CPUs Chapter 4 isolated.
- **The softirq's budget** (`netdev_budget`, `netdev_budget_usecs`): raise it when `time_squeeze`
  grows and the CPU has room.
- **The socket buffer** (`SO_RCVBUF`, `rmem_max`): sized as in the previous section.
- **Busy polling** (`SO_BUSY_POLL`, `net.core.busy_read`): the thread polls the card's queue
  itself. Lower jitter for a spinning core, rarely worth it in a PET DAQ.

Every setting belongs to the platform configuration, applied by the image (Chapter 25) and
checked at start. A tuning in an engineer's shell history is lost at the first reinstallation.

::: box-mistakes
- **Raising every buffer at once.** It hides the queue that overflowed and wastes memory in the
  others.
- **Reading one run as the answer.** The same buffer kept everything in one run and dropped 5,109
  in another. Repeat each measurement and size for the worst.
:::

## Kernel bypass, and when it is worth its cost

Kernel bypass takes frames from the card's ring directly, without the softirq, the socket and the
copy. Two forms are common:

- **AF_XDP** (since Linux 4.18): a small verified program in the driver redirects the readout
  flow to a socket that shares memory with the application; other traffic uses the normal stack.
  It needs XDP driver support, and the application manages the frames' memory.
- **DPDK**: user-space drivers take the card from the kernel and poll it from dedicated cores. It
  reaches the highest rates and needs a supported card, hugepages and cores spinning at 100%.

They give millions of packets per second per core, where the kernel manages perhaps one to a few
million when tuned. They cost the kernel's counters, `tcpdump` and a stack the distribution
patches. In a regulated product they move the receive path into code and SOUP you maintain for the
product's lifetime (Chapters 7 and 17).

MiniDAQ's decision is ADR 0018: no kernel bypass now. The receive cost is under 2% of a core, and
every drop was at the socket buffer. The ADR names what would reopen it: on the target PC at the
highest rate, more than a quarter of a core spent receiving, or drops at the card or backlog that
tuning does not remove. Figure [](#fig-ch23-bypass) compares the
three paths.

```{.figure #fig-ch23-bypass src="book/figures/tikz/ch23/bypass.tex" caption="The kernel's receive path against AF_XDP and DPDK. Bypass trades the kernel's layers, counters and maintenance for packet rate." alt="Three stacks side by side above a card. Kernel stack: application, socket with recvmmsg copy, IP and UDP, softirq, driver. AF_XDP: application, shared memory without copy, an XDP program that redirects, driver with XDP support. DPDK: application over a user-space driver with polling cores and hugepages, the kernel not involved. Notes below compare counters and tools, other traffic, and maintenance." width="75%"}
```

::: box-regulated
- **Data integrity needs a complete account.** The integrity verdict is a risk control of H-01
  (Chapter 15). A verdict that counts gaps but not tail drops has a loss path without a counter,
  which is event E6 of the fault tree; RC-29 closes the part of it that the host can see, and
  ADR 0018 records the residual (loss on the network after the last datagram) until the interface
  with the firmware closes it.
- **The host's network settings are configuration items.** `rmem_max`, ring sizes, interrupt
  affinity and coalescing change whether data is lost. They belong in the platform configuration
  with a version, are verified at installation (the status reports the granted buffer), and a
  change to them is a change to the system, assessed like a software change.
- **The kernel's counters are evidence from SOUP.** Their formats are tested with captured text,
  and an unreadable counter is reported as unknown. When the kernel is updated, the tests of the
  parsers are part of the platform's regression tests.
- **Measurements on loopback are not verification of the product.** They verify the software. The
  receive path of the product, with its card, driver and switch, is verified on the target system
  at the highest rate the scanner produces, with the counters as the acceptance evidence.
:::

::: box-askteam
1. How do the boards send their data: as they measure, or from FIFOs that empty in bursts? How long
   and how fast is the largest burst, for example at the end of a run?
2. Which network card, driver and switch carry the readout? Does the network support jumbo frames,
   and do the boards use them?
3. Which receive buffer, ring size, interrupt affinity and coalescing does the installed system
   use, and where are those settings defined and recorded?
4. Does the current DAQ count drops at its socket and on the host, or only sequence gaps? Has a run
   ever been judged complete with drops at its end?
5. Does the firmware send its own count of the packets it sent, so that loss on the network after
   the last packet can be detected?
6. Has kernel bypass been considered, and with which measurements was it decided?
:::

## Exercises {.unnumbered}

**Exercise 23.1 (E): Where did the datagrams go?** *Goal:* from two readings of the host's counters,
before and after a run, report the drops of each layer of the receive path and the first layer that
dropped anything. *Time:* 45 minutes. The starter, the acceptance tests and the hints are in
`exercises/ch23/e1_where_dropped/`.

**Exercise 23.2 (M): Read the kernel's drop count.** *Goal:* read `SO_RXQ_OVFL` from the control
messages of a received datagram and turn the 32-bit cumulative count into drops since the socket was
created. *Time:* 45 minutes. The starter, the acceptance tests and the hints are in
`exercises/ch23/e2_rxq_ovfl/`.

**Exercise 23.3 (E): Size a receive buffer.** *Goal:* compute the capacity of a receive buffer from
the bytes the kernel charges per datagram, the longest stall it survives, and the smallest request
for a given stall. *Time:* 30 minutes. The starter, the acceptance tests and the hints are in
`exercises/ch23/e3_buffer_sizing/`.

**Exercise 23.4 (H): A batch receiver.** *Goal:* write a receive loop with `recvmmsg` into buffers
allocated once, that recognizes a datagram that is too long, keeps the kernel's drop count of each
datagram, and keeps the error of a failed receive. *Time:* 90 minutes. The starter, the acceptance
tests and the hints are in `exercises/ch23/e4_batch_receiver/`.

**Exercise 23.5 (A): Audit an agent's loss counter.** *Goal:* an agent finished the loss counter of
a readout link, the numbers an operator reads to judge whether a scan is complete; its six tests
pass, and it says no edge case is left. Check that every counter means what the specification says,
for everything a network and a link do to datagrams. *Time:* 1 hour. The starter, the acceptance
tests and the hints are in `exercises/ch23/audit-loss-counter/`.

## MiniDAQ milestone: every drop is counted {.unnumbered}

::: box-milestone
**Goal.** MiniDAQ counts the datagrams dropped at its socket, including those after the last
datagram of a run, and its integrity verdict counts them as a loss; its status reports the host's
and the network card's drop counters since the run began; the receive buffer's size and the
receive cost are measured, and the decision about kernel bypass is recorded with its evidence.
**Start:** tag `ch22`. **End:** tag `ch23`.
:::

1. Write change request CR-0009 and ADR 0018; add SRS-RDO-013 to SRS-RDO-015 (SRS version 12) and
   risk control RC-29 of H-01; update the architecture description (version 9).
2. Add `minidaq/net/host_counters` with its tests on captured text and a fake root directory; map
   `net/` to the core layer and to the item `readout`.
3. Enable `SO_RXQ_OVFL` in the UDP adapter, read the count of every datagram, find the socket in
   `/proc/net/udp` by its inode, and report `socket_drops`, `socket_queue_bytes` and the host's
   counters; count `socket_drops` in the integrity verdict.
4. Add the adapter's tests on the loopback interface: the tail of a burst, the count that arrives
   with the next datagram, and the host's counters from a fake root.
5. Add the benchmark `bm_udp_receive` and the measurements `measurements/ch23/` (buffer footprint,
   drop accounting, receive cost).
6. Add Exercises 23.1 to 23.4.

**Definition of done.** `ci/run_all.sh` is green on all six presets and static analysis reports
nothing; the trace matrix shows SRS-RDO-013 to SRS-RDO-015 tested; the drop accounting shows every
datagram delivered or counted in every run; every starter of the chapter fails. Tag `ch23`.

## Summary {.unnumbered}

- Each queue on the receive path drops what does not fit and counts it in its own place. Read the
  counters as differences over a run, in path order; an unreadable one is unknown, not zero.
- Sequence gaps miss the tail of a burst. Count the socket's drops (`SO_RXQ_OVFL`,
  `/proc/net/udp`) in the integrity verdict.
- The kernel charges truesize, not payload. Size the buffer for the burst rate over the longest
  stall, and record `rmem_max` with the platform.
- Receiving costs per datagram, so larger datagrams are the lever; at MiniDAQ's rates it is cheap.
- Kernel bypass buys packet rate with hardware, cores and SOUP; record the evidence and what would
  reopen the decision.

## Further reading {.unnumbered}

- The Linux man-pages project: socket(7) (`SO_RCVBUF`, `SO_RXQ_OVFL`, `SO_BUSY_POLL`), udp(7),
  cmsg(3) and recvmmsg(2).
- The Linux kernel documentation, docs.kernel.org: "Scaling in the Linux Networking Stack" (RSS,
  RPS, RFS and XPS), "NAPI", "AF_XDP", and the `net.core` settings in "Documentation for
  /proc/sys/net/".
- J. Damato, "Monitoring and Tuning the Linux Networking Stack: Receiving Data", packagecloud blog,
  2016: the receive path through the kernel's source, with every counter. Written for kernel 3.13;
  the structure still holds.
- M. Majkowski, "How to receive a million packets per second", Cloudflare blog, 2015: receive
  queues, CPU placement and `SO_REUSEPORT`, measured.
