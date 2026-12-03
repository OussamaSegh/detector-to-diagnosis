# Exercise 50.4: the review

The agent's change passes its own test and fails the seven others. Each finding below is
something the status would have told the release meeting wrongly; each has happened to MiniDAQ
in another tool, which is why a status written by code is reviewed like code.

1. **A check that did not run is reported as a pass (blocker).** `summary` looks only for
   `failed`; a `skipped` or `not run` check falls into "all N checks passed". The meeting would
   release on checks nobody ran. MiniDAQ's performance gate passed over benchmarks that did not
   run (MDQ-PR-023), and its release checks once ended early with status 0, so the gate, the
   system tests and the fuzzing never ran and nothing said so (MDQ-PR-029). Fix: three outcomes,
   not two; a check not run makes the release `At risk` and is named.
2. **Failures after the third are hidden behind a count (major).** "and 4 more" is the part of the
   headline a reader cannot act on, and the reader decides which failure matters, not the
   writer. The stress run that passed although a test failed in it (MDQ-PR-032) is the same
   failure in a shell script: the failure was in the output, and the status said pass. Fix:
   name every failed check; if the list is long, that is the news.
3. **The soak's duration comes from the template, not from the evidence (major).** The line says
   30 minutes whatever was measured, so a record built from it agrees with the template and
   disagrees with the evidence. MiniDAQ's 2.1.0 release record named a soak of 30 minutes next
   to evidence of 100 (MDQ-PR-087, MDQ-PR-089). Fix: every number in the status is read from its
   evidence; a missing piece of evidence is stated as missing.
4. **The soak is not judged against its limit (blocker).** Eight intervals above 10 ms where six
   are allowed reads as `Done`. That is the release soak of 2.2.0 (MDQ-PR-096), which a person
   had to notice. Fix: the headline is `Blocked` when the soak exceeds its limit, with the
   numbers.
5. **The agent's summary claims what its test does not show (minor, about the process).** "All
   tests pass" was true of one test, which only checks the case where nothing went wrong. A
   reviewer reads the claim against the tests, not the tests against the claim.

The corrected change is in `summary.py`. What a check of the status's form (Exercise 50.3) could
not have found: all four defects produce well-formed updates. The status was wrong in what it
said, not in how.
