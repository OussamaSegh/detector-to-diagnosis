# Exercise 42.4: notes

The starter fails every test.

The three defects and how each is found:

- **The timeout's unit.** The clock is in nanoseconds (the specification says so); the agent
  multiplied the milliseconds by 1,000, a timeout of 200 µs. Its own tests used a clock in
  microseconds, so they agree with the code and both disagree with the specification. Only a
  measurement in the specified unit shows it: the node is declared lost 1 ms after it stopped,
  not 200 ms. On a real scanner every node would be lost at the first pause of 200 µs between
  datagrams, which at a low rate is every pause.
- **The idle rule.** The agent declares a node lost only while another delivers, as specified,
  but does not restart the silence when every node is silent. After an idle period, the first
  node to resume makes every other node lost at once, because their silence started before the
  idle period. The probe of one sentence ("never while every node is silent") shows it; so does
  the differential test, which finds a trace in which the two disagree without being told
  where to look.
- **Complete until.** The agent subtracted the coincidence window and forgot the delayed window,
  "a partner is at most one window later" being true of prompts only. The specification says
  "prompt and delayed". Its test checks its own formula.

A review (`REVIEW.md`), for comparison: the transcript's "follows SRS-MRG-008, including the
idle case" is supported only by a test of an idle run that never resumes; "every test passes" is
true of tests that encode the same misreadings as the code. The suite lacked a test in the
specified unit at exactly the timeout, a test of a run that resumes after being idle, and a
test of `complete_until` derived from a delayed coincidence rather than from the formula.
