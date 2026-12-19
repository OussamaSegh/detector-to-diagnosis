# Real-time Linux: scheduling, isolation and latency {#ch04}

::: box-why
A PET scanner does not wait for software. The boards and the network card buffer milliseconds
of data; if the acquisition PC stops reading for longer, counts are lost. So the requirement is
"never too slow for too long": a statement about the *tail* of the latency distribution. Your
code is half of that. This chapter is the other half: how Linux schedules, places and pages your
threads, and how you measure the result.
:::

**A day in the life.** One acquisition in a few hundred ends with a "receiver overflow"
warning, always in the first minute, although the PC has plenty of headroom: the pipeline runs under 30%
of its benchmarked throughput. The latency histogram shows a median of 0.7 ms but a maximum of 40 ms in that minute.
The reconstruction service loads its system matrix at start-up, the kernel reclaims page cache,
and each first touch of the acquisition's new buffers waits on reclaim. Locking and prefaulting
the buffers, and pinning the hot threads away from reconstruction, removes the overflows.

**Before you start.** Chapters 2 and 3: caches and allocation, the five-stage pipeline and its
channels, and `std::latch`. Processes, signals and the shell are assumed (Chapters F3 and F4). You
need a Linux machine on which you can run as root (or with `CAP_SYS_NICE` and `CAP_IPC_LOCK`), with
`rt-tests` and `stress-ng` installed; a virtual machine works for everything except bare-metal
numbers. Reading: about 3 hours. Exercises: 9 to 12 hours. Milestone: 3 hours.

All measurements in this chapter come from the book's machine: a 4-vCPU Intel Xeon at 2.30 GHz in
a Firecracker virtual machine (VM), Linux 6.18 with `PREEMPT_DYNAMIC` (not `PREEMPT_RT`), clock
source `tsc`, GCC 13.3 at `-O2`, as root. A hypervisor adds its own pauses, so every maximum here
is an upper bound for bare metal. Repeat every number on your scanner's acquisition PC.

## Scheduling: who runs, and when

### The intuition

The scheduler picks who runs whenever a thread blocks or wakes. A server scheduler aims for
fairness and throughput. A DAQ stage needs something else: when
data arrives, *this* thread must run *now*, delayed by at most a known, small amount. Linux offers
both. Normal threads share the CPU fairly; real-time threads run whenever they are runnable and
preempt every normal thread.

### The normal scheduler

Under the default policy, `SCHED_OTHER` (also `SCHED_NORMAL`), threads share each CPU in
proportion to a weight set by their nice value. Since Linux 6.6 the algorithm is EEVDF (earliest
eligible virtual deadline first), replacing CFS (completely fair scheduler). Under both, a normal
thread gets a *share*, and its wait depends on how many others want that CPU: short when idle, a
few milliseconds or more under load. Neither promises a worst case.

### Real-time policies: SCHED_FIFO and SCHED_RR

The [real-time policies]{.idx key="SCHED_FIFO"} have static priorities from 1 to 99 and three
simple rules:

- A runnable real-time thread always runs before any normal thread.
- Among real-time threads, the highest priority runs. A higher-priority thread that wakes up
  preempts a lower-priority one immediately.
- Under `SCHED_FIFO`, a thread runs until it blocks, yields or is preempted by a higher
  priority. Under `SCHED_RR`, threads of *equal* priority also take turns in time slices.

`SCHED_DEADLINE` schedules by runtime, deadline and period budgets. It suits periodic work, not
a stage that reacts to data whenever it arrives, so this book uses `SCHED_FIFO`. MiniDAQ wraps the
call so that a failure is a value, because on a laptop or in CI it is expected to fail:

```{.cpp include="minidaq/src/rt/realtime.cpp" snippet="sched"}
```

The call needs `CAP_SYS_NICE` or an `RLIMIT_RTPRIO` that allows the priority. A product grants
the capability to the acquisition service instead of running it as root (Chapter 7).

### What a real-time priority does, measured

`minidaq_jitter` is the smallest possible real-time program: it sleeps until an absolute deadline
every 200 µs and records how late it woke. Here it runs pinned to CPU 1 with memory locked, for 15
seconds (about 75,000 wake-ups), idle and then with `stress-ng --cpu 4 --vm 2 --vm-bytes 256M --io
1` loading every CPU, in microseconds:

| Load | Policy | p50 | p99 | p99.9 | p99.99 | max |
|---|---|---|---|---|---|---|
| idle | `SCHED_OTHER` | 60.4 | 108.5 | 1,040 | 2,007 | 2,465 |
| idle | `SCHED_FIFO` 80 | 10.4 | 29.3 | 774 | 8,389 | 9,623 |
| load | `SCHED_OTHER` | 67 | 7,668 | 13,238 | 24,642 | 25,790 |
| load | `SCHED_FIFO` 80 | 17 | 51.5 | 2,720 | 12,255 | 13,411 |

