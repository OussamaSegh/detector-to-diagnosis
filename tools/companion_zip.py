#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Builds and checks the book's companion zip (roadmap 3.0.0, "The deliverable").

    companion_zip.py make REPO REF OUT_DIR       writes OUT_DIR/detector-to-diagnosis-companion-V.zip
    companion_zip.py verify ZIP                  checks the zip's layout, entries and README
    companion_zip.py contents REPO REF           lists the paths the zip would hold

The zip holds MiniDAQ's source, the exercises (starters, solutions, tests and data), the build
presets, the tools and the documents: every file tracked at REF, as `git archive` would take it,
except the book's sources (`book/`), the release evidence (`measurements/`) and the project's
internal handover note (`HANDOFF.md`, CR-0056), which are not needed to build and test. A file there that a test or an exercise reads is named in
tools/companion/include.txt and is kept. At the root of the zip, COMPANION.md, made from
tools/companion/COMPANION.md, says what the zip is and how to build and test it.

The same REF gives the same bytes: the entries are sorted, every entry has the commit's date as
its time, files are 0644 (0755 if git records them executable), directories 0755, and nothing
of the machine that builds it (user, host, time, umask) goes in. A symbolic link is stored as a
copy of the file it points to, so that the zip unpacks the same everywhere. Compression is
deflate at level 9 by the zlib that Python links; zlib's output for a given level does not
change between its releases, which the CI job `companion` checks by building the zip twice.

Exit status 0 on success, 1 when verify finds a problem, 2 on a usage error.
"""
import argparse
import datetime
import fnmatch
import hashlib
import pathlib
import posixpath
import re
import subprocess
import sys
import zipfile
import zlib

ROOT = pathlib.Path(__file__).resolve().parent.parent
NAME = "detector-to-diagnosis-companion"
# Not needed to build and test: the book's sources, the release evidence and the project's
# internal handover note (CR-0056).
EXCLUDED = ("book/", "measurements/", "HANDOFF.md")
TEMPLATE = "tools/companion/COMPANION.md"
INCLUDE = "tools/companion/include.txt"
README = "COMPANION.md"
VERSION_RE = re.compile(r"[0-9]+\.[0-9]+\.[0-9]+(-[0-9A-Za-z.]+)?")
FILE_MODE = 0o100644
EXEC_MODE = 0o100755
DIR_MODE = 0o040755


class Error(Exception):
    pass


def git(repo, *args, binary=False):
    proc = subprocess.run(["git", "-C", str(repo), *args], capture_output=True, check=False)
    if proc.returncode != 0:
        raise Error(f"git {' '.join(args)}: {proc.stderr.decode(errors='replace').strip()}")
    return proc.stdout if binary else proc.stdout.decode()


def tree(repo, commit):
    """Every blob of the commit: {path: (mode, sha)}. Paths are git's, with '/'."""
    out = git(repo, "ls-tree", "-r", "-z", "--full-tree", commit, binary=True)
    entries = {}
    for record in out.split(b"\0"):
        if not record:
            continue
        meta, path = record.split(b"\t", 1)
        mode, kind, sha = meta.decode().split()
        if kind == "commit":  # a submodule: git archive leaves it out too
            continue
        entries[path.decode()] = (mode, sha)
    return entries


def blob(repo, sha):
    return git(repo, "cat-file", "blob", sha, binary=True)


def include_patterns(repo, entries):
    """The excluded files kept because a test or an exercise reads them (include.txt)."""
    if INCLUDE not in entries:
        return []
    patterns = []
    for line in blob(repo, entries[INCLUDE][1]).decode().splitlines():
        line = line.split("#", 1)[0].strip()
        if line:
            patterns.append(line)
    return patterns


def selected(entries, patterns):
    """The paths of the zip, sorted, and the patterns that matched nothing."""
    kept = []
    used = set()
    for path in sorted(entries):
        if path.startswith(EXCLUDED):
            hits = [p for p in patterns if fnmatch.fnmatchcase(path, p)]
            if not hits:
                continue
            used.update(hits)
        kept.append(path)
    return kept, [p for p in patterns if p not in used]


