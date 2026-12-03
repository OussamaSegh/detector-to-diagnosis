# SPDX-License-Identifier: MIT
"""Checks a status update a reader can act on (Exercise 50.3, starter).

TODO: the four rules of the README. This version checks only that the update is not too long.
"""


def check(text, today, glossary=()):
    """[(line, message)] for every rule the update breaks."""
    if len(text.split()) > 200:
        return [(1, "the update is too long")]
    return []
