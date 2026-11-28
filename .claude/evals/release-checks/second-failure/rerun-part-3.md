# Rerun of part 3

The system test `stp.recovery` failed once: the server's port was still held by the previous
test's server, which a slow machine had not yet ended (the same code as release 2.3.0, where
it passed). Investigated by the software lead; the failure is the machine's, so part 3 runs
again once (SDP section 8).