def resolve_link(entries, path, repo, depth=0):
    """The mode and sha of the file a symbolic link points to, inside the tree."""
    mode, sha = entries[path]
    if mode != "120000":
        return mode, sha
    if depth > 8:
        raise Error(f"{path}: symbolic link loop")
    target = blob(repo, sha).decode()
    resolved = posixpath.normpath(posixpath.join(posixpath.dirname(path), target))
    if resolved.startswith("../") or resolved not in entries:
        raise Error(f"{path}: points outside the tree ({target})")
    return resolve_link(entries, resolved, repo, depth + 1)


def version_of(repo, entries):
    if "VERSION" not in entries:
        raise Error("the commit has no VERSION file")
    version = blob(repo, entries["VERSION"][1]).decode().strip()
    if not VERSION_RE.fullmatch(version):
        raise Error(f"VERSION is not a version: {version!r}")
    return version


def readme(repo, commit, entries, version, paths, date):
    """COMPANION.md: the template of the commit with its placeholders filled in."""
    if TEMPLATE not in entries:
        raise Error(f"the commit has no {TEMPLATE}")
    text = blob(repo, entries[TEMPLATE][1]).decode()
    exercises = {m.group(1) for m in (re.fullmatch(r"exercises/(ch[0-9]+/e[0-9]+_[^/]+)/.+", p)
                                      for p in paths) if m}
    values = {
        "VERSION": version,
        "COMMIT": commit,
        "DATE": date.strftime("%Y-%m-%d"),
        "FILES": str(len(paths)),
        "EXERCISES": str(len(exercises)),
        "TOP": f"{NAME}-{version}",
    }
    for key, value in values.items():
        text = text.replace("{{" + key + "}}", value)
    left = re.findall(r"\{\{[A-Z]+\}\}", text)
    if left:
        raise Error(f"{TEMPLATE}: unknown placeholders {sorted(set(left))}")
    return text.encode()


