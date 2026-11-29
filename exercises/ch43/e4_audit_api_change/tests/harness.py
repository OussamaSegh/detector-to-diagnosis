# SPDX-License-Identifier: MIT
"""Loads the changes and records the locks their code takes (given)."""
import importlib.util
import pathlib

HERE = pathlib.Path(__file__).resolve().parent


def load(which):
    path = HERE / which / "server.py" if which in ("agent", "reference") else HERE / f"{which}.py"
    spec = importlib.util.spec_from_file_location(f"api_{which}", path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


class TracingLock:
    """A lock that appends ("acquire", name) and ("release", name) to a trace."""

    def __init__(self, name, trace):
        self.name, self.trace = name, trace

    def __enter__(self):
        self.trace.append(("acquire", self.name))
        return self

    def __exit__(self, *exc):
        self.trace.append(("release", self.name))
        return False


def lock_factory(trace):
    return lambda name: TracingLock(name, trace)
