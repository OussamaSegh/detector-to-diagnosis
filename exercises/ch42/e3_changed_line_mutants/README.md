# Exercise 42.3 (M): Mutants of the changed lines

**Goal.** A change passes its tests. Do the tests check what the change does? Mutate only the
lines the change touched, run the tests on each mutant, and report the mutants that survive:
each is a behaviour of the change that no test pins down.

**Time.** 2 hours.

**What to write** (`mutants.py`):
- `mutants(source, lines)`: for every operator token on the given line numbers, one mutant per
  token, as `(line, column, old, new, mutated source)`. The swaps: `>=` and `>`, `<=` and `<`,
  `==` and `!=`, `and` and `or`, `+` and `-`, `True` and `False`, and a `not` removed. Find the
  tokens with `tokenize`, so that strings and comments are left alone.
- `survivors(source, lines, tests)`: the mutants, as `(line, column, old, new)`, for which
  `tests(module)` still returns true. Run each mutant in a fresh namespace; a mutant that makes
  the tests raise is killed.

**Given.** `tests/target.py`, the loss detection of Exercise 42.1 as a change under review, its
changed lines marked `# changed`; `tests/suites.py`, the change's own test (`weak`) and one
written from SRS-MRG-008 (`strong`).

**Starter.** `starter/mutants.py` mutates `<` on every line of the file and lets a crash escape.

**Acceptance** (`tests/test_mutants.py`): exactly the changed lines' operators are mutated, each
mutant compiles; the weak suite leaves the timeout's boundary and the idle rule alive; the strong
suite kills every mutant.