Under load, the normal policy's p99 is 7.7 ms; with `SCHED_FIFO` it stays at 52 µs, a factor of
150. The idle normal *median* of 60 µs is timer slack, not scheduling (Section 4.4). The idle
`SCHED_FIFO` p99.99 of 8 ms is the hypervisor descheduling the whole virtual CPU. Figure
[](#fig-ch04-jitter) plots the four rows.

```{.figure #fig-ch04-jitter src="book/figures/plots/ch04/jitter.py" caption="Wake-up latency of minidaq_jitter, pinned and locked, idle and under load. Under load the real-time policy keeps p99 at 52 µs where the normal one reaches 7.7 ms; the millisecond tails of every row are the VM." alt="Four lines across the percentiles p50, p99, p99.9, p99.99 and max, on a log scale of microseconds. Idle normal: 60, 109, 1,040, 2,007, 2,465. Idle SCHED_FIFO: 10, 29, 774, 8,389, 9,623. Load normal: 67, 7,668, 13,238, 24,642, 25,790. Load SCHED_FIFO: 17, 52, 2,720, 12,255, 13,411. An arrow marks p99 under load: 7.7 ms against 52 microseconds." width="70%"}
```

### Starvation, and the throttle that prevents it

A real-time thread that never blocks starves every lower-priority thread on its CPU, forever.
Two failures from building this chapter's profiles show it.

**Two pollers on one CPU.** The first profile put pair (`SCHED_FIFO` 60) on the source's CPU
(`SCHED_FIFO` 80). At 10 M words/s the source spins almost all the time (Chapter 3's `Backoff`),
so pair ran only when the source happened to sleep: its service time reached 192 ms and the source
dropped 53% of the input. Exercise 4.2 now tests the rule: **never put two busy `SCHED_FIFO`
threads on one CPU**.

**The real-time throttle.** Linux guards against runaway real-time threads with [real-time
throttling]{.idx key="real-time throttling"}. By default, real-time threads may use at most
`sched_rt_runtime_us` = 950,000 µs of every `sched_rt_period_us` = 1,000,000 µs (both in
`/proc/sys/kernel/`). A `SCHED_FIFO` source busy more than 95% of the time is stopped for up to
50 ms each second, and the kernel log says once: `sched: RT throttling activated`. In Section 4.5
this is a p99 of 44 ms in an otherwise sub-millisecond run. Recent kernels implement the reserve
with a "deadline server", with the same default budget (see `sched-rt-group.rst` and
`sched-deadline.rst` for your kernel). Turn the throttle off (`sched_rt_runtime_us = -1`) only with
isolated CPUs; on a shared CPU it turns a latency problem into a hung machine.

### PREEMPT_RT

A real-time priority decides who runs *next*. It does not help while the kernel itself cannot be
interrupted: an interrupt handler, a section with preemption disabled or another path's spinlock
delays your wake-up. The [`PREEMPT_RT`]{.idx key="PREEMPT_RT"} patch set, mainline since Linux
6.12, makes almost all of the kernel preemptible: interrupt handlers run in threads, and most
spinlocks become sleeping locks with priority inheritance. On suitable hardware, worst-case
wake-up latency drops from milliseconds to tens of microseconds (verify with cyclictest, Exercise
4.1). The price is a little throughput and care with interrupt thread priorities.

The book's VM runs `PREEMPT_DYNAMIC`; `uname -v` prints `PREEMPT_RT` on a real-time kernel. Whether your
acquisition PC needs `PREEMPT_RT` is a measurement question: with isolated CPUs, a stock kernel
may already meet the front-end's budget (assumption: confirm with team what kernel and budget the
product uses).

::: box-mistakes
- **"Real-time means fast."** It means bounded: `SCHED_FIFO` does not speed your code up.
- **`cyclictest -p0` as the normal-scheduler baseline.** It prints `defaulting realtime
  priority to 2` and measures at `SCHED_FIFO` 2. Use `--policy=other` without `-p`, and check
  with `chrt -p <tid>`. This book's first "normal" measurements were real-time ones until
  that check.
- **Running as root to get the priority.** Grant `CAP_SYS_NICE` and `CAP_IPC_LOCK` to the
  service instead.
:::

## Isolation: giving the hot path its own CPUs

### The intuition

A real-time priority keeps other *threads* away. It does not keep out interrupts, kernel
housekeeping (timer ticks, read-copy-update callbacks, per-CPU workers) or a neighboring core's
cache traffic. Isolation is the set of settings that gets you closest to a CPU that runs nothing
but your stage.

### Pinning threads

Pinning restricts a thread to the CPUs in its *affinity mask*, so its caches stay warm and it
never lands on a CPU reserved for something else:

```{.cpp include="minidaq/src/rt/realtime.cpp" snippet="pin"}
```

The `pthread_*` functions return the error number instead of setting `errno`, a classic source
of wrong error messages. Each stage applies its settings as its first action and records what
actually happened:

```{.cpp include="minidaq/src/pipeline/acquisition_pipeline.cpp" snippet="enter"}
```

A `std::latch` (Chapter 3) makes `start()` wait until all five stages have applied their
settings. Then `rt_status()` says, per stage, whether it is pinned, on which CPU, and whether the
policy applied. A profile that silently failed looks like one that worked, until the first
overflow.

### A profile is configuration, not code

Which CPU each stage gets depends on the machine, so MiniDAQ reads it from a profile file
(`minidaq/profiles/`). The one used in Section 4.5:

```{.text include="minidaq/profiles/rt-fifo.conf"}
```

The three busy stages (source, decode and sort) each get a CPU and `SCHED_FIFO`. Pair and write
block on their input most of the time, so they share CPU 0 with the operating system under the
normal scheduler (figure below). Exercise 4.2 generates such a profile.

```{.dot caption="CPU layout of the rt-fifo profile on a 4-CPU machine. Each busy stage runs alone, under SCHED_FIFO, on its own CPU. CPU 0 is the housekeeping CPU: the operating system, interrupts, and the two light stages under the normal scheduler. On the acquisition PC, CPUs 1 to 3 would also be isolated from the scheduler, the timer tick and interrupts." width="75%"}
digraph cpus {
  rankdir=TB; nodesep=0.3; ranksep=0.45; newrank=true;
  node [shape=box, style="rounded,filled", fontname="Helvetica", fontsize=11, fillcolor="#eef3fb", color="#4a6fa5", width=1.4];
  edge [fontname="Helvetica", fontsize=9, color="#4a6fa5"];
  subgraph cluster_1 { label="CPU 1"; fontname="Helvetica"; fontsize=10; style="rounded"; color="#c0504d";
    source [label="source\nSCHED_FIFO 80", fillcolor="#fbeeee", color="#c0504d"]; }
  subgraph cluster_2 { label="CPU 2"; fontname="Helvetica"; fontsize=10; style="rounded"; color="#c0504d";
    decode [label="decode\nSCHED_FIFO 70", fillcolor="#fbeeee", color="#c0504d"]; }
  subgraph cluster_3 { label="CPU 3"; fontname="Helvetica"; fontsize=10; style="rounded"; color="#c0504d";
    sort [label="sort\nSCHED_FIFO 70", fillcolor="#fbeeee", color="#c0504d"]; }
  subgraph cluster_hk {
    label="CPU 0: housekeeping"; labelloc=b; fontname="Helvetica"; fontsize=10; style="rounded,filled"; fillcolor="#f7f7f7"; color="#999999";
    os [label="kernel, IRQs,\nother services", fillcolor="#ffffff", color="#777777"];
    pair [label="pair\nSCHED_OTHER"];
    write [label="write\nSCHED_OTHER"];
  }
  { rank=same; source; decode; sort; }
  { rank=same; os; pair; write; }
  source -> decode -> sort;
  sort -> write [style=invis];
  sort -> pair [constraint=false];
  pair -> write;
}
```

### Isolating CPUs from the kernel

Pinning keeps your threads in place, but the scheduler can still put *other* threads on those
CPUs, and the kernel still works there. The acquisition PC goes further (check each setting
against the kernel-parameters documentation of the version you deploy):

- **`isolcpus=1-3`** removes CPUs 1 to 3 from load balancing. New setups use cpusets instead
  (cgroup v2 `cpuset.cpus.partition = isolated`), which do the same at run time.
- **`nohz_full=1-3`** stops the periodic timer tick on those CPUs while one task runs. It needs
  `rcu_nocbs=1-3` (often implied) so that read-copy-update callbacks run elsewhere.
- **Interrupt affinity.** Move device interrupts to the housekeeping CPU through
  `/proc/irq/<n>/smp_affinity_list`, and keep `irqbalance` off the isolated CPUs. The network
  card's receive interrupts belong near the thread that reads the data (Chapter 9).
- **Kernel threads and workqueues.** Unbound workqueues have their own CPU mask in
  `/sys/devices/virtual/workqueue/cpumask`; set it to the housekeeping CPUs.

Two hardware topics complete the picture. **Simultaneous multithreading** (SMT,
"Hyper-Threading") presents each core as two CPUs sharing execution units: disable it or leave
each isolated CPU's sibling idle (`lscpu -e` shows the pairs). **NUMA** (non-uniform memory
access): on two sockets, memory and PCIe devices belong to one socket. Put the receiving stages
on the network card's socket and allocate their buffers there (`numactl` or `mbind`). Find out
whether your acquisition PC has one socket or two (assumption: confirm with team).

