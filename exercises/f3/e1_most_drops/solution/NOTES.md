# Notes on the solution

**What the one-liner got wrong.** `$1` unquoted splits a directory name with a space into two
arguments. `grep -r` matches any file, including notes. `sort -t: -k3` splits at every colon,
and the file name may hold one. An empty directory produces an empty line and status 0, so a
script that calls it believes it worked. None of these shows on the author's directory.

**`set -euo pipefail`.** `-e` stops at the first failing command, `-u` makes an unset variable an
error instead of an empty string, and `pipefail` makes a pipeline fail if any stage fails, not
only the last. They do not make a script correct, but they turn many silent mistakes into a
stop with a message.

**Names are data.** A file name can hold spaces, newlines and almost any byte. `find -print0`
separates names with the one byte a name cannot contain, `\0`, and `read -d ''` splits on it.

**Exit status is the interface.** A script called by another script, a CI job or a service unit
is judged by its status: 0 means "here is the answer", anything else means "do not trust the
output". Messages go to standard error, so the output stays parseable.
