# SPDX-License-Identifier: MIT
"""Mutation testing of the changed lines only (Exercise 42.3)."""
import io
import tokenize

SWAPS = {">=": ">", ">": ">=", "<=": "<", "<": "<=", "==": "!=", "!=": "==",
         "and": "or", "or": "and", "+": "-", "-": "+", "True": "False", "False": "True",
         "not": ""}  # a negation removed


def mutants(source, lines):
    """(line, column, old, new, mutated source) for every operator of SWAPS on the given lines,
    one change per mutant, found with the tokenizer so that strings and comments are left alone."""
    text = source.splitlines(keepends=True)
    out = []
    for tok in tokenize.generate_tokens(io.StringIO(source).readline):
        if tok.start[0] not in lines or tok.string not in SWAPS:
            continue
        if tok.type not in (tokenize.OP, tokenize.NAME):
            continue
        row, col = tok.start
        line = text[row - 1]
        new = SWAPS[tok.string]
        end = col + len(tok.string) + (1 if new == "" and line[col + len(tok.string):][:1] == " " else 0)
        mutated = line[:col] + new + line[end:]
        out.append((row, col, tok.string, new,
                    "".join(text[:row - 1]) + mutated + "".join(text[row:])))
    return out


def killed(mutated_source, tests):
    namespace = {"__name__": "mutant"}
    try:
        exec(compile(mutated_source, "<mutant>", "exec"), namespace)  # noqa: S102 (the code under test)
        return not tests(_Module(namespace))
    except Exception:  # a mutant that crashes the tests is killed
        return True


def survivors(source, lines, tests):
    """The mutants of the given lines that the tests do not kill: (line, column, old, new)."""
    return [(r, c, o, n) for r, c, o, n, s in mutants(source, lines) if not killed(s, tests)]


class _Module:
    def __init__(self, namespace):
        self.__dict__.update(namespace)