::: box-mistakes
- **Isolated CPUs with interrupts still on them.** `isolcpus` does not move interrupts. Check
  `/proc/interrupts` per CPU during an acquisition.
- **Pinning a busy stage to CPU 0.** It handles more interrupts and housekeeping than any
  other on most systems.
:::

## Memory: keeping page faults off the hot path

### The intuition

The kernel maps memory one page (4 KiB on x86-64) at a time, and lazily. A `mmap` of 32 MiB
only reserves addresses; the first write to each page traps into the kernel, which zeroes a free
page and installs it. That trap is a [page fault]{.idx}. A *minor* fault is resolved from memory;
a *major* fault reads from disk and takes milliseconds. Either stops your thread at a moment you
did not choose. Chapter 2 removed allocation from the hot path; this section removes the faults.

### What a page fault costs, measured

Writing 32 MiB of freshly mapped memory twice, and timing both passes, separates the faults from
the writes (7 runs, GCC 13.3, `-O2`, transparent huge pages disabled for the region):

| Pages | Faults | First pass | Second pass | Per fault |
|---|---|---|---|---|
| 4 KiB | 8,192 | 11 to 19 ms | 1.3 to 3.1 ms | 1.2 to 2.0 µs (median 1.5) |
| 2 MiB (transparent huge pages) | 16 | about 2 ms | about 1.2 ms | 52 to 83 µs typical, one of 5 ms |

