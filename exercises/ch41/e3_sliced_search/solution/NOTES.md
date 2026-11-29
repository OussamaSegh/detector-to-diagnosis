# Exercise 41.3: notes

The starter fails the property test and the boundary tests: a cut at an arbitrary time splits a
window, so a pair that straddles the cut is lost, and the slice after it opens a window at a
single that the previous window held, which forms a pair the whole run does not have.

Design choices:

- **The boundary is a requirement, not an implementation detail.** "Each worker takes a slice of
  the run" is the sentence an agent will implement literally. The sentence that makes it right is
  "a slice begins only where the previous single is more than one window earlier", because the
  search's state is the open window and nothing else. A slice that begins in such a gap starts
  with no window open, exactly as the whole run's search does there.
- **The same holds for MiniDAQ's delayed window**: its state reaches back `delay + window`, so a
  slice boundary for prompts and delayeds needs a gap longer than that. This is the overlap that
  `complete_until_ps = t_last - (window + delay)` subtracts in Chapter 42.
- **A slice may be longer than `slice_ps`** when the run has no gap at the nominal time. That is
  the price; the specification says so instead of hiding it. At 10 million singles per second
  (a mean gap of 100 ns), a gap longer than the 4 ns window follows almost every single, and one
  longer than the window plus the 100 ns delay about every third (e^-1.04 = 0.35), so a slice
  ends well within a microsecond of its nominal time.
- The oracle is the whole run's search, run on the same singles: the property is equality, not
  "about the same number".
