# Integration, system and hardware-in-the-loop testing {#ch19}

::: box-why
A unit test shows that one piece of code meets its specification. A scanner fails between the
pieces: two units that together do what neither specification allows, a client and a server that
disagree on an exit status, a program that runs ten minutes in CI and leaks for eight hours at a
site. IEC 62304 asks for integration testing of class B and C software and for system testing of
every class, with procedures, pass criteria and records. A DAQ engineer writes many of those tests.
This chapter builds them for MiniDAQ, and the first system test finds a defect no unit test could
see.
:::

**A day in the life.** The last system test before the 0.4 review runs the same seeded acquisition
twice through the real server and checks that both runs wrote the same records. You expect a
formality: the sorter has ten properties and a mutation score above 90%. The test fails. The
counts and spectra are equal; the SHA-256 of the records is not. Record 135,698 of 231,650 is a
pair whose two singles have the same time stamp, with crystals A and B swapped. Each unit does what
its specification says, and together they leave the order of equal times to chance. The fix is
five lines. The problem report, the requirement and the property take the rest of the day.

**Before you start.** Chapter 3 (the pipeline and its batches), Chapter 6 (the control API and the
state machine), Chapter 9 (the readout link and its sequence numbers), Chapter 10 (the coincidence
sorter), Chapter 17 (TLS and tokens) and Chapter 18 (unit tests, properties and coverage). The
system tests are in Python with the standard library only. Reading: about 3 hours. Exercises: 8 to
10 hours. Milestone: 5 hours. If time is short, do Exercises 19.1 to 19.3 and leave the extras.

## Test levels

### The intuition

Each test level reaches one place where a defect can live:

- A **unit test** runs one unit through its interface, with everything else replaced: the sorter
  with a vector of singles, the writer with a temporary directory. It is fast and exact, and finds
  only what is inside the unit.
- An **integration test** runs several units together in one process: the pipeline with its
  stages and queues, the service with its ports, the control server with the service. It finds
  mistakes in how units fit: a stage that assumes the previous one sorted its output, a port
  called in an order its fake never saw.
- A **system test** runs the shipped programs, each in its own process, through the interfaces an
  operator and a board use: options, signals, TCP or TLS, UDP, files, exit status. It finds what
  lives between programs and in code no other level reaches: `main()`, option parsing, the
  start-up token, the shutdown on a signal.
- A **hardware-in-the-loop** (HIL) test replaces the simulated board by a real one, on a bench.
  It finds what the simulation leaves out: the real link's timing and loss under load, the
  firmware at start and stop, the network interface's buffers and interrupts.