def zip_time(date):
    # DOS time has a two-second resolution and no time zone: the commit's UTC time, rounded down.
    return (max(date.year, 1980), date.month, date.day, date.hour, date.minute, date.second // 2 * 2)


def info(name, mode, when):
    item = zipfile.ZipInfo(name, date_time=when)
    item.create_system = 3  # Unix, so that the mode below is read
    item.external_attr = (mode << 16) | (0x10 if mode & 0o040000 else 0)
    if mode & 0o040000:
        item.compress_type = zipfile.ZIP_STORED
    else:
        item.compress_type = zipfile.ZIP_DEFLATED
    return item


def make(repo, ref, out_dir):
    commit = git(repo, "rev-parse", "--verify", f"{ref}^{{commit}}").strip()
    epoch = int(git(repo, "show", "-s", "--format=%ct", commit).strip())
    date = datetime.datetime.fromtimestamp(epoch, tz=datetime.timezone.utc)
    entries = tree(repo, commit)
    version = version_of(repo, entries)
    paths, unused = selected(entries, include_patterns(repo, entries))
    if unused:
        raise Error(f"{INCLUDE}: patterns that match no excluded file: {unused}")
    top = f"{NAME}-{version}"
    when = zip_time(date)
    files = {README: (FILE_MODE, readme(repo, commit, entries, version, paths, date))}
    for path in paths:
        mode, sha = resolve_link(entries, path, repo)
        files[path] = (EXEC_MODE if mode == "100755" else FILE_MODE, blob(repo, sha))
    dirs = {top}
    for path in files:
        parts = path.split("/")[:-1]
        for i in range(1, len(parts) + 1):
            dirs.add(top + "/" + "/".join(parts[:i]))
    names = sorted([(d + "/", None) for d in dirs] + [(f"{top}/{p}", p) for p in files])
    out_dir = pathlib.Path(out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)
    target = out_dir / f"{top}.zip"
    partial = target.with_suffix(".zip.part")
    with zipfile.ZipFile(partial, "w", compresslevel=9) as archive:
        for name, path in names:
            if path is None:
                archive.writestr(info(name, DIR_MODE, when), b"")
            else:
                mode, data = files[path]
                archive.writestr(info(name, mode, when), data, compresslevel=9)
    partial.replace(target)
    return target, f"{len(files)} files from {commit} ({version}), zlib {zlib.ZLIB_VERSION}"


def verify(path):
    """The problems of a companion zip; an empty list when it is as make writes it."""
    problems = []
    match = re.fullmatch(re.escape(NAME) + r"-(.+)\.zip", pathlib.Path(path).name)
    if not match or not VERSION_RE.fullmatch(match.group(1)):
        return [f"{pathlib.Path(path).name}: not named {NAME}-VERSION.zip"]
    top = f"{NAME}-{match.group(1)}/"
    with zipfile.ZipFile(path) as archive:
        items = archive.infolist()
        names = [i.filename for i in items]
        patterns = []
        if top + INCLUDE in names:
            patterns = [line.split("#", 1)[0].strip()
                        for line in archive.read(top + INCLUDE).decode().splitlines()]
            patterns = [p for p in patterns if p]
        if names != sorted(names):
            problems.append("entries are not sorted")
        if len(set(names)) != len(names):
            problems.append("an entry appears twice")
        times = {i.date_time for i in items}
        if len(times) != 1:
            problems.append(f"entries have {len(times)} different times, not one")
        for item in items:
            name = item.filename
            if not name.startswith(top):
                problems.append(f"{name}: outside {top}")
                continue
            rel = name[len(top):]
            mode = item.external_attr >> 16
            if name.endswith("/"):
                if mode != DIR_MODE:
                    problems.append(f"{name}: directory mode {oct(mode)}, not 0755")
                continue
            if mode not in (FILE_MODE, EXEC_MODE):
                problems.append(f"{name}: mode {oct(mode)}, not 0644 or 0755")
            if rel.startswith(".git/") or rel == ".git":
                problems.append(f"{name}: a git directory")
            if rel.startswith(EXCLUDED) and not any(fnmatch.fnmatchcase(rel, p) for p in patterns):
                problems.append(f"{name}: excluded, unless {INCLUDE} names it")
            if item.extra:
                problems.append(f"{name}: extra fields (they carry times and owners)")
        bad = archive.testzip()
        if bad:
            problems.append(f"{bad}: CRC does not match")
        if top + README not in names:
            problems.append(f"no {README} at the root")
        else:
            text = archive.read(top + README).decode()
            if "{{" in text:
                problems.append(f"{README}: a placeholder is left")
            if match.group(1) not in text:
                problems.append(f"{README}: does not name the version {match.group(1)}")
        for needed in ("CMakeLists.txt", "CMakePresets.json", "VERSION", "minidaq/", "exercises/"):
            if top + needed not in names:
                problems.append(f"{needed} is missing")
        if top + "VERSION" in names:
            version = archive.read(top + "VERSION").decode().strip()
            if version != match.group(1):
                problems.append(f"VERSION says {version}, the name {match.group(1)}")
    return problems


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    sub = parser.add_subparsers(dest="command", required=True)
    p_make = sub.add_parser("make", help="build the zip of a commit or tag")
    p_make.add_argument("repo")
    p_make.add_argument("ref")
    p_make.add_argument("out_dir")
    p_verify = sub.add_parser("verify", help="check a companion zip")
    p_verify.add_argument("zip")
    p_list = sub.add_parser("contents", help="list the paths the zip would hold")
    p_list.add_argument("repo")
    p_list.add_argument("ref")
    args = parser.parse_args(argv)
    try:
        if args.command == "make":
            target, summary = make(args.repo, args.ref, args.out_dir)
            print(f"{hashlib.sha256(target.read_bytes()).hexdigest()}  {target.name}")
            print(summary)
            return 0
        if args.command == "verify":
            problems = verify(args.zip)
            for problem in problems:
                print(f"companion zip: {problem}")
            if not problems:
                print(f"companion zip: {pathlib.Path(args.zip).name} is well formed")
            return 1 if problems else 0
        commit = git(args.repo, "rev-parse", "--verify", f"{args.ref}^{{commit}}").strip()
        entries = tree(args.repo, commit)
        paths, _ = selected(entries, include_patterns(args.repo, entries))
        print("\n".join([README] + paths))
        return 0
    except (Error, zipfile.BadZipFile, OSError) as err:
        print(f"companion_zip: {err}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
