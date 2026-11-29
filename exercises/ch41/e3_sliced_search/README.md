# Exercise 41.3 (M): A search cut into slices, with its boundary specified

**Goal.** The coincidence search of one long run is to be shared among workers, each taking a
slice of the run's time. Specify where a slice may begin so that the slices' coincidences,
together, are exactly the single-node search's, and implement it.

**Time.** 2 hours.

**The search** (`search.coincidences`, given in `tests/search.py`): singles in time order; a
window opens at a single that no earlier window holds and holds every single up to `window`
picoseconds later; a window of exactly two singles is a coincidence, one of three or more is a
multiple and is dropped. A window's state depends on the windows before it, so a slice that
begins at an arbitrary time can start in the middle of one.

**What to write** (`slices.py`):
- `boundaries(singles, slice_ps, window)`: the indices at which slices begin: the first single,
  then, for each multiple of `slice_ps`, the first single at or after it **that is more than
  `window` after the single before it**. At such a gap no window can be open, so the search can
  restart there.
- `sliced(singles, slice_ps, window)`: the coincidences of each slice, searched on its own with
  `search.coincidences`, concatenated in order.

**Starter.** `starter/slices.py` cuts at every multiple of `slice_ps`, wherever that falls.

**Acceptance** (`tests/test_slices.py`): for random runs, slice lengths and windows, `sliced`
equals `coincidences` on the whole run, also for coincidences that straddle a nominal boundary;
every boundary is at a gap longer than the window.
