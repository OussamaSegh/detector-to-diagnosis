#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Chapter 45: which fast check of the agent gate rejects which change of its known-bad library.

tools/test_agent_gate.py requires each known-bad change to fail its own check. This script
records every fast check's verdict on every change, so that the gate's evidence shows more than
"each change is caught": which checks catch nothing in the library, which change only one check
catches, and which change no fast check catches (the library's "full" case).

    python3 measurements/ch45/gate_matrix.py      (from the repository's root; writes gate-matrix.txt)
"""
import json
import pathlib
import shutil
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import agent_gate as gate  # noqa: E402

LIBRARY = ROOT / "tools/agent_gate/known-bad"


def git(cwd, *args):
    return subprocess.run(["git", "-C", str(cwd), *args], capture_output=True, text=True, check=False)


def main():
    spec = json.loads((LIBRARY / "cases.json").read_text())
    tmp = pathlib.Path(tempfile.mkdtemp(prefix="gate-matrix-"))
    wt = tmp / "wt"
    git(ROOT, "worktree", "add", "--detach", str(wt), spec["base"])
    rows, checks = [], None
    try:
        for case in spec["cases"]:
            patch = LIBRARY / f"{case['id']}.patch"
            r = git(wt, "apply", str(patch))
            if r.returncode != 0:
                raise SystemExit(f"{patch.name} does not apply: {r.stderr}")
            try:
                _, results, verdict = gate.judge(wt, spec["base"], full=False, build=wt / "build/debug")
            finally:
                git(wt, "checkout", "-q", ".")
                git(wt, "clean", "-qfd")
            got = {name: result for name, result, _ in results}
            checks = checks or list(got)
            rows.append((case, got, verdict))
    finally:
        git(ROOT, "worktree", "remove", "--force", str(wt))
        shutil.rmtree(tmp, ignore_errors=True)
    mark = {"FAIL": "X", "pass": ".", "skipped": "s"}
    lines = [f"# The agent gate's fast checks on its known-bad library, base {spec['base'][:7]}",
             "# X: the check rejects the change; .: it passes it; s: skipped here",
             "case " + " ".join(checks) + " verdict expected"]
    for case, got, verdict in rows:
        lines.append(f"{case['id']} " + " ".join(mark.get(got[c], "?") for c in checks)
                     + f" {verdict} {case['check'] or 'none'}")
    lines.append("## per check: the changes it rejects")
    for c in checks:
        caught = [case["id"][:2] for case, got, _ in rows if got[c] == "FAIL"]
        lines.append(f"{c} {len(caught)} {' '.join(caught)}")
    (pathlib.Path(__file__).parent / "gate-matrix.txt").write_text("\n".join(lines) + "\n")
    print("\n".join(lines))


if __name__ == "__main__":
    main()
