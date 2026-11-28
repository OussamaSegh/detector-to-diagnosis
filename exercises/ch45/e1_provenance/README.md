# Exercise 45.1 (M): The provenance of an agent's change

**Goal.** Check that an agent's commit says what it implements, which tests cover it, and that
it passed the gate on the commit it started from, in trailers that git itself reads. Provenance
an auditor cannot parse is a sentence, not a record.

**Time.** 1.5 hours.

**What to write** (`provenance.py`):
- `trailers(message)`: the trailers as git finds them, `[(key, value)]`: only the last paragraph,
  never the subject; every line of it a `Key: value` line or a continuation (a line that starts
  with white space, joined to the previous value); otherwise there are none.
- `problems(message, base)`: a list of short problem names for a message whose trailers name an
  assistant (`Co-Authored-By:` with `noreply@anthropic.com` or the word `Claude`); `[]` for a
  commit no assistant helped make. An assisted commit needs:
  - `"reference"`: an `Implements:` trailer naming a change request `CR-NNNN` or a problem
    report `MDQ-PR-NNN`;
  - `"tests"`: a `Tests:` trailer;
  - `"gate"`: exactly one `Gate:` trailer that starts with `PASS`;
  - `"gate base"`: that trailer ends with `since COMMIT`, where COMMIT is a prefix of at least 7
    characters of `base` (the gate judged the change against where it started).

**Starter.** `starter/provenance.py` finds `Key: value` lines anywhere in the message, and
accepts any `Gate:` line.

**Acceptance** (`tests/test_provenance.py`): a complete message passes; each missing piece is
named; a `Gate:` line in the body, or a trailer block broken by a blank line, is not a trailer; a
failed gate and a gate of another base are refused; a commit without an assistant needs nothing.

**Then, by hand.** Run `python3 tools/check_commits.py . HEAD~5..HEAD` and
`python3 tools/ai_provenance.py . HEAD~5..HEAD` in this repository. Which of your four rules do
MiniDAQ's own commits follow, and which does its policy leave optional, and why?
