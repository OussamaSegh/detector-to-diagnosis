"""Exercise F3.3, solution: read the output of `strace -f -tt` and answer questions about it."""
import collections
import dataclasses
import re

# [snippet:parse]
# "PID HH:MM:SS.micro rest-of-line", as `strace -f -tt` writes it.
LINE = re.compile(r"(\d+)\s+(\d\d:\d\d:\d\d\.\d+)\s+(.*)")
# A complete call: name(args) = result [ERRNO (text)] [(note)]
CALL = re.compile(r"(\w+)\((.*)\)\s+=\s+(-?\d+|\?|0x[0-9a-f]+)(?:\s+(E[A-Z_]+))?.*")
UNFINISHED = re.compile(r"(\w+)\((.*)\s<unfinished \.\.\.>")
RESUMED = re.compile(r"<\.\.\. (\w+) resumed>(.*)")
SIGNAL = re.compile(r"--- (SIG\w+) ")
EXIT = re.compile(r"\+\+\+ exited with (\d+) \+\+\+")


@dataclasses.dataclass
class Call:
    pid: int
    time: str
    name: str
    args: str
    result: int | None  # None when strace prints "?" (the call did not return normally)
    errno: str | None   # "ENOENT" and so on, when the call failed


def _result(text):
    if text == "?":
        return None
    return int(text, 16) if text.startswith("0x") else int(text)


def parse(lines):
    """The system calls of a trace, in the order they finished. A call that another thread
    interrupted ("<unfinished ...>") is joined with its "<... resumed>" line."""
    pending = {}  # pid -> (time, name, first part of the arguments)
    calls = []
    for raw in lines:
        m = LINE.fullmatch(raw.rstrip("\n"))
        if not m:
            continue
        pid, time, rest = int(m.group(1)), m.group(2), m.group(3)
        if u := UNFINISHED.fullmatch(rest):
            pending[pid] = (time, u.group(1), u.group(2))
            continue
        if r := RESUMED.fullmatch(rest):
            if pid not in pending:
                continue  # the trace started in the middle of this call
            time, name, head = pending.pop(pid)
            rest = f"{name}({head}{r.group(2)}"
        if c := CALL.fullmatch(rest):
            calls.append(Call(pid, time, c.group(1), c.group(2), _result(c.group(3)), c.group(4)))
    return calls
# [/snippet:parse]


def counts(calls):
    """How many times each system call was made."""
    return collections.Counter(c.name for c in calls)


def failures(calls):
    """(name, errno) of every call that returned -1."""
    return [(c.name, c.errno) for c in calls if c.result == -1]


def threads(lines):
    """The process and thread ids that appear in the trace, sorted."""
    return sorted({int(m.group(1)) for line in lines if (m := LINE.fullmatch(line.rstrip("\n")))})


def signals(lines):
    """(pid, signal) of every signal delivered, from strace's "--- SIG..." lines and from
    rt_sigtimedwait() calls that returned one."""
    out = []
    for line in lines:
        m = LINE.fullmatch(line.rstrip("\n"))
        if not m:
            continue
        if s := SIGNAL.match(m.group(3)):
            out.append((int(m.group(1)), s.group(1)))
    for c in parse(lines):
        if c.name == "rt_sigtimedwait" and c.result is not None and c.result > 0:
            if s := re.search(r"si_signo=(SIG\w+)", c.args):
                out.append((c.pid, s.group(1)))
    return out


def exit_codes(lines):
    """pid -> exit status, from strace's "+++ exited with N +++" lines."""
    out = {}
    for line in lines:
        m = LINE.fullmatch(line.rstrip("\n"))
        if m and (e := EXIT.fullmatch(m.group(3))):
            out[int(m.group(1))] = int(e.group(1))
    return out


def descriptors(calls):
    """fd -> the call that created it (open, openat, socket, eventfd2, accept4, pipe2 not
    included), for calls that succeeded; a later close() removes it."""
    makers = {"open", "openat", "socket", "eventfd2", "accept", "accept4", "timerfd_create",
              "signalfd4", "epoll_create1", "memfd_create"}
    fds = {}
    for c in calls:
        if c.name in makers and c.result is not None and c.result >= 0:
            fds[c.result] = c.name
        elif c.name == "close" and c.result == 0:
            fds.pop(int(c.args.split(",")[0]), None)
    return fds