A minor fault costs about 1.5 µs, mostly zeroing the page: about as much as decoding the 256
singles the page holds. Faults come in bursts: a new 64 KiB buffer faults 16 times in a row. Huge
pages cut the number of faults by 512, but each zeroes 2 MiB, a 50 µs stall. So **take every
fault at start-up**. Figure [](#fig-ch04-faults) shows the difference on a timeline.

```{.figure #fig-ch04-faults src="book/figures/tikz/ch04/faults.tex" caption="Page faults on the hot path and at start-up. Touched for the first time in the loop, every new buffer costs a burst of faults; locked and prefaulted at start-up, the loop has none left." alt="Two timelines. First touch on the hot path: three batches of work, each starting with a burst of thin fault marks, because a new 64 KiB buffer takes 16 faults in a row of about 1.5 microseconds each. mlockall and prefault at start-up: one block of faults at start-up, then three clean batches with no fault left in the loop." width="95%"}
```

### Lock everything, then touch it

`mlockall` keeps the process's memory in RAM. With `MCL_FUTURE`, every later mapping is faulted
in and locked as soon as it is created:

```{.cpp include="minidaq/src/rt/realtime.cpp" snippet="mlock"}
```

`AcquisitionPipeline::start()` calls it before creating the stage threads when the profile says
`lock_memory = true`. The channels' batches and each new thread's stack are then resident from
the start. Two gaps remain: the main thread's stack grows page by page, and the lock can be
refused (on a laptop or in CI). So each stage touches the stack it will need before its loop,
whether or not the lock succeeded:

```{.cpp include="minidaq/src/rt/realtime.cpp" snippet="prefault"}
```

The buffer is `volatile`, so the compiler cannot remove the stores. The recursive call comes
*before* the loop, so it is not a tail call that could reuse the frame.
`minidaq::rt::thread_page_faults()` reads the fault counters from `getrusage(RUSAGE_THREAD)`, and
the unit tests check the effect with it. Exercise 4.4 builds an arena that *writes* every page
when it is created:

```{.cpp include="exercises/ch04/e4_prefault_arena/solution/prefaulted_arena.cpp" snippet="ctor"}
```

Reading is not enough: a read maps the kernel's shared zero page, and the first write still
faults. In the exercise's test, writing a 32 MiB prefaulted arena costs zero minor faults; plain
`mmap` memory costs 8,192.

### Huge pages

Pages also matter for the TLB (Chapter 2). A 1 GiB ring buffer needs 262,144 translations with
4 KiB pages and 512 with 2 MiB pages. For a DAQ's big buffers, huge pages usually pay. Linux has
two mechanisms:

- **Transparent huge pages** (THP). The kernel backs aligned anonymous memory with 2 MiB pages
  when it can; `/sys/kernel/mm/transparent_hugepage/enabled` is `always`, `madvise` or `never`.
  Two latency sources come with it: `khugepaged` may later collapse small pages, and compaction
  can stall an allocation (see `defrag` in `transhuge.rst`). The book's VM runs `always`, so
  Exercise 4.4's test disables THP for its baseline.
- **Explicit huge pages** (hugetlbfs). Reserve them at boot (`hugepages=`) or early at run time
  (`/proc/sys/vm/nr_hugepages`), and map them with `MAP_HUGETLB`. They are never swapped or
  collapsed, and allocation fails cleanly if the pool is empty. For a product they are the
  predictable choice: allocate the big buffers from them at start-up, prefault them, and fail the
  start-up loudly if the pool is too small.

### The kernel entries that are left

Once memory is locked and prefaulted, a stage enters the kernel only when it asks to: through a
system call, or by blocking on a lock. Three rules follow. Do not log on the hot path: count, and
let a monitor thread write the log (Chapter 6). Do not call anything that may allocate (Chapter
2). Count page faults in the tests, so that a regression fails a test instead of reaching the
field.

::: box-mistakes
- **`mlockall` and nothing else.** A file a library maps later is still read on first touch.
  Check the return value, prefault, and count the faults.
- **Forgetting the limit.** Without `CAP_IPC_LOCK`, `mlockall` fails past `RLIMIT_MEMLOCK`
  (8 MiB by default on many distributions). MiniDAQ reports it in `memory_locked()`.
:::

## Time: clocks, the TSC, PTP and timer slack

### The intuition

A DAQ uses three kinds of time. *Event time*, the picosecond timestamps of singles, comes from
the detector electronics. *Interval time*, for latency and timeouts, must never jump.
*Wall-clock time*, for logs and file metadata, must match the hospital. Mixing them up causes bugs
that appear when daylight saving changes or NTP corrects a drifted clock.

### Which clock for what

Linux exposes several clocks through `clock_gettime` (see the `clock_gettime(2)` manual page):

| Clock | Use | Jumps? |
|---|---|---|
| `CLOCK_MONOTONIC` | intervals, timeouts, latency; `std::chrono::steady_clock` | never; rate adjusted by NTP |
| `CLOCK_MONOTONIC_RAW` | comparing against hardware counters | never; not rate adjusted |
| `CLOCK_BOOTTIME` | like monotonic, but counts suspend | never |
| `CLOCK_REALTIME` | wall-clock time for logs; `std::chrono::system_clock` | yes, when set or corrected |

MiniDAQ's `monotonic_ns()` is `steady_clock`, which libstdc++ implements with `CLOCK_MONOTONIC`.
With the `tsc` clock source, a read stays in user space (the virtual dynamic shared object, vDSO) and costs 28.3 ns on the
book's VM (`BM_MonotonicClock` in `bm_histogram`); about 20 ns is typical on bare metal. At 50 M
singles per second you timestamp batches, not singles. Figure [](#fig-ch04-clocks) shows why the
choice matters.

```{.figure #fig-ch04-clocks src="book/figures/tikz/ch04/clocks.tex" caption="Which clock for what. CLOCK_REALTIME steps when it is set or corrected; the monotonic clocks never jump, and only MONOTONIC is slewed by NTP." alt="Clock reading against true time. MONOTONIC is a straight line that never jumps and whose rate NTP adjusts. MONOTONIC_RAW is a dashed line with a slightly different slope, not adjusted. REALTIME runs parallel above them and then steps back at one point when it is corrected. A note: use MONOTONIC (steady_clock) for intervals and latency, REALTIME (system_clock) for log time stamps; one read costs 28 ns here through the vDSO and the TSC." width="80%"}
```

### The time-stamp counter

The [TSC]{.idx key="time-stamp counter (TSC)"} is a 64-bit counter in every x86 core, read with
`rdtsc` in a few nanoseconds. On modern CPUs it is *invariant*: constant rate whatever the
frequency scaling (`constant_tsc` in `/proc/cpuinfo`), ticking in deep idle (`nonstop_tsc`). Exercise 4.5
builds a clock that calibrates TSC ticks against `CLOCK_MONOTONIC`:

```{.cpp include="exercises/ch04/e5_tsc_clock/solution/tsc_clock.cpp" snippet="calibrate"}
```

Taking the midpoint of two TSC reads around the clock read bounds the calibration error. The
test checks agreement within 0.1% over 100 ms. A private TSC clock suits benchmarks and short
intervals on one machine. It is not a wall clock: it ignores NTP and PTP corrections, and across sockets it is valid only
if the firmware synchronized the counters.

### PTP, NTP and the hardware clock

A coincidence window is a few nanoseconds and the detector resolves tens of picoseconds; a PC
clock with microseconds of scheduling jitter comes nowhere close. So the front-end timestamps
singles from a common clock distributed to all boards (assumption: confirm with team how the clock
is distributed and how time markers relate board time to PC time). The PC keeps board time and
wall-clock time apart (Chapter 9 adds time markers to the stream).

For wall-clock time, NTP holds a clock within about a millisecond on a local network. PTP (IEEE
1588) with hardware timestamping reaches sub-microsecond accuracy; on Linux, `linuxptp`'s `ptp4l` synchronizes
the card's clock and `phc2sys` the system clock to it. The hospital may need PTP to correlate
events across devices.

### Sleeping precisely: absolute deadlines and timer slack

A periodic task sleeps until an *absolute* deadline: relative sleeps accumulate every oversleep
into drift. This is `minidaq_jitter`'s loop:

```{.cpp include="minidaq/apps/minidaq_jitter.cpp" snippet="loop"}
```

Now the 60 µs median of the first table. The kernel may delay a normal thread's timer by up to
its [timer slack]{.idx key="timer slack"}, to batch wake-ups. The default is 50 µs
(`/proc/self/timerslack_ns`); real-time threads get none. `prctl(PR_SET_TIMERSLACK, ns)` sets it
per thread, as `minidaq_jitter --slack-ns` does (idle, `SCHED_OTHER`, pinned, microseconds):

| Timer slack | min | p50 | p99 | p99.9 | max |
|---|---|---|---|---|---|
| default (50 µs) | 59.3 | 60.4 | 108.5 | 1,040 | 2,465 |
| 1 ns | 9.4 | 10.4 | 25.7 | 143 | 1,866 |

With 1 ns of slack, a normal thread on an idle machine wakes as promptly as a real-time one.
Under load it still waits for its share: slack decides *when the timer fires*, the policy *who
runs once it has*. The remaining 10 µs is the timer interrupt and the context switch.

::: box-mistakes
- **`system_clock` for durations.** It jumps when the time is set. Use `steady_clock`.
- **Relative sleeps in a periodic loop.** Use `clock_nanosleep` with `TIMER_ABSTIME`, or
  `sleep_until`.
:::

## Measuring latency

### The intuition

Latency is a distribution, and the tail is what matters. A DAQ that handles one batch in a
thousand in 50 ms overflows its buffers every few seconds at high rates, while its mean stays near
1 ms. "Will we lose data?" is answered by p99.9, p99.99 and the maximum, over a long run at the
real load, with the sample count and the drops.

### A histogram with fixed memory

An hour at 10,000 batches per second is 36 million samples, and a running mean gives no
percentiles. What works is a histogram with buckets of bounded *relative* width. MiniDAQ's
`LatencyHistogram` follows Gil Tene's HdrHistogram scheme (it is not that library): values below
256 get one bucket each, and every power-of-two range above is split into 128 buckets, so the
relative error is below 0.8%:

```{.cpp include="minidaq/include/minidaq/metrics/latency_histogram.hpp" snippet="index"}
```

The range up to 2^40^ ns (about 18 minutes) takes 4,353 buckets, 34 KiB, allocated once.
Recording takes no allocation, lock or system call:

```{.cpp include="minidaq/include/minidaq/metrics/latency_histogram.hpp" snippet="record"}
```

Each histogram has one writer, so a relaxed load and store suffice; a `fetch_add` would be a
locked instruction for nothing. Readers see a slightly stale, never torn, value. `bm_histogram`
measures 2.71 ns per `record()` and 0.79 µs per percentile. A percentile is reported as the
*highest* value of its bucket, so it never under-reports.

Each stage records its *service time* per batch (processing, not waiting). The write stage
records *end-to-end latency* per batch, from `Batch::origin_ns` to the write. Exercise 4.3 adds
interval queries ("p99.9 over the last second"), which Chapter 6 exposes through the control API.

### Coordinated omission, and the time it was in our own tool

A load generator that waits for each response before sending the next "coordinates" with the
system: during a 200 ms stall it stops sending, so the stall yields one slow sample instead of
200. Gil Tene named this [coordinated omission]{.idx key="coordinated omission"}. Exercise 4.6
simulates 10,000 requests every 1 ms, each served in 100 µs, except one that stalls for 200 ms.
The naive measurement reports p99 = p99.99 = 100 µs. Measured from when each request *should*
have started, p99 is 110 ms: the k-th queued request waits about 200 − 0.9k ms, and the 100th
worst (k = 99) about 110 ms. Figure [](#fig-ch04-omission) shows the two measurements around the
stall. If you know the intended interval, the standard correction adds back the omitted samples:

```{.cpp include="exercises/ch04/e6_coordinated_omission/solution/omission.cpp" snippet="corrected"}
```

```{.figure #fig-ch04-omission src="book/figures/plots/ch04/omission.py" caption="Coordinated omission in Exercise 4.6's simulation. Measured from when each request was sent, the 200 ms stall is one slow sample and p99 is 0.1 ms; measured from when each request was due, every request queued behind the stall is slow, and p99 is 110 ms." alt="Latency on a log scale against request number from 4,950 to 5,260. The naive measurement stays at 0.1 ms except for a single spike at request 5,000. The corrected measurement jumps to 200 ms at request 5,000 and decays slowly back to 0.1 ms by about request 5,222, as the queued requests drain. Labels give p99: naive 0.1 ms, corrected 110 ms." width="80%"}
```

A DAQ looks immune, since the detector does not wait for the PC. But the PC takes the
measurement. In MiniDAQ's first version, the source set `origin_ns` when it *read* a batch's
first word. When the source was delayed, the words that piled up were stamped late, and the stall
vanished from the histogram. The fix is to use the time the data was *due*. A real receiver gets
it from the hardware (a network-card timestamp or a board time marker, Chapter 9); the simulator
returns it from `PacedSource::due_ns(index)`:

```{.cpp include="minidaq/src/pipeline/acquisition_pipeline.cpp" from="// Fill the batch until it is full" to="if (b->full()"}
```

With the fix, the idle `SCHED_FIFO` runs below show a p99 of 44 ms instead of a p99.99 of 52 ms:
the old measurement hid how often the throttle stalled the source. The test
`Pipeline.MeasuresFromDueTimeWhenTheSourceKnowsIt` checks that the pipeline uses the due time.

### cyclictest: the machine's own floor

Before you blame your code, measure the platform. [cyclictest]{.idx key="cyclictest"}, from
`rt-tests`, is `minidaq_jitter` with options and a histogram. It writes 0 to
`/dev/cpu_dma_latency` while it runs, keeping the CPU out of deep idle states. Its numbers are the
floor no application on that machine can beat. On the book's machine (30 s at 200 µs on CPU 1,
`-m`, about 150,000 samples idle; microseconds):

| Load | Policy | p50 | p99 | p99.9 | p99.99 | max |
|---|---|---|---|---|---|---|
| idle | `--policy=other` | 60 | 80 | 171 | 815 | 2,202 |
| idle | `--policy=fifo -p80` | 10 | 26 | 96 | 978 | 6,655 |
| load | `--policy=other` | 66 | 103 | 6,604 | 10,441 | 12,603 |
| load | `--policy=fifo -p80` | 17 | 41 | 267 | 1,457 | 8,431 |

The pattern matches `minidaq_jitter`: under load `SCHED_FIFO` keeps p99.9 at a quarter of a
millisecond where the normal policy reaches 6.6 ms, and the millisecond maxima are the
hypervisor. On bare metal with `PREEMPT_RT` and isolated CPUs, published maxima are tens of
microseconds. One detail matters for every parser: the `# Total:` line counts only samples inside
the histogram range, and overflows are reported separately. Figure [](#fig-ch04-cyclictest) shows
the whole distributions.

```{.figure #fig-ch04-cyclictest src="book/figures/plots/ch04/cyclictest.py" caption="cyclictest on the book's VM: the share of wake-ups later than each latency, for the normal and the real-time policy, idle and under load. The real-time curves fall off ten times earlier; every curve keeps a tail into the milliseconds, the hypervisor." alt="Four falling step curves on log-log axes: the share of wake-ups later than a latency from 5 to 20,000 microseconds. The SCHED_FIFO curves drop steeply between 10 and 30 microseconds; the normal-policy curves drop near 60 microseconds, the timer slack. Under load the normal policy keeps about 1 percent of wake-ups beyond 1 ms. All four curves have thin tails reaching several milliseconds." width="85%" inputs="measurements/ch04/cyclictest"}
```

### MiniDAQ's end-to-end latency

`minidaq_latency` runs the full pipeline from a `PacedSource` at a fixed rate, with the drop
policy at the entry, and prints every stage's service time and the end-to-end latency. The rate
must be fixed: a source that produces as fast as it can measures queueing, not processing. These
runs are at 10 M words/s for 20 s, with batches of 4,096 words (about 49,000 batches), for the
three profiles, idle and under the same `stress-ng` load, three runs each: median, range in
brackets.

First, what was delivered. "Dropped" is the share of the 200 M words that the source read and
discarded because the pipeline was full. "Behind" is the share that was due but never read
(`behind schedule` in the output):

| Load | Profile | Dropped | Behind at stop |
|---|---|---|---|
| idle | all three | 0 | 0 |
| load | default | 11.6% [10.6, 12.8] | 24% [23, 31] |
| load | rt-pin | 4.9% [4.9, 8.2] | 37% [35, 37] |
| load | rt-fifo | 0 | 0 |

Then the end-to-end latency, measured from when the data was due, in **milliseconds**:

| Load | Profile | p50 | p99 | p99.9 | max |
|---|---|---|---|---|---|
| idle | default | 0.78 | 1.8 [1.6, 2.2] | 5.8 [4.3, 14] | 12.5 [6.4, 19] |
| idle | rt-pin | 0.75 | 2.2 [1.4, 3.2] | 5.8 [5.0, 8.7] | 12.2 [10, 17] |
| idle | rt-fifo | 0.70 | 44 [44, 45] | 50 [49, 50] | 53 [51, 53] |
| load | default | 2,835 | 4,765 | 4,918 | 4,918 |
| load | rt-pin | 3,221 | 7,315 | 7,416 | 7,420 |
| load | rt-fifo | 5.6 [5.0, 5.9] | 52 [50, 215] | 61 [60, 281] | 69 [63, 291] |

Five lessons come out of these tables.

**Idle, the profiles barely matter, except one that hurts.** All three deliver everything with a
median of about 0.75 ms: filling a 4,096-word batch at 10 M words/s takes 0.41 ms, and the
synthetic source costs about 87 ns per word, 356 µs per batch. rt-fifo has a p99 of 44 ms: its source is busy
about 90% of the time at `SCHED_FIFO`, so the throttle stops it every second. Without isolated
CPUs, a busy real-time thread is worse than none.

**Under load, normal threads cannot keep up.** The default profile's source gets only its fair
share of a CPU. By the end of a run a quarter of the input has not been read and another 12% was
dropped, and latency grows to seconds. A real scanner's buffers overflow within milliseconds.

**Pinning without priority makes it worse.** rt-pin pins the source to CPU 1, where a load
process also runs, and the scheduler can no longer move it to a quieter CPU. Over a third of the
input is never read. Pinning helps only once the CPU is reserved.

**Real-time priority keeps the pipeline alive under load.** With rt-fifo, nothing is dropped and
nothing falls behind. The median rises to 5.6 ms because pair and write share CPU 0 with the
load. The tail is the throttle (about 50 ms) and, in one run of three, a 0.2 to 0.3 s stall: that
is why runs are repeated. On the acquisition PC, isolate CPUs for the busy stages (Section 4.2)
and keep every real-time thread well below 95% busy.

**The first version of this table was wrong.** With read-time origins it reported a median of
20 ms and a maximum of 124 ms for the loaded default profile. The truth was seconds. The run had
printed the drop count and no backlog at all. So `minidaq_latency` now reports both, and a
latency number without its drop and backlog counts is not a result. Figure [](#fig-ch04-endtoend)
shows the latency table as curves.

```{.figure #fig-ch04-endtoend src="book/figures/plots/ch04/endtoend.py" caption="MiniDAQ's end-to-end latency by profile, idle and under load (medians of three runs). Idle, the rt-fifo profile's tail is the real-time throttle; under load only rt-fifo keeps up, and the other two fall seconds behind." alt="Two panels of latency in ms on a log scale across p50, p99, p99.9 and max. Idle: default and rt-pin rise from 0.8 to about 12 ms; rt-fifo jumps from 0.7 to about 44 to 53 ms. Under load: default and rt-pin are at 3 to 7 seconds at every percentile, falling behind and dropping data; rt-fifo stays between 5.6 and 69 ms." width="100%"}
```

### Reading a latency report

A latency report means something only when it states:

- **The load and the rate.** Latency at 10% load and at 90% load are different quantities.
- **The duration and the number of samples.** A p99.99 from 10,000 samples is a single sample;
  a stable estimate needs 100 times more samples than 1 / (1 - percentile).
- **Drops.** A run with drops is a failed run, not a fast one.
- **The tail and the maximum:** p50, p99, p99.9, p99.99 and the maximum.
- **Repetitions and spread.** Three runs with a range, not one.

::: box-mistakes
- **Latency without load.** Measure at the product's rate and its worst co-located load
  (reconstruction, a disk copy, a service tool).
:::

::: box-regulated
- **Timing requirements need numbers.** "The acquisition shall not lose data" is not testable.
  "At 10 M singles/s, the end-to-end latency p99.99 shall be below X ms over a 1-hour
  acquisition, with zero drops, on the specified acquisition PC and configuration" is. X comes
  from the front-end buffer size, and the requirement belongs in the SRS (Chapter 14 traces it
  to tests).
- **The configuration is part of the product.** Kernel version and parameters, the real-time
  profile, CPU isolation, BIOS settings (SMT, power states) and the PC model all affect the
  result. They are configuration items, and changing any of them means re-running the timing
  verification. IEC 62304 treats the operating system as SOUP, with its version recorded and
  its anomalies evaluated (Chapter 14).
- **Failing safe at start-up.** MiniDAQ reports a profile that failed to apply instead of
  refusing to run, which is right for development. For a clinical acquisition, decide in the
  risk analysis (Chapter 15) whether a run may start without memory locking or real-time
  scheduling, or must refuse with a clear message.
- **Verification evidence.** Keep the raw histograms of the verification runs. The histogram
  is the evidence; a table typed from it is a claim.
:::

::: box-askteam
1. Which kernel does the acquisition PC run (version, `PREEMPT_RT` or not), and who owns its
   configuration (boot parameters, isolated CPUs, interrupt affinity)?
2. How much buffering do the front-end boards and the network card provide, in milliseconds at
   peak rate? That is the latency budget the PC must meet.
3. Which threads of the current acquisition software run with real-time priority, on which
   CPUs, and what else runs on the PC during an acquisition (reconstruction, viewers, backups)?
4. How are singles timestamped, how is the clock distributed to the boards, and how is board
   time related to PC time?
5. Is there an existing latency or overflow test, how long does it run, and where are its
   results kept?
:::

## Exercises {.unnumbered}

**Exercise 4.1 (E): Measure your machine with cyclictest.** *Goal:* measure wake-up latency under
the normal scheduler and `SCHED_FIFO`, idle and loaded, and write the parser that turns cyclictest's
histogram into percentiles. *Time:* 60 minutes plus measurement. The starter, the acceptance tests
and the hints are in `exercises/ch04/e1_cyclictest/`.

**Exercise 4.2 (M): Pin the pipeline stages and compare the tail.** *Goal:* parse Linux CPU lists,
place the five stages on the CPUs you may use, generate a real-time profile, and measure the
end-to-end p99.9 with and without pinning and `SCHED_FIFO`, idle and loaded. *Time:* 2 hours. The
starter, the acceptance tests and the hints are in `exercises/ch04/e2_pin_stages/`.

**Exercise 4.3 (H): Per-stage latency you can query while it runs.** *Goal:* one histogram per
stage, snapshots from any thread, percentiles over the interval between two snapshots without
resetting anything, and exact JSON for the control API. *Time:* 3 hours. The starter, the acceptance
tests and the hints are in `exercises/ch04/e3_stage_histograms/`.

**Exercise 4.4 (M, extra): An arena that never page-faults on the hot path.** *Goal:* a bump arena
whose pages are faulted in, and optionally locked, when it is created. *Time:* 90 minutes. The
starter, the acceptance tests and the hints are in `exercises/ch04/e4_prefault_arena/`.

**Exercise 4.5 (E, extra): A calibrated TSC clock.** *Goal:* read the TSC, detect an invariant TSC
from `/proc/cpuinfo`, and calibrate ticks against `CLOCK_MONOTONIC`. *Time:* 60 minutes. The
starter, the acceptance tests and the hints are in `exercises/ch04/e5_tsc_clock/`.

**Exercise 4.6 (M, extra): Coordinated omission.** *Goal:* simulate a closed-loop load generator
with one stall, and show that the naive measurement hides it while measuring from the intended start
and the HdrHistogram-style correction both expose it. *Time:* 90 minutes. The starter, the
acceptance tests and the hints are in `exercises/ch04/e6_coordinated_omission/`.

## MiniDAQ milestone: deterministic acquisition on Linux {.unnumbered}

::: box-milestone
**Goal.** The pipeline applies a real-time profile (memory locking, stack prefaulting,
per-stage CPU and scheduling policy) before it starts, reports what was applied, records
per-stage service time and end-to-end latency in fixed-memory histograms measured from when
data was due, and comes with two tools that measure the platform and the pipeline.
**Start:** tag `ch03`. **End:** tag `ch04`.
:::

1. Add `minidaq/include/minidaq/core/clock.hpp` (`monotonic_ns()`) and
   `minidaq/include/minidaq/metrics/latency_histogram.hpp`.
2. Add the real-time helpers `minidaq/include/minidaq/rt/realtime.hpp` and
   `minidaq/src/rt/realtime.cpp`: pinning, scheduling, thread names, timer slack, stack
   prefaulting, `mlockall`, per-thread page-fault counters, and the profile parser and
   formatter.
3. Extend the pipeline: `PipelineConfig::rt`, `max_batch_delay` (a partially filled batch is sent
   once its oldest word is 500 µs old, so that low rates do not wait for full batches) and
   `due_time_ns`; `enter_stage()` in every stage with a `std::latch` so that `start()` returns
   after all settings are applied; `stage_latency()`, `end_to_end_latency()`, `rt_status()` and
   `memory_locked()`.
4. Add `minidaq/include/minidaq/sim/paced_source.hpp` and the profiles `default.conf`,
   `rt-pin.conf` and `rt-fifo.conf` under `minidaq/profiles/`.
5. Add the tools `minidaq/apps/minidaq_jitter.cpp` and `minidaq/apps/minidaq_latency.cpp`, and
   `benchmarks/bm_histogram.cpp`.
6. Add the unit tests `test_latency_histogram.cpp`, `test_realtime.cpp` and
   `test_paced_source.cpp`, and extend `test_pipeline.cpp` with the latency, profile and due-time
   tests. Tests must pass without privileges: a test that needs `CAP_SYS_NICE` or
   `CAP_IPC_LOCK` checks for it and skips with a message.
7. Run `minidaq_latency` on your machine with the three profiles, idle and loaded, three times
   each, and record the results with the machine description in your learning log.

**Definition of done.** `ci/run_all.sh` is green on all four presets. `start()` returns with a
complete `rt_status()`. `minidaq_latency --rate 10e6 --seconds 20 --profile
minidaq/profiles/rt-pin.conf` reports zero drops on an idle machine, and the latency table
includes p99.9, p99.99 and the maximum. Tag `ch04`.

## Summary {.unnumbered}

- A DAQ's requirement is a bounded tail: report p99.9, p99.99 and the maximum, with the load,
  sample count, drops and backlog, measured from when the data was due.
- `SCHED_FIFO` kept the wake-up p99 at 52 µs under load where the normal policy reached 7.7 ms;
  give each busy real-time thread its own isolated CPU and keep it under the 95% throttle.
- Pinning without priority made the loaded pipeline worse: isolate, then prioritize, and check
  `rt_status()`.
- Lock memory, prefault stacks and buffers by writing, and count faults in tests.
- Event time comes from the hardware, intervals from `CLOCK_MONOTONIC`; sleep until absolute
  deadlines and mind the 50 µs timer slack.

## Further reading {.unnumbered}

- Linux kernel documentation, "Real-Time group scheduling",
  <https://docs.kernel.org/scheduler/sched-rt-group.html>, and "Deadline Task Scheduling",
  <https://docs.kernel.org/scheduler/sched-deadline.html>.
- Linux kernel documentation, "The kernel's command-line parameters" (`isolcpus`,
  `nohz_full`, `rcu_nocbs`, `hugepages`),
  <https://docs.kernel.org/admin-guide/kernel-parameters.html>, and "NO_HZ: Reducing
  Scheduling-Clock Ticks", <https://docs.kernel.org/timers/no_hz.html>.
- Linux kernel documentation, "Transparent Hugepage Support",
  <https://docs.kernel.org/admin-guide/mm/transhuge.html>.
- The Linux Foundation Real-Time Linux project wiki, including the cyclictest documentation,
  <https://wiki.linuxfoundation.org/realtime/start>.
