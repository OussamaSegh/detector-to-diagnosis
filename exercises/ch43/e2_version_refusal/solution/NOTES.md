# Exercise 43.2: notes

The starter fails two of the three tests: it serves `"40.0"`, `"4"`, `"4.0 "` and the number
`4.0` (which `str()` turns into `"4.0"`), and its refusal names neither the request nor the way
out.

Design choices:

- **The whole value**, with `re.fullmatch` (coding standard, rule 3.6). A prefix check serves a
  client of a version that does not exist, which then reads fields it does not expect.
- **A string, not a number.** JSON's `4.0` and `4` are the same number to many parsers; an API
  version is a name, and the server says so by refusing a number.
- **The refusal is an answer a person can act on**: the server's version and the migration note.
  A client of 3.x, which a site may run for years after 3.0, gets one line that tells its
  operator what to change, and nothing else: no status fields in a form it would misread.
- **A test that lists the refused forms** is the protection: a later change that loosens the
  check fails it. That is why it is part of the interface's tests, not of one change.
