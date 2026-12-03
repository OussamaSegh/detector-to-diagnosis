# SPDX-License-Identifier: MIT
"""Who else knows this item? (Exercise 51.4, starter)

TODO: count commits, not files; the longest prefix; aliases; leave out mass commits; the bus
factor as the README defines it. This version counts every file of a commit, takes the first
prefix that matches, keeps every commit and every name as written, and calls an item at risk when
its top author made at least half of it.
"""
from collections import Counter, defaultdict


def parse(text):
    commits = []
    for line in text.splitlines():
        if line.startswith("@"):
            commits.append((line.split("\t", 1)[1].strip(), []))
        elif line.strip() and commits:
            commits[-1][1].append(line.strip())
    return commits


def shares(text, item_map, aliases=None, max_files=20):
    per_item = defaultdict(Counter)
    for author, files in parse(text):
        for f in files:
            item = next((i for p, i in item_map.items() if f.startswith(p)), None)
            if item:
                per_item[item][author] += 1
    out = {}
    for item, counts in per_item.items():
        n = sum(counts.values())
        out[item] = [(a, c, c / n) for a, c in counts.most_common()]
    return out


def bus_factor(rows, threshold=0.5):
    return 1 if rows and rows[0][2] >= threshold else len(rows)


def at_risk(text, item_map, aliases=None, threshold=0.5, min_commits=3, max_files=20):
    return [(item, rows[0][0], rows[0][2]) for item, rows in shares(text, item_map).items()
            if bus_factor(rows, threshold) == 1]
