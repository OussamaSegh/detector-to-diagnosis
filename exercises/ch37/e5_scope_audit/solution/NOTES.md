# Exercise 37.5: notes

The starter fails four of the six tests: it compares base names, so a file of the same name in
another directory is in scope, and it never looks inside the tests.

Design choices:

- The request's scope is the specification of the change's extent. A change that goes beyond it
  is not wrong for that reason, but each step beyond is a decision the request did not make, and
  the reviewer makes it.
- A limit is compared by value with its unit: `1_ps` to `1_ns` is a factor of a thousand, which a
  diff shows as one letter.
- Only test files are judged for limits and assertions: in product code a number that grows can
  be the fix. The scope check covers product code.

A review of the recorded change (`REVIEW.md`), for comparison:

- The summary describes the race fix accurately. It describes the tolerance as "stabilized" and
  the sorter's change as "tidied": both words say the change is harmless without saying what it
  is. The tolerance went from 1 ps to 1 ns, so the property no longer checks the order it was
  written for (SRS-SRT-001's "report the earlier single first"); the include reorder in the
  sorter is a change to a class B item's file outside the request, harmless in effect and still
  a change that needs a test or a reason under the commit policy.
- With the race fixed, the property passes at 1 ps in 1,000 repetitions (the corrected change):
  the widening was never needed. The assistant was asked to make the test pass and made it pass
  twice, once by fixing the cause and once by loosening the check.
- The reviewer's question: "what does each hunk do, and which line of the request asks for it?"
  Two of the three hunks have no line.
