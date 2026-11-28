"""Exercise F3.3, starter: read the output of `strace -f -tt` and answer questions about it.

Each line is "PID HH:MM:SS.micro text". The text is a complete call, `name(args) = result`,
possibly followed by an error name and its description; or the first half of a call that another
thread interrupted, ending in "<unfinished ...>", whose second half comes later on a line of the
same pid starting "<... name resumed>"; or a signal, "--- SIGTERM {...} ---"; or an exit,
"+++ exited with 0 +++". Write every function below; tests/test_strace_reader.py says exactly
what each must return on the recorded trace of minidaq_server, tests/server.strace.
"""
import collections
import dataclasses


@dataclasses.dataclass
class Call:
    pid: int
    time: str
    name: str
    args: str
    result: int | None  # None when strace prints "?" (the call did not return normally)
    errno: str | None   # "ENOENT" and so on, when the call failed


def parse(lines):
    """The system calls of a trace, in the order they finished, an unfinished call joined with
    its resumed half. TODO"""
    return []


def counts(calls):
    """How many times each system call was made. TODO"""
    return collections.Counter()


def failures(calls):
    """(name, errno) of every call that returned -1. TODO"""
    return []


def threads(lines):
    """The process and thread ids that appear in the trace, sorted. TODO"""
    return []


def signals(lines):
    """(pid, signal) of every signal delivered: strace's "--- SIG..." lines, and
    rt_sigtimedwait() calls that returned a signal. TODO"""
    return []


def exit_codes(lines):
    """pid -> exit status, from "+++ exited with N +++". TODO"""
    return {}


def descriptors(calls):
    """fd -> the call that created it (open, openat, socket, eventfd2, accept4, timerfd_create,
    signalfd4, epoll_create1, memfd_create), for calls that succeeded; a successful close()
    removes it. TODO"""
    return {}
