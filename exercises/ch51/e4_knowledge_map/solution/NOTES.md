# Exercise 51.4: notes

The starter fails seven of the nine tests: three files of one commit count three times, the
first matching prefix gives `src/link/crc.cpp` to `link`, aliases and mass commits are ignored,
and a share of exactly one half makes an item "at risk" while two people share it equally.

Design choices:

- A set of items per commit, so that a commit counts once per item.
- The longest prefix, as the item map's own rule (Chapter 34, Exercise 34.2); ties cannot happen
  between distinct prefixes of the same file.
- More than the threshold, not at least: two people with half each are two people who know the
  item.
- `min_commits` keeps an item with one commit out of the list: one commit says who touched the
  item, not who knows it.

By hand:

1. Every item's commits are split between the two names, and an item looks "shared". It is not:
   an assistant keeps no knowledge between sessions, so what it wrote is known by the person who
   reviewed it and by the documents (the architecture, the decision records, `HANDOFF.md`). For
   this question, map the assistant to the person who directed and reviewed the work, and the
   map says what is true of a project written by one author: every item has a bus factor of 1,
   and the project's insurance is its records.
2. "- ACTION A-1: Pair the second engineer on the item's next two changes, as author with the
   current owner as reviewer. Owner: item owner. Due: (two weeks)." "- ACTION A-2: The owner
   writes the ten-minute description of the item (Chapter 34) and the newcomer reviews it.
   Owner: item owner. Due: (three weeks)." "- ACTION A-3: The newcomer takes the item's next
   problem report end to end. Owner: second engineer. Due: (before the owner leaves)." Each has a
   person and a date; none of them is "write more documentation".
3. It counts commits, not their weight or difficulty; it does not see review, design, mentoring,
   debugging that ended in a one-line fix, or the work of the person who keeps the release
   records. Used to judge people, it teaches them to make small commits.
