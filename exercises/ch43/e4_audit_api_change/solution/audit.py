# SPDX-License-Identifier: MIT
"""The audit of the agent's interface change (Exercise 43.4)."""
import re

from harness import lock_factory

VERSION = re.compile(r"([0-9]+)\.([0-9]+)")


def _fields(module):
    """Every field of the status and of the events, as a path and its type."""
    out = {}
    for name, kind in module.STATUS.items():
        if isinstance(kind, dict):
            for sub, t in kind.items():
                out[f"status.{name}.{sub}"] = t
        else:
            out[f"status.{name}"] = kind
    for event, fields in module.EVENTS.items():
        for name, t in fields.items():
            out[f"event.{event}.{name}"] = t
    return out


def changes(before, after):
    """("removed" | "added" | "type changed", path) for each field that differs."""
    old, new = _fields(before), _fields(after)
    out = [("removed", p) for p in old if p not in new]
    out += [("type changed", p) for p in old if p in new and old[p] != new[p]]
    out += [("added", p) for p in new if p not in old]
    return out


def _version(text):
    m = VERSION.fullmatch(text)
    if m is None:
        raise ValueError(f"not a version: {text!r}")
    return int(m.group(1)), int(m.group(2))


def version_ok(before, after):
    """A breaking change needs a higher major version; any other change a higher version."""
    old, new = _version(before.API), _version(after.API)
    found = changes(before, after)
    if any(kind != "added" for kind, _ in found):
        return new[0] > old[0]
    return new > old if found else new >= old


def lock_trace(module):
    """Runs the changed code with locks that record themselves; the trace."""
    trace = []
    server = module.Server(lock_factory(trace))
    server.subscribe(lambda event: None)
    server.delivered("east", 1000, 5)
    server.status()
    server.node_changed("east", "lost")
    return trace


def order_violations(trace, order):
    """(held, taken) for each lock taken while a lock later in the order is held."""
    rank = {name: i for i, name in enumerate(order)}
    held, out = [], []
    for op, name in trace:
        if op == "acquire":
            out += [(h, name) for h in held if rank[h] >= rank[name]]
            held.append(name)
        else:
            held.remove(name)
    return out


def audit(before, after):
    findings = []
    if any(kind == "removed" for kind, _ in changes(before, after)):
        findings.append("field removed")
    if not version_ok(before, after):
        findings.append("breaking change without a major version")
    if order_violations(lock_trace(after), before.LOCK_ORDER):
        findings.append("lock order")
    return findings