Test a defect at the lowest level that can show it. A failing system test says something is wrong
somewhere; a failing unit test says which line. When a system test finds a defect that a unit test
could show, add that test too.
Figure [](#fig-ch19-levels) nests the levels.

```{.figure #fig-ch19-levels src="book/figures/tikz/ch19/levels.tex" caption="Test levels as nested scopes, with what each reaches and how often MiniDAQ runs it." alt="Four nested rounded boxes: unit inside integration inside system inside hardware in the loop. Each is labelled with what it exercises, from one unit with the rest replaced to a real readout board on a bench, and with its cadence: every change for the inner three, each product release for the outermost." width="85%"}
```

### MiniDAQ's levels

MiniDAQ has had unit and integration tests since Chapter 1, in one GoogleTest binary
(`minidaq_unit_tests`). This chapter adds the system tests in `minidaq/tests/system/` and the soak,
and writes the levels down in a system test plan (`docs/regulatory/verification/stp.md`, section
"Test protocols and reports" below):

| Level | What it verifies | Where | Runs |
|---|---|---|---|
| Unit | one unit through its interface | `tests/unit/` | every change |
| Integration | units in one process: pipeline, service, control | `tests/unit/` | every change |
| System | the shipped programs through their real interfaces | `tests/system/` | every change |
| Soak | one long acquisition: memory, counters, latency | `tools/soak.py` | each release |
| HIL | the system with a real readout board | a bench | each product release |

The test directories are under `minidaq/`. The unit and integration tests carry the CTest label
`unit`, the system tests `system`. Every
change runs them in all six presets, and the product's own tests in the `product` preset. The
hardware-in-the-loop row is what a product would do (assumption: confirm with team). The system
tests run under the sanitizers too: a use-after-free in the server's shutdown path is found by
`asan-ubsan` running the real server, not by a unit test that never calls `main()`.

Since 2.0 the `product` preset builds the server without the simulator (CR-0029), so tests that
configure the synthetic source cannot run on it. The product gets its own tests.
`test_product_system.py` checks that it refuses the synthetic source and simulated boards with
the reason, and reads its symbols with `nm` to show that no simulator code is in it.
`test_readout_system.py` runs it on UDP data from `minidaq_send`, as from a board. In a development
build the same file checks the opposite, so a broken symbol check cannot pass.

### Testing the programs as shipped

A system test starts real processes, with their problems: ports that are taken, files left
behind, programs slow to start and slow to stop. MiniDAQ's harness,
`minidaq/tests/system/systest.py`, solves each once:

- **Free ports.** The server takes `--port 0`, binds a port the kernel chooses, and prints it in its
  banner (`control API on 127.0.0.1:PORT (`), which the harness reads. The UDP readout does the
  same, and the status report gives its port. No two tests compete for a port, so they run in
  parallel.
- **Isolation.** Every test case gets its own temporary directory and runtime directory
  (`MINIDAQ_RUNTIME_DIR`) for the start-up token, and its own server with that directory as data
  root (`--data-root`, CR-0048). No test depends on another's leftovers or on test order.
- **Waiting.** Every wait polls for a condition with a deadline; none sleeps for a fixed time
  (coding standard rule 5.5, CAPA-0001 of Chapter 16). The sanitizer presets run programs several
  times slower, so `MINIDAQ_TEST_TIME_FACTOR` (10 there, 1 elsewhere) stretches every deadline. A
  deadline is when waiting longer is pointless, not the time the test expects to need.
- **Missing programs fail.** CTest sets `MINIDAQ_APPS` to the build's directory. An early version
  skipped a test whose program was missing, so a run without `MINIDAQ_APPS` passed with every test
  skipped. Now a missing program is a failure that says what to set.

```{.python include="minidaq/tests/system/systest.py" snippet="harness"}
```

The harness also has a `Server` context manager that starts `minidaq_server` and stops it with a
signal, returning exit status and output; a `Ctl` wrapper that runs `minidaq_ctl` and parses its
JSON; a small PKI made with `openssl` for the TLS tests; and a reader of list-mode files (MDQ-L2,
and the MDQ-L1 of files written before release 3.0). It uses only the Python standard library, so
the test tools add no SOUP.

::: box-mistakes
- **A sleep instead of a condition.** `time.sleep(2)` followed by an assertion passes on your
  machine and fails on a loaded CI runner, or wastes two seconds on every run when one would do.
  Poll for the condition with a deadline.
- **A test that skips for a missing program.** A skip is reported as success by most runners.
  If the program under test cannot be found, that is a broken test setup: fail.
- **Fixed ports and shared directories.** A test that binds port 7700 cannot run next to another
  that does, or next to a developer's own server. Let the kernel choose and read the choice back.
- **Testing only the debug build.** The release build is what ships, and its optimizer exposes
  undefined behavior that a debug build hides. Run the system tests in every preset, and record
  the report of the release build (section "Test protocols and reports").
- **Asserting on log text.** A test that greps for "acquisition started" breaks when someone
  rewords a message. Assert on the interfaces: status fields, exit codes, files.
:::

## The control client against the server

### Exit status, roles and shutdown

Chapter 18's coverage report showed two class B items without an automated test: the client
`minidaq_ctl` (6 of 237 lines reached) and the server program's `main()` (not run at all). Their
parts are tested in `TlsStream`, the token store and the protocol, but nothing tested how the
programs join them. That is problem report MDQ-PR-015, released with until this chapter.

A test needs a requirement first. The SRS (version 8) adds four, and the coverage review below a
fifth:

- **SRS-CTL-040**: the client authenticates before the command, prints the response, and exits
  with `0` if the command was accepted, `1` if the server refused it or the token, and `2` on a
  usage, token-file or connection error. A script that drives the DAQ depends on those numbers.
- **SRS-CTL-041**: given a CA file, the client sends nothing, neither token nor command, to a
  server whose certificate that CA did not sign or that is not certified for the address.
- **SRS-CTL-042**: `wait` polls the status until a state or a deadline, and exits with `1` at the
  deadline.
- **SRS-CTL-043**: the server refuses contradicting options, and on `SIGINT` or `SIGTERM` stops
  and drains a running acquisition, records the shutdown in the audit trail, removes its start-up
  token and exits with `0`.
- **SRS-CTL-044**: given `--config FILE`, the server configures the acquisition from the file at
  start-up, or exits with a nonzero status and the file's errors.

The tests in `test_control_system.py` follow the requirements: a full run driven by the client, exit
`1` for a refused command and `2` for a missing server, an observer token refused `configure` with
`forbidden`. The shutdown test sends `SIGTERM` during a run and reads the audit trail: the stop by
the signal comes before the end of the run, the shutdown is the last entry, and the run's record
says the run is complete. No unit test can check that order: it spans three components and a
signal handler.

### A client that must refuse an impostor

SRS-CTL-041 is part of a risk control (hazard H-08 of Chapter 15: an operator token handed to an
impostor). Testing it means building the impostor: a TLS server in Python's `ssl` module, with a
certificate the client must not accept. The test points the client at it with a real token and
records every byte the impostor receives:

```{.python include="minidaq/tests/system/test_control_system.py" snippet="impostor"}
```

One impostor's certificate is signed by another CA. The other's is signed by the right CA but
certified for `10.0.0.7` instead of the address the client connected to. In both cases the client
exits with `2` and names the certificate in its error, and the impostor receives nothing. That
last assertion matters most: a client that sent its token and then complained would pass the
exit-status check and fail this one.

This is a **negative control**: a test that shows the check can fail. A test that only connects to
the right server shows that TLS works, not that the client checks anything. Every safety-relevant
check needs a test with input it must refuse.

With these tests, unit and system tests together reach 81.9% of the client's lines and 77.0% of
its branches (from 2.5% and none), and 80.4% of the server program's lines and 81.1% of its
branches (from not run at all). The branches still open are operating-system failures, TLS
failures after the handshake, option-parsing variants and a few rare server paths.
`measurements/ch19/README.md` reviews them group by group, and MDQ-PR-015 is closed with those
numbers. One group was not accepted: the server's `--config` option had no requirement and no
test. It got both (SRS-CTL-044), which is what a coverage review is for.

## Golden data and reproducibility

### Exact comparison

**Golden data** is the recorded output of a reviewed and accepted run, against which later runs
are compared. `minidaq/tests/system/golden/seed1.json` keeps what a one-second acquisition with the
synthetic source and seed 1 wrote: the prompt and delayed counts, a SHA-256 of every record in
order, and histograms of the prompts' energies and time differences. The digest is small enough
for the repository and exact enough to show a change in any record:

```{.python include="minidaq/tests/system/test_acquisition_system.py" snippet="summary"}
```

An **exact comparison** is right where output must be reproducible: the same configuration and seed
must give the same records (SRS-SYS-004). Without that, a regression test cannot tell a change from
noise, and a site's problem cannot be reproduced on a desk. Figure [](#fig-ch19-golden) shows the
exact comparison and the statistical one of the next sections.

```{.figure #fig-ch19-golden src="book/figures/tikz/ch19/golden.tex" caption="Golden data. The same seed must give the same records; another seed must not differ by more than chance; only a person, on purpose, writes the golden file." alt="A run with seed 1 is compared exactly with golden/seed1.json, which holds counts, a SHA-256 of the records and two histograms. A run with seed 2 is compared statistically, with p at least 0.001, using a binomial test of rates and a chi-square test of histograms. An update-golden box, run by a person with a change request, writes the file." width="85%"}
```

### The defect that two correct units made

The first run of the exact test failed. Two acquisitions with seed 1 wrote the same counts and
spectra, and different records: equal up to record 135,698 of 231,650, a prompt with a time
difference of 0 whose crystals A and B were swapped. Problem report MDQ-PR-017 records the
investigation.

The pipeline's sort stage (Chapter 3) orders each batch by time, then crystal, as its
specification says. Batches are cut by size and by time (`max_batch_delay_us`), so where a batch
ends depends on scheduling. Two singles with equal time stamps in one batch come out in crystal
order; in two batches, in arrival order. The coincidence sorter (Chapter 10) takes singles in time
order, and its specification says nothing about equal times; it took the first to arrive as
single A. Both units met their specifications. Together, the output depended on where the batch
boundaries fell.

No unit test could find it. The properties of Chapter 18 fed the sorter directly, without batches,
and their reference model took equal times in the same arrival order as the sorter. Only a test of
the two units together, with real scheduling, could show the defect, and only an exact comparison
could see it: the swapped pair changes no count and no histogram.

The fix makes the sorter's output a function of the singles alone. A single that arrives with the
same time as the singles before it is moved into crystal order, among the singles still in an
open window:

```{.cpp include="minidaq/src/processing/coincidence_sorter.cpp" snippet="insert"}
```

The rest of the change makes it stay fixed:

- a requirement, **SRS-SRT-013**: singles with equal times are taken in crystal order, whatever
  the order of arrival (and, since the wide property search of release 0.4.0 found two singles
  of one crystal with one time stamp, MDQ-PR-027, those in energy order);
- a unit-level property, `TheOrderOfTiesDoesNotMatter`, which permutes singles of equal times and
  requires the same coincidences, with a generator that makes equal times common (about one step
  in thirteen); it fails without the fix;
- the properties' reference model, which now orders ties the same way;
- a second exact system test with small batches and short batch delays
  (`batch_size` 257, `max_batch_delay_us` 50), which moves the boundaries everywhere;
- the evaluation: not safety relevant, because both orders describe the same coincidence (same
  line of response, energies and time, and a time difference of 0 has no sign), but a real
  defect, because reproducibility is a requirement.

Exercise 19.4 is this defect in small: a batcher and a pairer that are correct alone, five seeded
mistakes in how they work together, and a test that finds four of them without knowing any
answer.

### Statistical comparison

Another seed gives other records, so the exact comparison does not apply. The run with seed 2
must not differ from the golden run by more than chance (SRS-SYS-005). A statistical test needs
three decisions: what to compare, with which test, and at which significance level. MiniDAQ
compares four things: the prompt rate, the delayed rate, the energy spectrum and the spectrum of
time differences.

```{.python include="minidaq/tests/system/test_acquisition_system.py" snippet="statistical"}
```

**Two rates.** Two Poisson counts `n1` in time `t1` and `n2` in time `t2` have the same rate if,
given their sum, `n1` is binomial with probability `t1 / (t1 + t2)`. The exact two-sided binomial
test of that is the conditional test of two Poisson means (Further reading). MiniDAQ computes it
exactly up to 200,000 counts, where an approximation would be poor, and by the normal
approximation above. The exact test is conservative: it rejects at most as often as the
significance level says.

```{.python include="minidaq/tests/system/stats.py" snippet="rates"}
```

**Two histograms.** Two histograms come from the same distribution if each bin's counts are in
proportion to the totals. The chi-square test of homogeneity measures the departure from
proportion. Its statistic follows a chi-square distribution with one degree of freedom less than
the number of bins, as long as no bin expects too few counts. Sparse bins in a spectrum's tails
are merged with their neighbors until each expects at least five (Cochran's rule of thumb, Further
reading):

```{.python include="minidaq/tests/system/stats.py" snippet="homogeneity"}
```

**The significance level.** A comparison fails when its p-value is below `0.001`. With four
comparisons per run, a correct build fails about 0.4% of runs by chance, about one in 250. The
seeds are fixed, so a chance failure appears only when a change of the output moves the run to
another sample, which needs review anyway. At `0.05`, one correct change in five would fail; at
`1e-6`, real differences would pass. The test plan states the level and the reason.

The statistics are in `minidaq/tests/system/stats.py`, in plain Python: the regularized incomplete
gamma function for the chi-square distribution, the exact binomial, and the merging. A tool that
decides whether a release passes must itself be verified (Chapter 20). `test_stats.py` checks the
functions against tabulated chi-square quantiles and a binomial computed by hand. It also checks
that p-values are uniform when the null hypothesis holds: of many comparisons of two samples from
one distribution, about 5% fall below 0.05 and about 1% below 0.01.

### Can the comparison fail?

A pass says the difference was not larger than chance makes likely, not that there was none. Two
checks keep the comparison honest.

The first is a **negative control**: a really different run must fail. The test runs seed 2 with
an energy window 5 keV narrower on each side (440 to 580 keV instead of 435 to 585 keV), and
requires the energy comparison to fail. If it passed, the comparison would be too blind to trust.

The second is the **power** of each comparison: the smallest difference it finds with a stated
probability. Power falls with the counts. The golden run has a few hundred thousand prompts but
only a few thousand delayed coincidences. So the prompt comparison sees a change of about 1%, and
the delayed comparison only one of more than 10% (Exercise 19.2 computes both and checks them by
simulation). A pass of the delayed comparison is weak evidence: the test plan should say so, or
the run should be longer.

### Changing golden data

Golden data is written only by `test_acquisition_system.py --update-golden`, after a change meant
to change what the DAQ writes, and its diff is reviewed with that change. The fix of MDQ-PR-017 was
such a change: the digest changed, the counts and histograms did not. The change request says why
the output changes, and the reviewer checks that only that changed. A golden file updated without
a reason, to make a test pass, is a nonconformity: it turns the test into a record of whatever the
code does today.

::: box-mistakes
- **Golden data that is regenerated by CI.** A golden file written by the same run that is
  compared with it can never fail. Golden data is written by a person, on purpose, and reviewed.
- **An exact comparison of random output.** Comparing histograms bin by bin for equality, or a
  rate within "5%", fails at random or passes everything. Use a test whose error rate you know.
- **No negative control.** A comparison that has never been shown to fail may be unable to.
- **Reading a pass as "no difference".** A pass with few counts means little. Know the power.
- **Many comparisons at one level.** Twenty comparisons at `0.05` fail a correct build in two
  runs of three. Count the comparisons when you choose the level.
- **Bins that expect almost nothing.** The chi-square approximation breaks in sparse tails, and the
  test fails on noise. Merge sparse bins, or use fewer.
:::

## Replayed and simulated data

### A board that damages its stream on purpose

The UDP readout of Chapter 9 receives packets from a readout board. On the bench there is a board;
in CI there is `minidaq_send`. It simulates singles, cuts them into MDQ-R1 packets with sequence
numbers, and damages the stream on purpose: it drops some packets, delays some (sends them after
higher sequence numbers), and sends some twice. Then it reports exactly what it did:

```
singles 223355 in 0.5 s of detector time (1e+06 Bq)
packets 1228 of up to 182 words, sequence 0 .. 1227
injected: lost 13, delayed 15, duplicated 13, both delayed and duplicated 0
sent 1228 datagrams, 1.81 MB in 0.500 s: 2456 packets/s, 28.9 Mbit/s, 0 send errors
```

The server's link counters must account for every packet. The sequence tracker gives a gap a
limited time and number of packets to be filled (Chapter 9). A delayed packet that arrives in time
is put back in order and counted as reordered. One that arrives after its gap was given up was
already counted as lost, and is dropped as stale, like a duplicate. So the identities are:

```{.python include="minidaq/tests/system/test_readout_system.py" snippet="damaged"}
```

The test asserts that the stream contained all three kinds of damage: a run with no duplicate
would check nothing about duplicates. It also asserts that the run is marked incomplete, with the
loss counter named. Two more tests send a clean stream, which must arrive complete, and a stream
whose sequence numbers start 100 below 2^32, which must cross the wrap without a loss or a resync.
Exercise 19.1 writes the full set of accounting identities and checks them against recorded runs.

The end of the `injected` line exists because the first version of this test was right by luck. It
passed with 1% of each kind of damage, and failed by two packets on Exercise 19.1's test data at 5%.
A packet can be delayed and duplicated at once. The sender then sends the copy on time and the
original late, so the late one is a duplicate, and the identities counted it twice. At 1% the chance
of both is one in ten thousand, and the run of seed 5 had none; at 5% it is one in four hundred, and
the run of seed 8 had two. The sender did not report the overlap, so no test could account for it.
Problem report MDQ-PR-018 records the defect in the test tool. `minidaq_send` now reports such
packets, the identity subtracts them, and a second test runs with 5% of each and requires at least
one. The lesson of the negative control applies to test data: a test is only as good as the cases
its input contains, so make it assert that they are there.

The new test then found a defect in the shipped code. It passed on a quiet machine and failed in
one run of the coverage report, which runs all tests in parallel. With the four CPUs loaded on
purpose it failed eight times in eight, always with `packets_reordered` one or two too high. The
tracker counted a packet as reordered as soon as it arrived after a higher sequence number, before
checking whether it was a copy of one already held. A late original whose on-time copy waited
behind an earlier gap was counted reordered and stale. Under load the server reads larger batches,
packets wait longer, and the case becomes common. Nothing was lost or misordered, and the counter
is not part of the integrity verdict, but a wrong diagnostic sends a link investigation the wrong
way. Problem report MDQ-PR-019 records it. The tracker now counts a packet as reordered only when
it is used, and the unit test `ALateCopyOfAHeldPacketIsNotReordered` fails without the change. A
system test that is flaky under load is reporting something: find it before you call it flaky.
And run system tests under load on purpose, because a quiet machine's timing hides cases.

### Replaying recorded data

A simulation produces what its model knows; a recording produces what happened.
`ReplaySource` (Chapter 11) replays a recorded stream of MDQ-P1 words at a fixed rate, so the
throughput measurements see a simulated phantom's energies and coincidences rather than uniform
words. At the packet level, a capture of what a board sent turns a field problem into a test: the
same UDP datagrams, in the same order and with the same gaps, can be sent again as often as needed.
Exercise 19.5 builds that tool, records a damaged stream, and shows that two replays give
identical runs.

A replay is a test only if the system's decisions depend on what it receives, not on when. Most of
MiniDAQ's do: sequence numbers, time stamps and energies decide everything the sorter does. One
does not: the tracker gives up a gap after `max_hold_us` (1 ms by default). A delayed packet that
arrives 0.9 ms after its gap opened is used in one replay and too late in the next. A replay test
sets the hold time long, so that the reorder window decides. A real link keeps the short default,
because a DAQ cannot hold data for a packet that may never come. Know which decisions the clock
makes before you trust a replay to repeat.

## Soak tests

### What only time shows

Some defects need hours to show: a slow memory leak, a 32-bit counter that wraps after 4.3 billion
events (about 72 minutes at a million singles per second), a queue that grows one element per
second, latency that drifts, a file handle never closed. A **soak test** (also called an endurance
test) runs the system at working load for a long time and watches it.

The design questions are what to sample, how often, and how to judge. MiniDAQ's soak,
`tools/soak.py`, runs one acquisition of the synthetic source at 1,000,000 singles/s through
`minidaq_server`. Every 10 seconds it samples the server's resident memory (`VmRSS` from `/proc`),
the sorter's input counter, the losses and faults, and the p99 and maximum end-to-end latency of
the interval. Every sample goes to `samples.csv`, so the judgment can be checked and repeated.

### Judging a trend

Resident memory is noisy: the allocator returns and takes pages, the kernel reclaims, a buffer is
touched for the first time. A soak that fails when the last sample exceeds the first fails at
random. MiniDAQ's soak skips a 10-minute warm-up, fits a least-squares line through the rest, and
fails only if the slope exceeds the limit (1 MiB per hour) by more than two standard errors:

```{.python include="tools/soak.py" snippet="slope"}
```

The longer the run, the smaller the standard error, and the smaller the leak it can find. Exercise
19.3 extends the judgment to latency drift, counters that go down, stalls, losses and faults, and
asks what a single late allocation does to a straight line.

### MiniDAQ's soak

SRS-SYS-003 asks for 8 hours at 1,000,000 singles/s without a loss, a fault or memory growth above
1 MiB per hour after the first 10 minutes. The release checks run 30 minutes on the book's 4-vCPU
machine. The 8-hour run belongs to the system test on the acquisition PC, which the SRS states as
an assumption to confirm with the team. The 30-minute run of this chapter
(`measurements/ch19/soak/`):

| Quantity | Result |
|---|---|
| Singles in | 1,800,032,317 in 30.0 minutes (1,000,018/s) |
| Losses, faults | none; the run complete |
| Resident memory | 29.7 MiB at the start, 30.3 MiB at the end, 30.4 MiB at most |
| Trend after 10 minutes | -0.006 MiB/h, standard error 0.033 MiB/h (121 samples); limit 1 MiB/h |
| p99 latency per interval | median 1.33 ms; 5 of 181 intervals above 5 ms, at most 16.2 ms |
| Verdict | pass |

The latency outliers likely came from the machine, which was building this chapter's exercises
during the run. The measurement's README records that as a deviation. The soak does not judge
latency, but a report must state such a fact rather than leave it for a reviewer to find.

A soak test is one sample of a long run. It shows that the server did not leak measurably in this
run, at this rate, with this configuration, not that it never leaks. The configuration decides what
it exercises: a soak that writes no files cannot find a file handle leak in the writer. MiniDAQ's
soak writes nothing (`output` is `none`) so the disk does not decide the rate; the writer's long
run is the throughput measurement of Chapter 12. State the configuration with the result.
Figure [](#fig-ch19-soak) shows the samples behind the table.

```{.figure #fig-ch19-soak src="book/figures/plots/ch19/soak.py" caption="The 30-minute soak. Resident memory is flat after the warm-up, and its fitted trend is far below the limit; the latency outliers come from the machine, not the server." alt="Two stacked time series over 30 minutes. Top: resident memory rises to about 30.3 MiB in the first seconds and stays flat; a dashed fitted line after the 10-minute warm-up has a trend of minus 0.006 MiB per hour. Bottom: p99 latency per 10 s on a log scale, mostly near 1.3 ms with a few spikes up to 16 ms." width="90%" inputs="measurements/ch19/soak"}
```

## Hardware in the loop

A **hardware-in-the-loop** bench replaces `minidaq_send` by a readout board, or a board's
development kit, on a dedicated network interface of the acquisition PC, with a pulser or a
radioactive source for known input (assumption: confirm with team which bench your scanner uses).
The tests of `test_readout_system.py` are written against what the sender reports. On a bench, the
board's own counters (packets sent, sequence numbers) take its place, and the same identities must
hold.

What only a bench shows:

- the real link's loss and timing under load, with the real network interface, its interrupt
  coalescing and its receive rings (Part V tunes them);
- the firmware's behavior at start and stop, after a reset, and when the DAQ is slower than the
  board;
- timing: a pulser at a known rate gives a known count, and two channels fed by one pulser give
  a known time difference, which checks the whole chain of time stamps;
- electrical and environmental conditions that software cannot simulate.

A bench is slow to set up and shared, so HIL tests run per release and per change of the readout
path. Two practices make them affordable. Keep the system tests the same at both levels, so a bench
run is the CI run with another sender. And record what the bench sends: a capture (Exercise 19.5)
becomes a replay test that runs on every commit. Figure [](#fig-ch19-hil) puts the bench and its
capture together.

```{.figure #fig-ch19-hil src="book/figures/tikz/ch19/hil.tex" caption="A hardware-in-the-loop bench, and how a capture from it becomes a replay test that runs on every commit." alt="A dashed frame labelled the bench holds a pulser or source feeding a readout board, which sends UDP through a dedicated network interface to the acquisition PC running minidaq_server. From the interface, a capture leads to a replay test that runs in CI on every commit." width="85%"}
```

## Test protocols and reports

### The system test plan

IEC 62304 asks for software integration testing (clause 5.6, class B and C) and software system
testing (clause 5.7, every class since Amendment 1). Both need tests that cover the requirements,
documented procedures and pass criteria, and records; anomalies go into problem resolution.
MiniDAQ's development plan (version 6) adds the system tests to every change's `ctest`, and two
checks to each release: the system test report and the soak.

The **system test plan** (`docs/regulatory/verification/stp.md`, a controlled document listed in
the design file under clause 7.3.6) says what is tested above the unit level, in nine short
sections:

1. what is under test (`minidaq_server` and `minidaq_ctl` from one commit and preset) and what is
   a test tool (`minidaq_send`, the harness, the statistics, the soak and report tools), and how
   the tools are verified;
2. the test levels, with the rule that a defect is tested at the lowest level that can show it;
3. the environment: the reference machine, loopback, free ports, isolation, deadlines;
4. the test cases, by file and class, with what each verifies and its pass criterion;
5. the golden data, how it may change, and the statistical method with its significance level;
6. what a hardware-in-the-loop bench adds;
7. entry and exit criteria: what must hold before system testing starts and before a release;
8. the records: the test report and the soak, per release;
9. its own change history.

The test cases are code. The plan points to them and states the pass criteria in words a reviewer
can check against the code. Each test method names its requirements in a `# REQ:` comment, which
`tools/trace_matrix.py` collects, so the trace matrix lists system tests next to unit tests.

### A test report made by the run

A report assembled by hand from CI logs is not evidence: nobody can tell which run it describes.
MiniDAQ's report is written by the run it reports. `tools/test_report.py BUILD OUT.md` runs every
system test module with a recording test result and writes:

- the identification: version, commit (and whether the working tree had uncommitted changes,
  which makes the report invalid as evidence), build type, compiler, sanitizers, machine, date
  and tester;
- one row per test case with its requirements (read from its `# REQ:` comment), its result and
  its duration;
- the deviations, with the failure message of each failed case;
- the conclusion and a table for the signatures of tester and reviewer.

It exits with `1` if a case failed, so a release cannot cite a failing report. The report of this
chapter's release build is `measurements/ch19/system-test-report.md`. 34 test cases ran in 22
seconds on commit `8d115d8`, the `release` preset with GCC, on the book's 4-vCPU machine: 15 of
`test_control_system.py`, 5 of `test_acquisition_system.py`, 4 of `test_readout_system.py` and 10
of `test_stats.py`. All 34 passed and the working tree was clean, so the deviations say "None".
Its rows look like this:

```text
| Test case                                                    | Requirements | Result | Time, s |
| Startup.test_an_invalid_configuration_at_start_up_is_refused | SRS-CTL-044  | pass   | 0.0     |
| GoldenExact.test_a_seeded_run_writes_the_golden_records      | SRS-SYS-004  | pass   | 1.5     |
| GoldenStatistical.test_the_comparison_finds_a_narrower_...   | (test tool)  | pass   | 1.5     |
```

The ten cases of `test_stats.py`, and the energy window's negative control, carry "(test tool)"
instead of a requirement: they verify the statistics, not MiniDAQ.

The signatures are left empty for a person. In a quality system the review of a test report is a
record of its own: someone other than the author reads the deviations, checks the commit, and
signs. The tool makes the report, not the review.

::: box-regulated
What the regulated setting adds to this chapter's examples:

- Integration and system testing are activities of the development plan, with their own plan
  (procedures and pass criteria), and their results are records kept with the release.
- Every requirement of the SRS is verified by a test, a measurement or an inspection; a system
  requirement (`SRS-SYS-*`) is verified at the system level, and the trace matrix shows where.
- A test that failed and was fixed, or that fails and is accepted, goes into problem resolution
  with its evaluation; the release states the open ones (MiniDAQ's known anomalies).
- Golden data and its updates are controlled: who may change it, and the review of the diff.
- Test tools that decide whether a release passes (the harness, the statistics, the soak, the
  report generator) are verified for that use (Chapter 20).
- System testing of the scanner goes on beyond the software: the software system test is one
  input to the verification of the device and to its validation in the use environment
  (ISO 13485 clause 7.3.7), which MiniDAQ alone cannot do.
- Regression: after a change, the development plan says which tests are repeated. With automated
  system tests in every change, the answer can be "all of them", which is the simplest argument to
  make.
:::

::: box-askteam
1. Which test levels does your scanner's development plan define, and where is the boundary
   between integration and system testing drawn?
2. Is there a hardware-in-the-loop bench for the DAQ, what is on it (board, pulser, source), and
   how is time on it scheduled?
3. How are golden data and reference acquisitions kept, and who may change them?
4. Which statistical methods and significance levels does the team use for comparing
   acquisitions, and are they written down?
5. How long do the soak tests run, on which machine, and with which configuration? Does the
   system requirement state a duration?
6. What does a test report look like, who signs it, and where is it kept?
7. Are field captures (recorded detector data) available for replay, and under what data
   protection rules?
:::

## Exercises {.unnumbered}

**Exercise 19.1 (E): Account for every packet.** *Goal:* write the accounting identities of a
damaged readout stream: what `minidaq_send` reports it did, against what the server's link counters
say happened. *Time:* 45 minutes. The starter, the acceptance tests and the hints are in
`exercises/ch19/e1_link_accounting/`.

**Exercise 19.2 (M): What the golden comparison can see.** *Goal:* compute the smallest change of a
rate that MiniDAQ's comparison with golden data finds with 90% power, check it by simulation, and
report it for the golden run. *Time:* 90 minutes. The starter, the acceptance tests and the hints
are in `exercises/ch19/e2_golden_power/`.

**Exercise 19.3 (M): Reading a soak test.** *Goal:* turn the samples of a soak run into a verdict:
memory growth and latency drift after the warm-up, judged against noise; counters that go down;
stalls; losses; faults; and runs too short to judge. *Time:* 90 minutes. The starter, the acceptance
tests and the hints are in `exercises/ch19/e3_soak_analysis/`.

**Exercise 19.4 (M, extra): The test that finds an integration defect.** *Goal:* write tests of a
batcher and a pairer put together that each of five seeded mistakes fails; four are in how the units
work across batch boundaries. *Time:* 2 hours. The starter, the acceptance tests and the hints are
in `exercises/ch19/e4_batching_test/`.

**Exercise 19.5 (H, extra): Record a readout link and replay it.** *Goal:* write a tool that records
the datagrams a board sends and replays them with the recorded timing, and show with it that two
replays of a damaged stream into `minidaq_server` give identical runs. *Time:* 3 hours. The starter,
the acceptance tests and the hints are in `exercises/ch19/e5_udp_replay/`.

## MiniDAQ milestone: system tests, golden data, a soak and a signed report {.unnumbered}

::: box-milestone
**Goal.** MiniDAQ's shipped programs are tested as an operator runs them: the client against the
server with TLS impostors, acquisitions against golden data exactly and statistically, the
readout link with a damaged stream, and a 30-minute soak; a system test plan and a test report
generated by the run make the evidence; the integration defect the tests found is fixed and
recorded. **Start:** tag `ch18`. **End:** tag `ch19`.
:::

1. Add the harness `minidaq/tests/system/systest.py` and the statistics `stats.py` with their
   tests; register the system tests in CTest with the label `system` and the time factor for the
   sanitizer presets.
2. Add the control, acquisition and readout system tests, tagged with SRS version 8's new
   requirements (SRS-CTL-040 to 044, SRS-SYS-001 to 005).
3. Record the golden run of seed 1. When the exact comparison fails, find the cause, fix it with
   a requirement (SRS-SRT-013), a property and a problem report (MDQ-PR-017), and record the
   golden run again with a reviewed diff.
4. Add `tools/soak.py`, run it for 30 minutes at 1,000,000 singles/s, and record the result in
   `measurements/ch19/soak/`.
5. Write the system test plan, add `tools/test_report.py`, and record the report of the release
   build in `measurements/ch19/`.
6. Rerun the coverage report with the system tests, record it, and close MDQ-PR-015 with the
   coverage of `ctl` and `server`.
7. Write the change request for the corrections (CR-0005), with its impact analysis.
8. Update the development plan to version 6 (system tests in every change; the report and the
   soak in each release), `tools/release_checks.sh`, and the design file.
9. Add Exercises 19.1 to 19.5.

**Definition of done.** `ci/run_all.sh` is green on all six presets, with the system tests, and
static analysis reports nothing; the system test report of the release build has no failure and
names the clean commit; the soak passes; MDQ-PR-015, MDQ-PR-017, MDQ-PR-018 and MDQ-PR-019 are
closed with their evidence; every starter of the chapter fails. Tag `ch19`.

## Summary {.unnumbered}

- Test each defect at the lowest level that can show it, and add a lower-level test when a higher
  one finds a defect.
- System tests run the shipped programs through their real interfaces: free ports, isolation,
  deadlines instead of sleeps, a time factor for the sanitizers, failure for a missing program.
- A safety-relevant check needs a negative control: the TLS impostor must receive nothing.
- Golden data is compared exactly where output must be reproducible. The exact test found a defect
  between two correct units that no unit test could see.
- Random output is compared statistically, with a stated significance level, a negative control
  and a known power.
- Make a test assert that its input contains the cases it checks. A replay is a test only if the
  DAQ's decisions depend on order, not on time.
- A soak judges trends against noise with a fitted slope and its standard error.
- The test report is generated by the run it reports, and a person signs its review.

## Further reading {.unnumbered}

- IEC 62304:2006+A1:2015, *Medical device software: Software life cycle processes*, clauses 5.6
  (software integration and integration testing) and 5.7 (software system testing).
- FDA, *General Principles of Software Validation; Final Guidance for Industry and FDA Staff*,
  2002. Section 5.2.5 on testing by the developer, from unit to system level.
- Glenford J. Myers, Corey Sandler and Tom Badgett, *The Art of Software Testing*, 3rd edition,
  Wiley, 2011. Test levels, and system testing as a search for the ways a program fails its
  objectives.
- Steve Freeman and Nat Pryce, *Growing Object-Oriented Software, Guided by Tests*,
  Addison-Wesley, 2009. End-to-end tests that start the real system, and how to keep them fast
  and reliable.
- William G. Cochran, "Some Methods for Strengthening the Common χ² Tests", *Biometrics* 10(4),
  1954. Where the rule of at least five expected counts per cell comes from, and when it can be
  relaxed.
