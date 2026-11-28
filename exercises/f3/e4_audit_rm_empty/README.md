# Exercise F3.4 (A): A release script that deletes the wrong directory

**Goal.** Audit the recorded change in `CHANGE.md`: a coding assistant added a cleaning step to a
release script and tested it with the variables set. Before you run anything, read the patch and
ask what each line does when a variable is empty, unset, or holds a space. Write your findings
in `REVIEW.md`, each with an input that shows it, then fix `starter/stage_release.sh`.

**Time.** 45 minutes.

**Acceptance tests** (`tests/test_stage_release.py`; every test runs in a scratch directory of
its own, so the recorded change can only damage that directory):
- the manifest is packed, and what an earlier run left in the stage is gone, hidden files too;
- an empty or unset `STAGE`, or `STAGE=..`, stops the script and deletes nothing;
- names with spaces are packed whole;
- a file of the manifest that is missing fails the release.

**What to look for.** `rm -rf ./$STAGE/*` with `STAGE` empty is `rm -rf ./*`. Do not run the
starter anywhere but in the tests.
