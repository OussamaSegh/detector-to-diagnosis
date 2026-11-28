# SPDX-License-Identifier: MIT
"""Exercise 37.5 starter: what a change does beyond what it was asked to do."""


def audit(request, patch):
    """Sorted [(kind, path)] of what the change does that the request did not ask for."""
    found = set()
    for line in patch.splitlines():
        if line.startswith("+++ b/"):
            path = line[6:].strip()
            if path.rsplit("/", 1)[-1] not in request:  # TODO: the Scope: lines, as paths
                found.add(("outside scope", path))
    # TODO: limits widened and assertions removed in tests
    return sorted(found)
