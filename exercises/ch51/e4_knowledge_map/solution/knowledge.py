# SPDX-License-Identifier: MIT
"""Who else knows this item? (Exercise 51.4, solution)

From `git log --format='@%H%x09%an' --name-only`, the commits of each software item by author.
A commit counts once for each item whose files it touches; a commit of more than `max_files` files
is left out (a reformat or a rename of everything says nothing about who knows what); an alias
maps a second name of one person to the first. The bus factor of an item is the fewest people
who made more than `threshold` of its commits.
"""
from collections import Counter, defaultdict


def parse(text):
    """[(author, [files])] of the log."""
    commits = []
    for line in text.splitlines():
        if line.startswith("@"):
            commits.append((line.split("\t", 1)[1].strip(), []))
        elif line.strip() and commits:
            commits[-1][1].append(line.strip())
    return commits


def item_of(path, item_map):
    """The item of the longest prefix of item_map that path starts with, or None."""
    best = max((p for p in item_map if path.startswith(p)), key=len, default=None)
    return item_map[best] if best is not None else None


# [snippet:shares]
def shares(text, item_map, aliases=None, max_files=20):
    """{item: [(author, commits, share of the item's commits)]}, most commits first, then by name."""
    aliases = aliases or {}
    per_item = defaultdict(Counter)
    for author, files in parse(text):
        if len(files) > max_files:
            continue
        author = aliases.get(author, author)
        for item in {item_of(f, item_map) for f in files} - {None}:
            per_item[item][author] += 1
    out = {}
    for item, counts in sorted(per_item.items()):
        n = sum(counts.values())
        out[item] = sorted(((a, c, c / n) for a, c in counts.items()), key=lambda r: (-r[1], r[0]))
    return out
# [/snippet:shares]


def bus_factor(rows, threshold=0.5):
    """The fewest authors, most commits first, who together made more than `threshold`."""
    total = 0.0
    for k, (_, _, share) in enumerate(rows, 1):
        total += share
        if total > threshold + 1e-9:
            return k
    return len(rows)


def at_risk(text, item_map, aliases=None, threshold=0.5, min_commits=3, max_files=20):
    """[(item, author, share)] of the items with a bus factor of 1 and at least min_commits commits."""
    out = []
    for item, rows in shares(text, item_map, aliases, max_files).items():
        if sum(c for _, c, _ in rows) >= min_commits and bus_factor(rows, threshold) == 1:
            out.append((item, rows[0][0], rows[0][2]))
    return out
