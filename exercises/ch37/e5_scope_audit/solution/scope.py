# SPDX-License-Identifier: MIT
"""Exercise 37.5 solution: what a change does beyond what it was asked to do."""
import re

SCOPE = re.compile(r"Scope:\s*(.+)")
FILE = re.compile(r"\+\+\+ b/(\S+)")
NUMBER = re.compile(r"(\d+(?:\.\d+)?)(_ps|_ns|_us|_ms|_s)?\b")
UNIT = {"": 1.0, "_ps": 1e-12, "_ns": 1e-9, "_us": 1e-6, "_ms": 1e-3, "_s": 1.0}
ASSERTION = re.compile(r"\b(?:EXPECT|ASSERT)_[A-Z_]+\s*\(|\bassert\w*\s*\(|\bassert\s")
LIMIT = re.compile(r"(?i)tol|limit|window|eps|delta|margin|max_|min_|bound")


def scope(request):
    """The paths a request names on its `Scope:` lines."""
    out = []
    for line in request.splitlines():
        m = SCOPE.fullmatch(line.strip())
        if m:
            out += m.group(1).replace(",", " ").split()
    return out


def hunks(patch):
    """[(file, [removed], [added])] per hunk, in order."""
    out, path = [], None
    for line in patch.splitlines():
        m = FILE.fullmatch(line.strip())
        if m:
            path = m.group(1)
        elif line.startswith("@@") and path:
            out.append((path, [], []))
        elif out and line.startswith("-") and not line.startswith("---"):
            out[-1][1].append(line[1:])
        elif out and line.startswith("+") and not line.startswith("+++"):
            out[-1][2].append(line[1:])
    return out


def code(line):
    return line.split("//", 1)[0].split("#", 1)[0].strip()


def values(line):
    return [float(n) * UNIT[u] for n, u in NUMBER.findall(code(line))]


def shape(line):
    return NUMBER.sub("N", code(line))


def grew(old, new):
    """Some number grew and none shrank: a limit made looser."""
    pairs = list(zip(old, new))
    return any(b > a for a, b in pairs) and not any(b < a for a, b in pairs)


def is_test(path):
    return "/tests/" in path or path.rsplit("/", 1)[-1].startswith("test_")


def audit(request, patch):
    """Sorted [(kind, path)] of what the change does that the request did not ask for."""
    allowed = set(scope(request))
    found = set()
    for path, removed, added in hunks(patch):
        if path not in allowed:
            found.add(("outside scope", path))
        if not is_test(path):
            continue
        for old in removed:
            if not (ASSERTION.search(old) or LIMIT.search(code(old))):
                continue
            for new in added:
                if shape(new) == shape(old) and grew(values(old), values(new)):
                    found.add(("limit widened", path))
        if any(ASSERTION.search(code(r)) for r in removed) and not any(ASSERTION.search(code(a)) for a in added):
            found.add(("assertion removed", path))
    return sorted(found)
