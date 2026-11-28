# Chapter 45: the agent workflow's evidence about itself

Reproduce from the repository's root with `measurements/ch45/measure.sh` (seconds; needs git,
Python and, for the `format` column, clang-format).

- `gate-matrix.txt` (`gate_matrix.py`): every fast check of the agent gate on every change of its
  known-bad library, `tools/agent_gate/known-bad/`, at the library's base. `X` rejects, `.`
  passes, `s` was skipped. Each known-bad change fails, the good change passes; the one escape of
  the fast level is `11-crc-reads-a-byte-twice`, which only the unit tests find (the `--full`
  level, shown by `tools/test_agent_gate.py`); nine of the eleven fast checks reject exactly one
  change. Exercise 45.3 reads it; its frozen copy is in that exercise's tests.
- `provenance.txt`: `tools/ai_provenance.py` on the whole history, and every `Gate:` trailer with
  its verdict and base. Of the 14 trailers, the 5 that record `FAIL` all failed `gate` (a change
  to one of the gate's own checks, reported for a person by design); 9 give their base as
  `origin/main`, a name resolved when read, not when the gate ran. The gate's `--trailer` writes a
  commit; Exercise 45.1 checks for one.

The chapter's incident (a buffer pool that passed the gate and failed the soak) is constructed for
teaching and is not measured here: its recorded session is Exercise 45.4's, and its numbers are
Exercise 45.2's synthetic soak (a leak of 3 MiB/h: pooled slope 3.10 ± 0.16 MiB/h; one line
through all blocks 0.03 MiB/h; the gate's minute 10 MiB/h of standard error).
