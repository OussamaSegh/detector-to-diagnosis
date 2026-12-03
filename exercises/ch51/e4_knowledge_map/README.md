# Exercise 51.4 (M): Who else knows this item?

**Goal.** From the history, find for each software item who has worked on it, and which items
only one person really knows. A lead asks this before a holiday, a reorganization or a release;
an engineer who wants to grow asks it to find the item to learn next. The answer is a starting
point for a conversation, not a measure of anyone's work.

**Time.** 60 minutes.

**What to write** (`knowledge.py`), on `git log --format='@%H%x09%an' --name-only`:

- `shares(text, item_map, aliases=None, max_files=20)`: `{item: [(author, commits, share)]}`, the
  items in name order and each item's authors by commits, most first, then by name. A file
  belongs to the item of the longest prefix in `item_map` that it starts with, or to none. A
  commit counts once for each item it touches, however many of the item's files it changes. A
  commit of more than `max_files` files is left out. `aliases` maps a second name of a person to
  their first.
- `bus_factor(rows, threshold=0.5)`: the fewest authors, most commits first, who together made more
  than `threshold` of the item's commits.
- `at_risk(text, item_map, aliases=None, threshold=0.5, min_commits=3, max_files=20)`:
  `[(item, author, share)]` for the items with a bus factor of 1 and at least `min_commits`
  commits, in item order.

**Starter.** `starter/knowledge.py` counts files instead of commits, takes the first prefix that
matches, ignores aliases and the size of a commit, and calls an item at risk when its top author
made half of it.

**Acceptance** (`tests/test_knowledge.py`): a commit counted once per item; the longest prefix;
aliases; a mass commit left out; ties by name; the bus factor at a share of exactly one half and
at another threshold; the items at risk, with and without enough history.

**Then, by hand.**

1. Run it on MiniDAQ's history with the item map of `docs/architecture/software-items.json` (or the
   prefixes of Chapter 34's survey). Two names appear: the author's and the coding assistant's.
   What does the map say, and what is wrong with reading it as "who knows this item"?
2. In a team of five, an item has a bus factor of 1 and its author is leaving in a month. Write
   the three actions you would propose to your lead, in the form of Exercise 51.2.
3. Why is this map a poor way to judge a person's work? Name two kinds of work it does not see.
