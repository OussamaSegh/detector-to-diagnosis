# SPDX-License-Identifier: MIT
"""Acceptance tests of Exercise 51.4."""
import unittest

from knowledge import at_risk, bus_factor, shares

ITEMS = {"src/sorter/": "sorter", "src/link/": "link", "src/link/crc": "crc"}


def log(*commits):
    return "".join(f"@{i:040x}\t{author}\n\n" + "".join(f"{f}\n" for f in files) + "\n"
                   for i, (author, files) in enumerate(commits))


class Shares(unittest.TestCase):
    def test_a_commit_counts_once_per_item_however_many_files(self):
        text = log(("Ana", ["src/sorter/a.cpp", "src/sorter/b.cpp", "src/sorter/c.cpp"]),
                   ("Ben", ["src/sorter/a.cpp"]))
        self.assertEqual(shares(text, ITEMS), {"sorter": [("Ana", 1, 0.5), ("Ben", 1, 0.5)]})

    def test_files_go_to_the_longest_prefix_and_unmapped_files_to_none(self):
        text = log(("Ana", ["src/link/crc.cpp", "src/link/rx.cpp", "README.md"]))
        self.assertEqual(shares(text, ITEMS), {"crc": [("Ana", 1, 1.0)], "link": [("Ana", 1, 1.0)]})

    def test_aliases_are_one_person(self):
        text = log(("ana", ["src/sorter/a.cpp"]), ("Ana B.", ["src/sorter/a.cpp"]), ("Ben", ["src/sorter/a.cpp"]))
        self.assertEqual(shares(text, ITEMS, aliases={"ana": "Ana B."}),
                         {"sorter": [("Ana B.", 2, 2 / 3), ("Ben", 1, 1 / 3)]})

    def test_a_mass_commit_adds_nothing(self):
        big = [f"src/sorter/f{i}.cpp" for i in range(25)]
        text = log(("Bot", big), ("Ana", ["src/sorter/a.cpp"]))
        self.assertEqual(shares(text, ITEMS, max_files=20), {"sorter": [("Ana", 1, 1.0)]})

    def test_ties_by_name(self):
        text = log(("Cy", ["src/sorter/a.cpp"]), ("Ana", ["src/sorter/a.cpp"]))
        self.assertEqual([a for a, _, _ in shares(text, ITEMS)["sorter"]], ["Ana", "Cy"])


class BusFactor(unittest.TestCase):
    def test_the_fewest_people_who_made_more_than_half(self):
        self.assertEqual(bus_factor([("Ana", 6, 0.6), ("Ben", 4, 0.4)]), 1)
        self.assertEqual(bus_factor([("Ana", 5, 0.5), ("Ben", 5, 0.5)]), 2)
        self.assertEqual(bus_factor([("Ana", 4, 0.4), ("Ben", 3, 0.3), ("Cy", 3, 0.3)]), 2)
        self.assertEqual(bus_factor([("Ana", 4, 0.4), ("Ben", 3, 0.3), ("Cy", 3, 0.3)], threshold=0.75), 3)


class AtRisk(unittest.TestCase):
    def test_items_one_person_carries_with_enough_history(self):
        text = log(*[("Ana", ["src/sorter/a.cpp"])] * 4, ("Ben", ["src/sorter/a.cpp"]),
                   *[("Ben", ["src/link/rx.cpp"])] * 2, ("Ana", ["src/link/rx.cpp"]), ("Cy", ["src/link/rx.cpp"]),
                   ("Cy", ["src/link/crc.cpp"]))
        self.assertEqual(at_risk(text, ITEMS, min_commits=3), [("sorter", "Ana", 0.8)])
        self.assertEqual(at_risk(text, ITEMS, min_commits=1), [("crc", "Cy", 1.0), ("sorter", "Ana", 0.8)])


if __name__ == "__main__":
    unittest.main()
