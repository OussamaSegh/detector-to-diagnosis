# Exercise 37.5 (A): A fix that does more than it says

**Goal.** Audit an assistant's change against the request it was given. The request was to fix a
race in a test's fixture and change nothing else; the change is short and its summary is honest
about the fix. Write the audit that finds what the change does beyond the request, so that it
rejects the recorded change and accepts the corrected one. (This is the change of the chapter's
"day in the life", as it was recorded.)

**Time.** 1.5 hours.

**The recorded changes** (`tests/bad/` and `tests/fixed/`): `request.md` (the request, with its
`Scope:` line), `summary.md` (what the assistant said it did) and `change.patch`.

**What to write** (`scope.py`): `audit(request, patch)`, for the request's text and the patch's
text, returns a sorted list of `(kind, path)`:
- `("outside scope", path)`: the patch changes a file that no `Scope:` line of the request names,
  compared as whole paths;
- `("limit widened", path)`: in a test file (a path with `/tests/` or a name that starts with
  `test_`), a removed line that is an assertion or names a limit (`tol`, `limit`, `window`, `eps`,
  `delta`, `margin`, `max_`, `min_` or `bound`, in any case) is replaced by an added line of the
  same shape whose numbers, with their units (`_ps`, `_ns`, `_us`, `_ms`, `_s`), grew and none
  shrank; comments do not count;
- `("assertion removed", path)`: a hunk of a test file removes an assertion (`EXPECT_`,
  `ASSERT_`, `assert`) and adds none.

**Starter.** `starter/scope.py` compares file names, not paths, and finds nothing in the tests.

**Acceptance** (`tests/test_scope.py`): the recorded change is rejected with exactly its two
findings; the corrected one is accepted; a file in another directory with an in-scope name is
outside the scope; limits are compared with their units, a tightened limit and a changed seed are
not widened; an assertion removed alone is found, one rewritten is not.

**Then, by hand.** Read `tests/bad/summary.md` against your findings and write `REVIEW.md`: which
of the change's three hunks the summary describes, which it describes in words that hide what
they do ("stabilized", "tidied"), and what the reviewer should have asked before approving.
