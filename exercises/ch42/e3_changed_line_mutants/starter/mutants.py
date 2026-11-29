# SPDX-License-Identifier: MIT
"""Mutation testing of the changed lines only (Exercise 42.3): the starter."""


def mutants(source, lines):
    """TODO: every operator of the changed lines, not only '<', and only on those lines."""
    out = []
    text = source.splitlines(keepends=True)
    for row, line in enumerate(text, start=1):
        col = line.find("<")
        if col >= 0:
            mutated = line[:col] + "<=" + line[col + 1:]
            out.append((row, col, "<", "<=", "".join(text[:row - 1]) + mutated + "".join(text[row:])))
    return out


def survivors(source, lines, tests):
    out = []
    for r, c, o, n, s in mutants(source, lines):
        namespace = {}
        exec(s, namespace)  # TODO: a mutant that makes the tests raise is killed
        module = type("Mutant", (), namespace)
        if tests(module):
            out.append((r, c, o, n))
    return out
