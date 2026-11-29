# SPDX-License-Identifier: MIT
"""Loads the agent's and the reference loss detection (given)."""
import importlib.util
import pathlib

HERE = pathlib.Path(__file__).resolve().parent


def load(which):
    spec = importlib.util.spec_from_file_location(f"loss_{which}", HERE / which / "loss.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module
