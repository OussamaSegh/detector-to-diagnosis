# Unit and component testing in C++ {#ch18}

::: box-why
The quality reviewer asks at the 0.4 design review: "Show me the test that would fail if someone changed
`<=` to `<` in the sorter's window." `TheWindowIsInclusive` exists. Change the delay limit from `>`
to `>=`, though, and all twelve sorter tests pass. IEC 62304 asks for unit verification of class B
and C software. This chapter asks what your team lead asks next: how good is the test suite?
Coverage says which code it runs. Mutation testing says whether it notices a mistake, and
properties find the cases nobody thought of.
:::

**Before you start.** Chapter 1 (GoogleTest and the presets), Chapter 6 (ports and adapters),
Chapter 10 (the coincidence sorter), Chapter 14 (unit verification in IEC 62304 and the trace
matrix). Reading: about 3 hours. Exercises: 7 to 9 hours. Milestone: 4 hours. If time is short, do
Exercises 18.1 to 18.3 and leave the extras.

## What a unit test is for

A unit test runs a piece of your code on an input you chose and checks the result against the
specification. Its value is the failure it would report, so ask: "what mistake would make it fail?"
and "will the message say what broke?"

A unit test is also evidence. IEC 62304 clause 5.5 asks, for class B and C software, for a unit
verification process, acceptance criteria, and verification against them (clauses 5.5.2, 5.5.3 and
5.5.5; 5.5.4 adds criteria for class C). MiniDAQ's plan (`docs/regulatory/sdp.md`, section 6) sets them:
tests pass under every preset, static analysis reports nothing, the header documents the interface,
every implemented requirement is traced.

### Anatomy of a good test

MiniDAQ's 273 unit tests follow a few rules:

- **One behavior per test.** `TheWindowIsInclusive` checks one sentence of the specification; a test
  that checks ten things fails for any of ten reasons.
- **A name that states the behavior.** `CoincidenceSorter.ChunkingDoesNotChangeTheResult` is read
  in a CI log by someone who has never seen the code.
- **Arrange, act, assert.** Build the input, call the code once, check the result; a long arrange
  part becomes a helper (`at()`, `plain()`, `run()`).
- **Through the public interface.** A test of a private detail breaks when the detail changes and
  teaches people to "fix the test".
- **Repeatable.** No unseeded randomness, no dependence on test order and no wall-clock waits.
  Since the waits corrective action (CAPA-0001, Chapter 16), every wait waits for a condition with
  a long deadline (`eventually()`). The test `tests.waits` checks that every `sleep_for` in a test
  says why.
- **Fast.** All of MiniDAQ's unit tests run in about a minute in the `debug` build, less with
  `ctest -j4`, so they run on every build.

The assertion matters as much as the call. On failure, `EXPECT_EQ(round_trip(t), t)` prints every
value that came back wrong; a loop with `EXPECT_TRUE(ok)` prints "false". Matchers (`ElementsAre`,
`Field`, `HasSubstr`, from GoogleMock) and a streamed message (`<< "every word read is counted"`)
explain the failure.

### Table-driven tests

Many behaviors are one rule applied to many inputs: every malformed header field must be rejected
with its own error. A loop inside one test hides which input failed; GoogleTest's
value-parameterized tests give each row of a table its own test and name:

```{.cpp include="minidaq/tests/unit/test_readout_packet.cpp" snippet="table"}
```

A failure is reported as `ReadoutPacketHeaders/MalformedHeader.IsRejected/flags_0x80`. The table
also makes gaps visible: the older test `RejectsEveryMalformedField` checked one undefined flag bit,
and the table checks all seven. Chapter 17's `EveryFieldOfEveryTypeIsAnswered` is a table of another
shape: 2,904 requests from eleven commands, six fields, eleven values and four kinds of client.

::: box-mistakes
**Tests that do not test.**

- **A test without an assertion that can fail.** It covers code and checks nothing. Run a new test
  once against a deliberately broken implementation before you trust it.
