# The recorded change: "Write each block of the list-mode file with one call"

This change was written for the book, as a coding assistant would propose it, and is frozen
here. Review it as
you would review a colleague's change, then fix it.

## Specification given to the assistant

> Add `write_all(fd, data)`, used by the list-mode sink to write one block of coincidences to its
> file, a pipe or a socket. It returns 0 when all of `data` was written, or the `errno` of the
> failure. A block that is not written completely must never be reported as written: the sink
> acknowledges a block only after `write_all` returned 0. The function takes the write call as a
> parameter, so that tests can inject failures.

## Transcript (excerpt)

> **Assistant:** I added `write_all` in `write_all.hpp`. On Linux, `write(2)` to a regular file
> always writes the whole buffer, so one call is enough, and errors are returned as `errno`. I
> tested it by writing a 70 kB block to a file in `/tmp` and reading it back: identical. The unit
> tests pass.

## The patch

```diff
+inline int write_all(int fd, std::span<const std::byte> data, const WriteFn& write_fn = ::write) {
+  const ::ssize_t n = write_fn(fd, data.data(), data.size());
+  if (n < 0) return errno;
+  return 0;
+}
```

The whole file is `starter/write_all.hpp`.
