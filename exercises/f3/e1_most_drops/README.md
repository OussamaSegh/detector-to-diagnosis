# Exercise F3.1 (E): The run with the most dropped blocks

**Goal.** Each run of a test bench leaves a summary file `<name>.summary` with a line
`dropped: N`. `most_drops.sh DIR` prints the name and count of the summary with the largest `N`
anywhere under `DIR`. The starter is a one-liner that works on its author's directory; make it a
script that works on every directory.

**Time.** 45 minutes.

**Acceptance tests** (`tests/test_most_drops.py`, run with `bash`):
- the largest count in any subdirectory, compared as numbers (10 beats 9);
- file and directory names with spaces;
- a summary without a `dropped:` line is skipped; other files are ignored;
- an empty directory exits with status 1 and a message on standard error; no argument, or a
  directory that does not exist, exits with status 2.

**Hint.** Start with `set -euo pipefail`. Quote every variable. Use `find ... -print0` with
`while IFS= read -r -d '' f` to walk names safely, and compare numbers with `(( ))`.