- **A test that violates the code's precondition.** The unwrapper assumes less than half a wrap
  between words; stepping by two thirds of a wrap fails on correct code (Exercise 18.1).
:::

## Designing for testability

### Seams and dependency injection

Michael Feathers calls a *seam* a place where you can change what a program does without editing it
there. MiniDAQ's seams are the ports of Chapter 6. The service receives factories for a
`DetectorPort` and a `CoincidenceSinkPort` in its `ServiceOptions`. The application passes real
adapters (`with_default_adapters()`), and a test passes fakes, so it runs without a detector, a
network or a disk.

The same idea works below the service. The list-mode sink calls `write(2)` and `fsync(2)` through a
`FileOps` interface, so `test_listmode_sink.cpp` can fill the disk on the third block. The sequence
tracker takes the time as a parameter (`offer(p, now_ns, ...)`), so a gap can age by exactly a
millisecond. A clock, a random generator, a file system and a device make code hard to test: pass
each one in. Figure [](#fig-ch18-seams) shows the four seams.

```{.figure #fig-ch18-seams src="book/figures/tikz/ch18/seams.tex" caption="Seams. Each hard dependency reaches the code through a parameter or a port, so the application passes the real one and a test passes a double." alt="A central box, code under test, with four inputs on its left edge: DetectorPort, FileOps, now_ns and seed. Each input receives two arrows, one from an application adapter (UDP receiver, write fsync rename, steady clock, random device) and one from a test double (fake detector, disk full on block 3, a gap that ages exactly 1 ms, a fixed seed)." width="85%"}
```

Code that talks to an FPGA is tested the same way. The logic above the register interface (Chapter
22) is tested against a fake of the documented device, and fewer tests run on the real board
(Chapter 19). The same contract tests run against both, so the fake cannot drift from the hardware
unnoticed.

### Test doubles: fakes, stubs, mocks and decorators

Gerard Meszaros named the kinds of stand-in a test can use:

- A **stub** returns canned answers: a detector whose `fault()` always says "link down".
- A **fake** is a working, simplified implementation: `ScriptedDetector` in the service tests
  generates synthetic words and can be told to fail; `FakeOps` keeps files in memory.
- A **mock** records the calls it receives and checks them against expectations set beforehand.
- A **spy** records the calls for the test to inspect afterwards.

Exercise 18.4 adds a **decorator**: it wraps a real port and injects only the failure (a fault after
N words, a dropped word every n-th word, a stall).

Most of MiniDAQ's tests use fakes, because most of what matters is state: counters, the run's state,
the integrity verdict. A mock earns its place when the interaction itself is required. At the end of
a clean run the service must call the sink's `close()` exactly once, after the last `write()`.
That call makes the data durable and stores the run record. No counter shows that order, so a mock
checks it. The first excerpt declares the mock sink:

```{.cpp include="minidaq/tests/unit/test_service_interactions.cpp" snippet="mock"}
```

The second sets the order the test expects:

```{.cpp include="minidaq/tests/unit/test_service_interactions.cpp" snippet="sequence"}
```

`InSequence` orders the two expectations; after `close()` a later `write()` fails the test.
`NiceMock` lets uninteresting calls, such as `describe()`, pass silently. No requirement stated the
order, so the SRS gained one (SRS-CTL-035). Its third test checks that after a fault the sink is
never closed, and its files keep their `.part` names (Chapter 12).

::: box-mistakes
**Doubles that lie.**

- **Mocking everything.** Five mocks and twenty expectations check that the code makes the calls it
  makes.
- **Over-specified expectations.** `Times(3)` for a call whose count does not matter breaks when the
  batching changes; say `AnyNumber()`.
- **Mocking types you do not own.** A mock of a library encodes your guess of its behavior. Wrap the
  library in your own adapter and test that against the real library.
:::

## Property-based tests

An example-based test checks one input whose answer you worked out. A property-based test states
something that must hold for every input of a kind, generates many inputs, and checks each. The idea
comes from QuickCheck, by Koen Claessen and John Hughes (2000); its value is in the inputs nobody
chose: two singles with the same time, a sequence number one below the wrap.

Generated inputs are large and ugly, so a harness also *shrinks* a failing input to a small one that
still fails. "80 singles, window 4,317 ps, cuts at 12, 40 and 77" is a debugging session. "Window
3,317 ps, singles at 0, 1 and 3,318 ps" is a diagnosis. Figure [](#fig-ch18-shrink) shows the idea.

```{.figure #fig-ch18-shrink src="book/figures/tikz/ch18/shrink.tex" caption="Shrinking. The harness edits the recorded choices, replays the generator, and keeps every edit after which the property still fails." alt="Three rows of small bars standing for the recorded random choices: a long row for the generated failing input of 80 singles, a shorter row after blocks of choices were deleted, and a short row of low bars after each choice was lowered, giving a window of 3,317 ps and singles at 0, 1 and 3,318 ps." width="80%"}
```

### MiniDAQ's harness

MiniDAQ uses its own harness, about 250 lines in `minidaq/tests/support/property.hpp`, rather than
RapidCheck. A design record (ADR 0015) says why: no new SOUP in the evidence chain, and a harness
small enough to review. Generators draw numbers from a `Source`, which records every choice:

```{.cpp include="minidaq/tests/support/property.hpp" snippet="source"}
```

The recorded choice is the offset from the lower bound, so a smaller choice means a value closer to
it. Shrinking therefore needs no knowledge of the generator. The harness deletes blocks of choices,
lowers each by bisection, replays, and keeps every edit after which the property still fails. This
is Hypothesis's approach; RapidCheck shrinks values with a shrinker per type. The check that runs
and shrinks the cases is short:

```{.cpp include="minidaq/tests/support/property.hpp" snippet="check"}
```

Three rules make the property tests evidence rather than a lottery:

- The seed is fixed per test (a hash of its name), so every run of a commit checks the same inputs.
- `MINIDAQ_PROP_SEED` and `MINIDAQ_PROP_CASES` widen the search: the release checks run every
  property with 100 times the cases.
- A failure prints the seed and the shrunk input, and `MINIDAQ_PROP_REPLAY` replays it on a desk.

### Choosing properties

The hard part is the property. Four kinds cover most of MiniDAQ's code:

1. **Invariants**: something every output satisfies. Every prompt's time difference is in
   `[0, window]`; the sorter's counters account for every single; the tracker delivers in
   increasing sequence order.
2. **Round trips**: an encoder and a decoder undo each other. `PackAndUnpackAreInverse` checks
   that for every crystal, energy code and time code; `TheUnwrapperRestoresEveryTime` checks that
   unwrapping the codes of a stream gives back its times.
3. **A reference model**: a second, simpler implementation of the specification, which may be slow
   because it sees the whole input at once. `TheSorterFindsWhatTheReferenceFinds` compares the
   streaming sorter with a seventy-line reference written from the comments of
   `coincidence_sorter.hpp`.
4. **Metamorphic relations**: two runs whose results must relate in a known way. Cutting the input
   into batches must not change the coincidences (the test `BatchSizesDoNotMatter`), which is SRS-SRT-008
   stated as a property.

The reference model must not share code with what it checks, or one bug is in both. MiniDAQ's
shares only the geometry test `good()`, which has its own tests. The model must also be simpler:
the reference filters the whole stream and cuts it into windows with two loops.

```{.cpp include="minidaq/tests/unit/test_properties.cpp" snippet="sorter_model"}
```

### Generators reach only what they produce

A property finds a defect only if the generator produces an input that shows it. A time drawn
uniformly from a microsecond almost never lands exactly one window after another single, and a
uniform float energy is essentially never exactly 585.0 keV. So MiniDAQ's sorter generator draws
each time step from four kinds (half a window, two windows, across the delayed window, backwards)
and most energies from inside the gate. In Exercise 18.2, with uniform steps and energies, four of
eight seeded mistakes survive every property; with boundaries and crowded windows, none survives
(`measurements/ch18/uniform-generator.md`).

The tracker's generator encodes the precondition: the tracker restores order only for packets
displaced by less than its reorder window, so the generator keeps displacements and duplicates below
it. Behavior outside those limits needs its own properties.

### What the properties found

All ten properties pass, most at 200 cases on every run and at 20,000 in a longer search: no defect,
as is typical for code with careful example tests. They are a net for the next change.

They also make claims cheap to check. Can a lossy link make the tracker drop a packet that did
arrive, because its gap was declared lost when the window filled? Five lines added to the tracker
property answer it for every link the generator makes: it holds at 200,000 cases.

The harness tests itself: `TheHarnessShrinksACounterexample` checks that "no list sums to more than
1000" fails and shrinks to a list whose sum is exactly 1001, a *local* minimum where every remaining
part matters.

::: box-mistakes
**Properties that prove little.**

- **A property that the empty answer satisfies.** "Every prompt is inside the window" holds for a
  sorter that finds nothing; pair invariants with a reference or a count.
- **Properties instead of examples.** Keep the hand-made example for each rule: it documents the
  rule, and its failure message is the clearest.
:::

## Coverage

### Statement, branch and MC/DC

Coverage measures which parts of the code the tests executed, and the measures differ in what counts
as a part:

```cpp
if (!(e >= cfg_.energy_low_kev && e <= cfg_.energy_high_kev)) {
```

- **Statement (line) coverage**: the line ran. One single in the gate is enough.
- **Branch (decision) coverage**: the decision went both ways, possible without the gate's upper
  bound ever being checked.
- **Condition coverage**: each condition (`e >= low`, `e <= high`) was both true and false.
- **MC/DC (modified condition/decision coverage)**: each condition was shown to affect the decision
  on its own. For `a && b` that takes (true, true), (false, true) and (true, false). It is required
  for the most critical software in aviation (DO-178C, level A) and highly recommended for ISO
  26262-6, ASIL D.

Clang measures all of these: `-fprofile-instr-generate -fcoverage-mapping`, and from Clang 18
`-fcoverage-mcdc` for MC/DC (at most six conditions per decision; Clang 19 raises the limit).
`tools/coverage.py` runs the unit tests with the `coverage` preset, merges every process's profile,
and reports each software item of `docs/architecture/software-items.json`. At tag `ch18` (the
simulator was then a class B item; since release 2.0 it is a library the product does not link,
CR-0029):

```text
item       class lines              branches           MC/DC conditions   functions
-----------------------------------------------------------------------------------
core       B      94.7%   252/266    71.2%    57/80    100.0%     5/5      98.7%    74/75
format     B      96.8%   584/603    87.3%   234/268    60.5%    23/38     94.4%    68/72
pipeline   B      98.3%   580/590    91.3%   157/172   100.0%    22/22     97.2%    70/72
metrics    B      98.9%   179/181    90.7%    49/54     50.0%     2/4     100.0%    18/18
rt         B      86.7%   176/203    74.6%    94/126    46.7%    14/30     93.8%    15/16
processing B      88.7%   283/319    78.1%   114/146    26.3%     5/19    100.0%    32/32
sorter     B     100.0%   220/220    91.9%   147/160    94.9%    37/39    100.0%    20/20
merger     B     100.0%   124/124    92.9%    52/56     68.8%    11/16    100.0%    13/13
sim        B      94.8%   605/638    87.0%   247/284    67.9%    36/53     92.6%    63/68
config     B      99.4%   313/315    74.5%   152/204    91.7%    11/12    100.0%    22/22
service    B      95.7%   471/492    86.2%   200/232    56.1%    23/41    100.0%    49/49
protocol   B      94.2%   437/464    83.6%   204/244    58.2%    32/55     96.3%    26/27
access     B      81.1%   330/407    67.8%   145/214    17.9%     7/39     97.2%    35/36
readout    B      93.3%   196/210    71.7%    43/60      0.0%     0/5      92.3%    24/26
output     B      83.5%   380/455    67.5%   139/206    40.6%    13/32    100.0%    37/37
audit      B      87.9%    29/33     50.0%     7/14     25.0%     1/4     100.0%     8/8
server     B     not run by any test
ctl        B       2.5%     6/237     0.0%     0/126     0.0%     0/14      9.1%     1/11
tools      -      52.6%   421/801    39.5%   177/448    10.7%     8/75     71.0%    22/31
-----------------------------------------------------------------------------------
all               85.2%  5586/6558   71.7%  2218/3094   49.7%   250/503    94.3%   597/633
```

Test code, exercises, fuzz targets and benchmarks are excluded. Figure [](#fig-ch18-coverage) draws
the same table; the spread between one item's three marks says more than any of them.

```{.figure #fig-ch18-coverage src="book/figures/plots/ch18/coverage.py" caption="Coverage per software item from the same run. MC/DC is lower than branch coverage, which is lower than line coverage, almost everywhere; the client is covered by the system tests of Chapter 19, not by unit tests." alt="Dot plot with one row per software item and three markers per row for line, branch and MC/DC condition coverage. Lines are between 80 and 100 percent for all items except the client, near zero; branches mostly 65 to 93 percent; MC/DC spreads from 0 to 100 percent." width="80%" inputs="measurements/ch18/coverage"}
```

### Reading the uncovered branches

`tools/coverage.py build/coverage OUT --uncovered FILE` lists each line of a file with a branch the
tests took only one way. For the coincidence sorter at tag `ch18`:

```text
$ tools/coverage.py build/coverage OUT --uncovered minidaq/src/processing/coincidence_sorter.cpp
  153: if (first_ > 4096 && first_ * 2 > buf_.size()) {
       column 24: branch never false
       column 24: condition never shown to decide alone (MC/DC)
  174: while (e < buf_.size() && buf_[e].time - t <= cfg_.delay + cfg_.window) {
       column 31: branch never false
       column 31: condition never shown to decide alone (MC/DC)
```

Two of the file's 138 branches were taken only one way, and each needs a different answer.

Line 153 decides when the buffer of singles is compacted. Its second condition (more than half of
the buffer is spent) was true whenever the first was, because a window closes long before 4,096
singles pile up. Compaction never changes a result a test could check. The review records this
once, for the branch and the line's six surviving mutants.

Line 174's second condition can never be false: a window closes only when a single later than its
horizon (`delay + window`) arrives, and that single is not yet in the buffer. MiniDAQ keeps it as a
guard, with the reason in the review, because the horizon is computed a hundred lines away. Leaving
it unexplained is the only wrong choice.

The report also found something to delete: no code called `CoincidenceSorter::config()`. Removing it
took the sorter's line coverage from 99.5% to 100% and function coverage from 95.2% to 100%. The
header's 11 untaken branches are in the defaulted `operator==` of `SorterStats`, only ever compared
equal; the review accepts it.

Two other rows stand out. `server`, the `main()` of `minidaq_server`, has no numbers, since no test
starts the program (an early `tools/coverage.py` left such items out, hiding the largest gap).
`ctl`, the operator's client, has 6 of 237 lines covered. Its parts are tested, but not how they join, such
as checking the server's certificate before sending the token. The client controls a hazard, so
both class B gaps are recorded as one problem report (MDQ-PR-015), which Chapter 19's system tests
close.

Coverage of concurrent items moves from run to run (`pipeline` went from 98.0% to 98.3%), because
the scheduler decides which branches run; compare them by their uncovered lines.

### What coverage proves, and what it does not

Coverage measures what the tests did not do. An uncovered branch is a fact: no test checked it. A
covered branch proves nothing, since a test without an assertion covers as much as one with. And
100% line coverage does not say that a window's edge, a counter's wrap or two threads at once were
among the inputs.

IEC 62304 asks for no coverage number. The FDA's *General Principles of Software Validation* (2002)
lists structural coverage measures as part of the developer's testing, with rigor that follows the
risk (section 5.2.5). The measures are statement, decision, condition, multi-condition, loop, path
and data flow coverage. For a class B item a reviewer usually wants a coverage report from the released commit, a
stated target, and a review of each uncovered branch.

MiniDAQ's development plan (version 5) states a ratchet. No class B item may lose coverage from one
release to the next. Every uncovered branch in a changed class B file is reviewed before the
release (ask your team the coverage targets of your scanner's own development plan).

### Mutation testing

Mutation testing asks whether the tests would notice if the code were wrong. A tool makes one small
change (a *mutant*: `<` for `<=`, `&&` for `||`, `+` for `-`, a condition negated), rebuilds, and
runs the tests. If a test fails, the mutant is *killed*; if all pass, it *survived*, and is either
*equivalent* to the original or a mistake the tests would let through. The idea is from Richard
DeMillo, Richard Lipton and Frederick Sayward (1978).

`tools/mutation_test.py` mutates one file. It finds binary operators by the spaces clang-format puts
around them (which keeps template brackets and `<<` out), skips comments and string literals, and
applies four kinds of change:

```{.python include="tools/mutation_test.py" snippet="operators"}
```

On the coincidence sorter it made 171 mutants; 7 do not compile and are not counted. The results:

- With only the sorter's twelve example-based tests (`CoincidenceSorter.*`): 135 killed, 1 timeout
  (which counts as killed: the tests noticed), 28 survived. The *mutation score* is 82.9%.
- With the property tests added: 139 killed, 4 timeouts, 21 survived (87.2%).

Each mutant is a rebuild and a test run: 13 and 21 minutes on the book's machine
(`measurements/ch18/`).

Eleven survivors were gaps, mistakes the tests would have let through:

- **Limits that nobody tested exactly.** Five mutants turn a configuration limit from inclusive to
  exclusive. The limits are a window of exactly 1 µs, a delay of exactly 1 ms, a lower energy of 0,
  an energy window of one value and a sector difference of exactly 12. The limits requirement
  (SRS-SRT-007) listed every limit but the delay's, so the code enforced a rule no requirement
  stated. The SRS now states it.
- **A geometry checked from one side.** `sa > sb ? sa - sb : sb - sa` with the first `-` turned into
  `+` survives because every sector-cut test had the lower sector first. The field-of-view cross
  product with `-` as `+` survives because every test LOR had one crystal on an axis. Swapping the
  singles and rotating the LOR kill both.
- **The delayed window's multiples.** The delayed window must use the prompt window's multiples
  policy (SRS-SRT-006), but only two of four policies were tested there.
  `DelayedMultiplesFollowThePolicy` kills the four survivors.

The limit tests check each value exactly at its edge:

```{.cpp include="minidaq/tests/unit/test_coincidence_sorter.cpp" snippet="limits"}
```

Ten survivors are equivalent, or as good as equivalent, and stay with a reason recorded next to the
report:

- `sa > sb` written as `sa >= sb`: when the sectors are equal both branches give 0.
- Six mutants of the condition that compacts the buffer
  (`first_ > 4096 && first_ * 2 > buf_.size()`) and two of the index adjustment in `compact()`.
  They change when the buffer is compacted, never which coincidences the sorter finds. Only time
  and memory show them, and the benchmarks check those.
- `cross * cross > fov_r2_ * len2` written with `>=`: only a line exactly on the field-of-view
  boundary, in double arithmetic, tells them apart.

With the three new tests: 150 killed, 4 timeouts, and the ten equivalent survivors (93.9%). The
evidence a reviewer wants is the list of what survives and why. Figure [](#fig-ch18-mutation) shows
the three runs.

```{.figure #fig-ch18-mutation src="book/figures/plots/ch18/mutation.py" caption="Mutation testing of the coincidence sorter, three runs: the example tests, with the properties, and with three tests written for the survivors." alt="Three horizontal stacked bars of 164 mutants each, split into killed, timeout and survived. The survivors fall from 28 with the example tests to 21 with the properties and to 10 with three new tests, for scores of 82.9, 87.2 and 93.9 percent." width="80%" inputs="measurements/ch18"}
```

Mutation testing is slow, a tool for a file under review rather than a gate; an LLVM-based tool
(Mull, for example) mutates compiled code without a rebuild per mutant.

::: box-mistakes
**Coverage targets that backfire.**

- **A target on the whole code base.** "85% line coverage" is met by testing the easy code twice and
  the hard code never. Set targets per item, by class.
- **Excluding code to meet the target.** An exclusion marker is a decision that needs a reason a
  reviewer accepts.
:::

## Test documentation

### Tests that are evidence

A test result becomes verification evidence when three questions have answers: which requirement
it verifies, what its acceptance criterion is, and which commit it ran on. The box gives the steps.

::: {.box-steps #steps-ch18 title="On the job: make a test count as evidence"}
1. **Name the requirement.** Put a `// REQ:` tag inside each test, and run `tools/trace_matrix.py`
   to collect it into the traceability matrix (Chapter 14). A property test carries the tags of
   the requirements it states.
2. **State the acceptance criterion.** Write it as the assertions in the test, against the unit
   acceptance criteria in the development plan.
3. **Run it on one commit.** Keep the release record: the CI run and the evidence files of
   `tools/release_checks.sh`, from one commit.
:::

For a class B item the development plan (version 5) adds the release commit's coverage report
(`tools/coverage.py`) and the review of uncovered branches. Mutation testing is the reviewer's tool
for code that implements a risk control, not required for every change.

### What a test case record needs

Some teams keep a written specification for each unit test. For an automated test the code is more
exact than prose; keep beside it what the code does not show: the `REQ` tag and, where needed, why
the test exists.

::: box-regulated
What the regulated setting adds to this chapter's examples:

- The unit verification process, acceptance criteria and coverage targets are in the software
  development plan, a controlled document.
- The released commit's test results, coverage report and uncovered-code review are kept in the
  design history file; a skipped or disabled test is listed with the reason.
- Test tools that produce evidence (framework, coverage tool, property harness, mutation tool) are
  listed with versions and their confidence assessed (Chapter 20).
- A test changed in the same commit as its code gets particular care: a weakened assertion hides a
  defect as well as a missing test.
- For class C units, IEC 62304 asks for additional acceptance criteria (boundary conditions, fault
  handling, initialization, timing and memory use, among others).
:::

::: box-askteam
1. What does your scanner's development plan state as unit acceptance criteria, and is there a
   coverage target per class?
2. Which coverage tool produces the evidence, and from which build and preset?
3. How are uncovered branches reviewed, and where is that review recorded?
4. Are property-based or mutation tests used anywhere in the team today, and is either tool
   assessed as a test tool?
5. Which hardware interfaces have fakes, and how are the fakes kept in step with the boards?
:::

## Exercises {.unnumbered}

**Exercise 18.1 (E): Fifteen tests for the timestamp rollover.** *Goal:* write at least fifteen unit
tests of the time unwrapper from its specification, so that each of seven plausible mistakes in it
fails at least one test. *Time:* 60 minutes. Files:
`exercises/ch18/e1_unwrap_tests/`.

**Exercise 18.2 (M): Properties of a coincidence sorter.** *Goal:* write property-based tests of a
fixed-window sorter with MiniDAQ's harness, strong enough that each of eight seeded mistakes breaks a
property. Among them: every prompt is inside the window, and each single is used at most once. *Time:* 2 hours. Files:
`exercises/ch18/e2_sorter_properties/`.

**Exercise 18.3 (M): Branch coverage of the sinogram.** *Goal:* write unit tests of the sinogram
histogrammer from its header that take at least 90% of the branches of `sinogram.cpp` both ways, and
account for every branch still open. *Time:* 90 minutes. Files: `exercises/ch18/e3_branch_coverage/`.

**Exercise 18.4 (M, extra): A detector that fails on purpose.** *Goal:* write a `DetectorPort`
decorator that injects a fault after N words, drops every n-th word and stalls. Use it to show
that the service ends the run in a fault and that a dropped word makes the run incomplete. *Time:*
90 minutes. Files:
`exercises/ch18/e4_fault_injection/`.

**Exercise 18.5 (H, extra): Kill the survivors.** *Goal:* run `tools/mutation_test.py` on the
sequence tracker (the template code of `readout_packet.hpp`) with MiniDAQ's tracker tests and yours.
Write a test for every survivor a test can kill, and argue for each one left that it is equivalent.
*Time:* 3 hours. Files:
`exercises/ch18/e5_kill_survivors/`.

## MiniDAQ milestone: a unit test suite with properties, coverage and requirement tags {.unnumbered}

::: box-milestone
**Goal.** MiniDAQ's unit tests include property-based tests of the decoder, the unwrapper, the
sorter, the tracker and the merger, and interaction tests of the service and its sink. A coverage
report per software item comes from the `coverage` preset, with a reviewed list of the sorter's
uncovered branches. A mutation testing tool gives its result for the sorter. The development plan
makes coverage and its review part of unit verification. **Start:** tag `ch17`. **End:** tag
`ch18`.
:::

1. Add `minidaq/tests/support/property.hpp` with its self-test, ADR 0015, and
   `test_properties.cpp` with properties tagged to the requirements they state.
2. Add `test_service_interactions.cpp` with GoogleMock, SRS-CTL-035, and the table-driven header
   test.
3. Switch the `coverage` preset to Clang source-based coverage with MC/DC; add `tools/coverage.py`
   and record the report in `measurements/ch18/`.
4. Add `tools/mutation_test.py`; run it on the sorter with and without the properties, add tests
   for the survivors that are not equivalent, and record the reasons for the equivalent ones and
   the tracker's baseline in `measurements/ch18/`.
5. Update the development plan to version 5 (the coverage ratchet and review for class B, the wider
   property search in the release checks) and `tools/release_checks.sh`.
6. Add Exercises 18.1 to 18.5, with the CMake support for exercises checked against seeded mutants.

**Definition of done.** `ci/run_all.sh` is green on all six presets, and static analysis reports
nothing. The property tests pass with `MINIDAQ_PROP_CASES=100`, and `tools/coverage.py` reports every
shipped item. Every surviving mutant of the sorter has a test or a reason, and every starter of the
chapter fails. Tag `ch18`.

## Summary {.unnumbered}

- Unit tests are evidence of unit verification (IEC 62304 clause 5.5); a good one checks one
  behavior through the public interface and fails with a message that says what broke.
- Seams let a test replace every hardware dependency. Fakes suit state, mocks suit required
  interactions, and a decorator injects faults into a real stream.
- Property-based tests check invariants, round trips, reference models and metamorphic relations,
  and shrink failures. Generators must produce the boundaries; the seed is fixed.
- Coverage shows what the tests did not run, not that anything was checked. Review the uncovered
  branches by item and class.
- Mutation testing shows which mistakes the tests would let through. A surviving mutant is either
  equivalent or a missing test.

## Further reading {.unnumbered}

- GoogleTest and GoogleMock documentation, *GoogleTest User's Guide* and *gMock for Dummies*,
  google.github.io/googletest. The reference for parameterized tests, matchers and sequences.
- Michael Feathers, *Working Effectively with Legacy Code*, Prentice Hall, 2004. Seams, and how to
  get untested code under test.
- Gerard Meszaros, *xUnit Test Patterns: Refactoring Test Code*, Addison-Wesley, 2007. The names of
  test doubles and of test smells.
- Martin Fowler, "Mocks Aren't Stubs", martinfowler.com, 2007. State versus interaction testing.
