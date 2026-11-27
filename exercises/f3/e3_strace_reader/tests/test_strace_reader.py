"""Acceptance tests of Exercise F3.3 on a recorded strace of minidaq_server.

The trace (tests/server.strace) is `strace -f -tt` of `minidaq_server --port 0 --no-auth` from
start to a SIGTERM two seconds later, on the book's machine, with the repository's path made
relative and a run of identical futex timeouts shortened."""
import pathlib
import unittest

import strace_reader as sr

TRACE = (pathlib.Path(__file__).parent / "server.strace").read_text().splitlines()
MAIN, WORKER, CONTROL = 28617, 28618, 28619


class Parse(unittest.TestCase):
    def test_complete_call(self):
        (c,) = sr.parse(['7 10:00:00.000001 close(3)          = 0'])
        self.assertEqual((c.pid, c.name, c.args, c.result, c.errno), (7, "close", "3", 0, None))

    def test_failed_call(self):
        (c,) = sr.parse(['7 10:00:00.000001 access("/etc/ld.so.preload", R_OK) = -1 ENOENT (No such file or directory)'])
        self.assertEqual((c.name, c.result, c.errno), ("access", -1, "ENOENT"))

    def test_unfinished_and_resumed_are_one_call(self):
        calls = sr.parse([
            '1 10:00:00.000001 socket(AF_INET, SOCK_STREAM, IPPROTO_IP <unfinished ...>',
            '2 10:00:00.000002 close(5)          = 0',
            '1 10:00:00.000003 <... socket resumed>) = 3',
        ])
        self.assertEqual([c.name for c in calls], ["close", "socket"])
        self.assertEqual(calls[1].result, 3)
        self.assertEqual(calls[1].pid, 1)

    def test_no_return(self):
        (c,) = sr.parse(['7 10:00:00.000001 exit_group(0)     = ?'])
        self.assertIsNone(c.result)


class OnTheServer(unittest.TestCase):
    calls = sr.parse(TRACE)

    def test_three_threads(self):
        self.assertEqual(sr.threads(TRACE), [MAIN, WORKER, CONTROL])

    def test_the_control_thread_polls_the_socket_and_the_eventfd(self):
        polls = [c for c in self.calls if c.name == "poll"]
        self.assertGreaterEqual(len(polls), 15)
        self.assertTrue(all(c.pid == CONTROL for c in polls))
        self.assertIn("{fd=3, events=POLLIN}, {fd=4, events=POLLIN}", polls[0].args)

    def test_descriptors(self):
        self.assertEqual(sr.descriptors(self.calls), {})  # both are closed before the exit
        before_exit = [c for c in self.calls if not (c.name == "close" and c.pid == MAIN and c.args in ("3", "4"))]
        fds = sr.descriptors(before_exit)
        self.assertEqual(fds[3], "socket")
        self.assertEqual(fds[4], "eventfd2")

    def test_failures(self):
        f = sr.failures(self.calls)
        self.assertIn(("access", "ENOENT"), f)
        self.assertIn(("futex", "ETIMEDOUT"), f)

    def test_counts(self):
        n = sr.counts(self.calls)
        self.assertEqual(n["listen"], 1)
        self.assertEqual(n["bind"], 1)
        self.assertEqual(n["eventfd2"], 1)

    def test_sigterm_is_taken_by_sigwait_in_the_main_thread(self):
        self.assertIn((MAIN, "SIGTERM"), sr.signals(TRACE))

    def test_everything_exits_with_zero(self):
        self.assertEqual(sr.exit_codes(TRACE), {MAIN: 0, WORKER: 0, CONTROL: 0})


if __name__ == "__main__":
    unittest.main()
