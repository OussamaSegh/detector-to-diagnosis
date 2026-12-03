```{=latex}
\setcounter{chapter}{2}
\renewcommand{\thechapter}{F\arabic{chapter}}
\renewcommand{\theHchapter}{F\arabic{chapter}}
```

# Linux for the C++ engineer: the shell and the toolchain {#chf3}

::: box-why
A scanner's acquisition computer runs Linux, and so do its build servers, its test benches and
most of the tools you will use every day. You will build there, read logs there, find out why a
service did not start, why a program cannot find its library, and what a process is doing when it
seems to do nothing. None of that is C++, and all of it decides how quickly you get to the C++
problem. This chapter is the working knowledge of the shell, the system and the toolchain that the
rest of the book assumes.
:::

**A day in the life.** The nightly release job of a test bench fails, and the next morning the
bench's home directory is empty. The job's log shows nothing unusual until the line
`rm -rf ./*`. A change the week before had added a cleaning step, `rm -rf ./$STAGE/*`, and
the job that night ran without `STAGE` set. The shell did exactly what it was told: an empty
variable is an empty string, and `./` followed by `/*` is the current directory. One line of
`set -u` and one `${STAGE:?}` would have stopped it. You will audit that change in Exercise F3.4,
after learning how the shell turns a line of text into a command.

## Learning objectives {.unnumbered}

After this chapter you can:

1. Work in the shell with files, permissions, pipes, redirection and variables, and write a
   script that is safe on unexpected input.
2. Find your way around a Linux system: packages, the file system hierarchy, `/proc` and `/sys`,
   services under `systemd` and their logs, users and groups.
3. Explain what the compiler driver runs, what object files, static libraries and shared
   libraries are, and diagnose a missing symbol or library with `nm`, `ldd`, `readelf` and
   `objdump`.
4. Observe a running program with `ps`, `top`, `/proc`, `strace`, `lsof` and core dumps.

## Prerequisites and estimated time {.unnumbered}

A Linux machine or virtual machine set up as *How to use this book* describes, and Chapter F1's
compilation model. Reading: about 4 hours, best done at a terminal. Exercises: 3 to 4 hours.
Reading MiniDAQ: 45 minutes.

## The shell

### The intuition

The shell is a program that reads a line, splits it into words, expands what it finds in them,
and runs the result. Every surprise a beginner meets in the shell comes from that middle step:
the line you typed is not the command that runs. Learn what the shell does to a line, and you can
predict what it will run.

### Files, directories and permissions

Everything starts at the root, `/`. A path that starts with `/` is absolute; any other is
relative to the **working directory** (`pwd` prints it, `cd` changes it). `ls -l` lists a
directory with the details:

```text
$ ls -l build/debug/minidaq/apps/minidaq_server packaging/minidaq.env
-rwxr-xr-x 1 dev dev 5309400 Nov 27 15:02 build/debug/minidaq/apps/minidaq_server
-rw-r--r-- 1 dev dev     608 Nov 24 09:12 packaging/minidaq.env
```

The first column is the type (`-` a file, `d` a directory, `l` a link) and three groups of
permissions, for the owner, the group and everyone else: `r` read, `w` write, `x` execute (for a
directory: enter it). `chmod 0750 dir` sets them as three octal digits (owner rwx, group r-x,
others none); `chown` changes the owner. A process may do what the permissions of its user and
groups allow, and the user `root` may do anything, which is why services should not run as root.

The commands you will use every day: `cp`, `mv`, `rm`, `mkdir -p`, `ln -s` (a symbolic link),
`cat`, `less`, `head`, `tail -f` (follow a growing log), `du -sh` and `df -h` (disk use), `file`
(what kind of file is this?).

### Finding your way without a search engine

Three habits make the terminal less of a memory test.

- **Ask the tool.** `man grep` opens the manual page of a command (`/word` searches in it, `q`
  leaves), and `grep --help` prints the short form. `man 2 open` is the system call and `man 3
  printf` the library function: the number is the manual's section, which is what `open(2)` means
  when a text cites it. `apropos socket` lists the pages that mention a word.
- **Let the shell type.** The Tab key completes a command, a file name or, with the completion
  package installed, a `git` branch or a `systemctl` unit. Press it twice to see the choices. A
  name that does not complete does not exist where you think it does, which is useful to know
  before pressing Enter.
- **Use the history.** The up arrow walks back through earlier commands, Ctrl-R searches them as
  you type, and `!!` stands for the previous command (`sudo !!` repeats it as root).
  `history | grep cmake` finds the line you used last week.

Four key presses control a running command. Ctrl-C sends it `SIGINT`, which ends most programs.
Ctrl-D ends the input of a program that is reading the terminal, and logs you out of a shell that
is waiting for a command. Ctrl-Z suspends the command and returns to the prompt; `fg` continues it
in the foreground and `bg` in the background. A command ended with `&` starts in the background,
`jobs` lists what the shell has started, and `kill %1` ends the first of them.

### Reading permissions

Take the line `-rwxr-x--- 1 minidaq daq 5309400 Nov 27 15:02 minidaq_server` apart. After the
type character come three groups of three: `rwx` for the owner (`minidaq`), `r-x` for the group
(`daq`), `---` for everyone else. Each group is one octal digit, with read worth 4, write 2 and
execute 1: `rwx` is 7, `r-x` is 5, `---` is 0, so this file's mode is `0750`. The kernel checks
them in order and stops at the first that applies: the owner gets the first group even if the
second would allow more.

For a directory the letters mean something else. `r` lists the names in it, `w` creates, renames
and deletes entries, and `x` lets a process pass through it to reach what is inside. Two
consequences surprise everyone once. Deleting a file needs write permission on its *directory*,
not on the file, so a read-only file in a directory you may write to can be removed. And a file
that everyone may read is still unreachable if any directory on the path to it lacks `x` for
you. When "Permission denied" makes no sense, check every directory of the path with
`namei -l /var/lib/minidaq/runs/0042.mdql`, which prints the permissions of each step.

A new file gets its mode from the program that creates it, less the bits in the process's
**umask**: with the usual umask of `022`, a file asked for as `0666` is created `0644`. A service
that writes patient-related data sets a stricter one (`UMask=0027` in its unit file), so that
nothing it creates is readable by other users.

### Pipes and redirection

Every process starts with three open files: standard input (descriptor 0), standard output (1)
and standard error (2). The shell connects them:

```text
$ ./minidaq_sim --seconds 1 > singles.bin        # stdout to a file (> replaces, >> appends)
$ ./tool 2> errors.log                           # stderr to a file
$ ./tool > all.log 2>&1                          # both, in that order
$ grep -c "dropped" run.log                      # count matching lines
$ journalctl -u minidaq | grep -i error | tail -n 20
```

A **pipe** `|` connects one program's standard output to the next one's standard input, and the
programs run at the same time. Small tools combined with pipes are the Unix way of working: `grep`
selects lines, `sed` edits them, `cut` and `awk` take fields, `sort` and `uniq -c` count, `wc -l`
counts lines, `xargs` turns lines into arguments, and `find` walks directories:

```text
$ find measurements -name '*.run.json' -newer VERSION | xargs grep -l '"fault"'
```

### A pipeline, built one stage at a time

Nobody writes a five-stage pipeline in one go. Build it from the left, look at the output after
each stage, and add the next. The question: which three boards dropped the most packets in
tonight's log? The log has lines like these among thousands of others:

```text
2026-11-27T02:14:07 link board=12 dropped=3 reason=sequence_gap
2026-11-27T02:14:09 link board=4 dropped=1 reason=sequence_gap
```

```text
$ grep ' dropped=' run.log | head -n 2            # 1. only the lines that matter
2026-11-27T02:14:07 link board=12 dropped=3 reason=sequence_gap
2026-11-27T02:14:09 link board=4 dropped=1 reason=sequence_gap
$ grep ' dropped=' run.log | awk '{print $3, $4}' | head -n 2     # 2. only the two fields
board=12 dropped=3
board=4 dropped=1
$ grep ' dropped=' run.log | awk '{print $3, $4}' | tr -d 'a-z=' | head -n 2   # 3. numbers
12 3
4 1
$ grep ' dropped=' run.log | awk '{print $3, $4}' | tr -d 'a-z=' \
    | awk '{sum[$1] += $2} END {for (b in sum) print sum[b], b}' \
    | sort -rn | head -n 3                        # 4. add up per board, largest first
41 12
9 7
2 4
```

`awk` splits each line into fields at spaces (`$1`, `$2`...) and runs its program once per line;
the last stage keeps a sum per board in an array and prints the array at the end. `sort -rn` sorts
numerically, largest first. `head` after each trial stage keeps the screen readable and ends the
pipeline early.

Two cautions belong to this way of working. A pipeline like this answers a question once, at a
terminal; when the same question comes back every week, or its answer goes into a record, it
becomes a script or a Python program with tests, as Exercise F3.1's does. And a pipeline counts
what its first `grep` lets through: if the log's format changes, the answer becomes "no drops"
without any error. Check the first stage's line count against what you expect before you trust
the last stage's answer.

### How the shell reads a line

The shell processes a line in a fixed order: it splits it into words at unquoted spaces, then
expands each word (variables `$x`, command substitution `$(...)`, arithmetic `$((...))`, the `~`),
then splits the *results* of unquoted expansions again at spaces, then expands globs (`*`, `?`,
`[...]`) against file names. The second split and the glob expansion are the traps:

```text
$ dir="night shift"
$ ls $dir          # two arguments: "night" and "shift"
$ ls "$dir"        # one argument: "night shift"
$ STAGE=
$ echo rm -rf ./$STAGE/*     # rm -rf .//bin .//build .//src ... every file here
```

Double quotes stop the split and the glob but allow `$` expansions; single quotes stop
everything. **Quote every variable**, `"$x"`, unless you want it split, and you almost never do.
The book's scripts quote every expansion for this reason.

### Variables and the environment

`x=5` sets a shell variable (no spaces around `=`); `export x` puts it in the **environment**,
the list of `NAME=value` strings every program inherits from the process that starts it.
Programs read it with `getenv`; MiniDAQ's service reads its site settings that way from
`/etc/minidaq/minidaq.env`. `env` prints the environment, and `NAME=value command` sets a
variable for one command only. `PATH` is the list of directories the shell searches for a command
name; `which g++` shows which one it found.

### Exit status, conditions and loops

Every command ends with an **exit status**, a number from 0 to 255: 0 means success and anything
else a failure. `$?` holds the status of the last command, and the shell's control flow is built
on it. `if` does not test a boolean; it runs a command and looks at its status.

```bash
if grep -q '"state": "fault"' "$record"; then     # -q: no output, only the status
  echo "faulted: $record" >&2
fi
cmake --build --preset debug && ctest --preset debug   # the second only if the first succeeded
mkdir "$out" || { echo "cannot create $out" >&2; exit 1; }   # the block only on failure
```

`[[ ... ]]` is a command too, one that succeeds when its condition holds: `[[ -f "$f" ]]` (a
regular file exists), `[[ -d "$d" ]]` (a directory), `[[ -z "$x" ]]` (an empty string),
`[[ "$a" == "$b" ]]` (equal strings), `[[ "$n" -gt 3 ]]` (numbers: `-eq`, `-ne`, `-lt`, `-le`,
`-gt`, `-ge`). A loop over files uses a glob, never the output of `ls`:

```bash
shopt -s nullglob                       # no match gives no iterations, not the pattern itself
for record in "$dir"/*.run.json; do
  [[ -s "$record" ]] || continue        # skip empty files
  check_record "$record" || failed=$((failed + 1))
done
```

Three expansions guard against the empty variable of this chapter's opening story. `"${STAGE:?}"`
stops the script with a message when `STAGE` is unset or empty. `"${OUT:-build/out}"` uses a
default instead. And `"${1:?usage: $0 DIRECTORY}"` does both jobs for an argument: it names what
is missing.

A script that creates temporary files removes them on every way out with a `trap`, the shell's
form of a destructor:

```bash
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT              # runs when the script ends, for any reason
```

Functions keep a script readable: `check_record() { local path="$1"; ...; }` takes its arguments
as `$1`, `$2`, returns a status with `return`, and should declare its variables `local`, because
every other variable in a shell script is global.

Know where the shell stops being the right tool. Arithmetic on anything but small integers, data
with structure (JSON, CSV with quoted fields), more than about fifty lines, or logic that needs a
test: write it in Python. MiniDAQ's `tools/` directory follows that rule; its shell scripts start
programs and its Python programs make decisions.

### A script that is safe

A script is a file of shell commands with a first line that names the interpreter. By default the
shell carries on after a failed command, treats an unset variable as an empty string and judges a
pipeline by its last command only. Three options change that, and every script in this book starts
with them:

```{.bash include="exercises/f3/e1_most_drops/solution/most_drops.sh" snippet="script"}
```

`set -e` stops at the first command that fails, `set -u` makes an unset variable an error, and
`set -o pipefail` makes a pipeline fail when any of its commands fails. `set -e` has exemptions
worth knowing: a command that fails in the condition of `if` or `while`, in a list before `&&` or
`||`, or after `!` does not stop the script, and neither does a failure inside a function called
from such a place. It is a safety net, not a substitute for checking the commands that matter.
Beyond those: check the arguments and say how to use the script, send messages to standard error and results to
standard output, return a non-zero exit status on any failure (the caller decides from it), and
never parse `ls`. `find -print0` with `read -d ''` handles every possible file name, including
ones with spaces or newlines. Run `shellcheck` on every script you write; it finds most of these
mistakes by itself.

::: box-mistakes
- An unquoted variable in a path, especially in `rm`, `cp` or `mv`.
- `cd somewhere` without checking it worked, followed by a destructive command.
- `for f in $(ls)`, or `for f in $(cat list)`: both split names at spaces.
- A script that prints "ERROR" and exits with status 0.
:::

## Packages and the system

### Packages and the file system hierarchy

Ubuntu installs software as **packages** with `apt`: `apt install g++ cmake ninja-build`,
`apt list --installed`, `apt show <package>`; `dpkg -L <package>` lists the files a package
installed, and `dpkg -S <file>` says which package installed a file. Where things go follows a
convention, the Filesystem Hierarchy Standard:

| Directory | What is there | In MiniDAQ |
|-------------------|------------------------------------------------|--------------------------------------------|
| `/usr/bin`, `/usr/lib` | Programs and libraries from packages | The compilers, OpenSSL |
| `/usr/local` | Software installed by hand on this machine | Nothing: packages or `/opt` only |
| `/opt/<name>` | A self-contained application | `/opt/minidaq/current`, a link to a slot |
| `/etc` | Configuration, edited by administrators | `/etc/minidaq/minidaq.env`, the TLS files |
| `/var/lib/<name>` | State a service keeps between runs | Audit log, crash reports, the data root of the runs (`--data-root`) |
| `/var/log` | Logs that are files | Most logs go to the journal instead |
| `/run`, `/tmp` | Files that disappear at reboot | The service's runtime directory |
| `/proc`, `/sys` | The kernel's view of processes and devices | Chapter 22's device files and counters |

`/proc` and `/sys` are not on disk: the kernel produces their contents when you read them.
`/proc/cpuinfo` describes the processors, `/proc/meminfo` the memory, `/proc/<pid>/` one process,
and `/sys/class/net/<if>/statistics/` a network interface's counters, which Chapter 23 reads.

### Services: systemd and the journal

A **service** is a program that `systemd`, the first process of the system, starts and supervises
from a **unit file**. You will use five commands constantly:

```text
$ systemctl status minidaq          # running? since when? the last log lines
$ sudo systemctl restart minidaq
$ systemctl cat minidaq             # the unit file as systemd sees it
$ journalctl -u minidaq -b          # the service's log since the last boot
$ journalctl -u minidaq -f          # follow it
```

A program that runs as a service writes its messages to standard output or standard error, and
systemd puts them in the **journal**, with a timestamp, the service's name and its process id.
No log files to rotate, and `journalctl` filters by unit, time or priority. The unit also says
how to restart a failed service, how long a start or a stop may take, and what the process may do.

A unit file is short enough to read whole. A minimal one for a server (a comment is a line of
its own; systemd does not accept one after a value):

```ini
[Unit]
Description=Example acquisition server
# Start after the network is up.
After=network-online.target
Wants=network-online.target

[Service]
# Not root. The environment file holds NAME=value lines, kept out of the unit.
User=daq
EnvironmentFile=/etc/example/server.env
ExecStart=/opt/example/bin/server --port ${PORT}
# Start again after a crash, not after a clean stop.
Restart=on-failure
RestartSec=2s
# A stop sends SIGTERM, then SIGKILL after 30 s.
TimeoutStopSec=30s

[Install]
# "enable" means: start at boot.
WantedBy=multi-user.target
```

`systemctl start` runs `ExecStart` as the user `daq` with the environment from the file.
`systemctl stop` sends `SIGTERM` and waits up to `TimeoutStopSec` before it sends `SIGKILL`, which
is the time a server has to finish a run cleanly (Chapter F4 writes that shutdown). `enable`
makes the unit start at boot and `disable` undoes it; neither starts or stops it now. After
editing a unit file, `systemctl daemon-reload` makes systemd read it again, and forgetting that
is the usual reason a change "does nothing".

When a service fails to start, the status has three things to read, in this order: the line
`Active:` (failed, and since when), the line `Process:` with the exit status or the signal, and
the last lines of the journal below them. An exit status of 203 means that systemd could not
execute the file in `ExecStart` at all (a wrong path, a missing execute permission), and 217 that
the `User=` does not exist: neither comes from the program, so its own log is empty.

### Users, groups and `sudo`

Each process runs as a user and a set of groups, and the permissions of every file it touches
are checked against them. `id` prints yours. `sudo command` runs one command as root, after
checking `/etc/sudoers`. A service gets its own user (MiniDAQ's is `minidaq`, created by
`packaging/sysusers/minidaq.conf`) so that a flaw in it gives an attacker that user's rights and
nothing more. Device files are opened through group membership: a udev rule
(`packaging/udev/90-minidaq-feb.rules`) gives the `minidaq` group access to the front-end boards'
register windows, so the service needs no root to reach them. Chapter 17 treats least privilege
as a security control, and the service's unit file applies it line by line.

## The toolchain

### What `g++` runs

`g++` is a **driver**: it runs other programs. `g++ -v` shows them. For one source file, the driver
runs the compiler proper, `cc1plus`, which preprocesses and compiles C++ into assembly; then the
assembler `as`, which turns the assembly into an object file; and for a program, the linker `ld`
(through `collect2`), which joins the object files and libraries into an executable. Each step
can be stopped early: `-E` writes the preprocessed source, `-S` the assembly, `-c` the object file.

An object file and an executable are in **ELF** format, sections of code and data with a symbol
table. Four tools read them:

| Tool | Question it answers | Example |
|--------------|-------------------------------------------------|----------------------------------------|
| `nm -C` | Which symbols does this file define (T) and use (U)? | `nm -C calib.cpp.o` |
| `objdump -d` | What machine code did the compiler produce? | `objdump -dC --no-show-raw-insn f.o` |
| `readelf` | What is in the ELF headers and sections? | `readelf -d calibrate` (dynamic section) |
| `ldd` | Which shared libraries will this program load, from where? | `ldd calibrate` |

### The four steps, by hand

It is worth doing once what the driver does every time. Take a file with one function and one
call to a function defined elsewhere:

```cpp
// gain.cpp
#include "gain.hpp"                    // declares: double gain_for(int channel);
#define NOMINAL 511.0
double calibrated(int channel, double raw) { return raw * gain_for(channel) / NOMINAL; }
```

```text
$ g++ -std=c++23 -E -P gain.cpp                 # 1. preprocess: includes pasted, macros replaced
double gain_for(int channel);
double calibrated(int channel, double raw) { return raw * gain_for(channel) / 511.0; }
$ g++ -std=c++23 -O2 -S gain.cpp && grep -E 'call|div' gain.s     # 2. compile to assembly
	call	_Z8gain_fori@PLT
	divsd	.LC0(%rip), %xmm0
$ g++ -std=c++23 -O2 -c gain.cpp && nm -C gain.o     # 3. assemble: an object file
0000000000000000 r .LC0
0000000000000000 T calibrated(int, double)
                 U gain_for(int)
$ g++ gain.o -o calib                                # 4. link: fails, and says why
/usr/bin/ld: .../Scrt1.o: in function `_start':
(.text+0x1b): undefined reference to `main'
/usr/bin/ld: gain.o: in function `calibrated(int, double)':
gain.cpp:(.text+0xf): undefined reference to `gain_for(int)'
```

Each step's output explains an error message you will meet. After step 1 the macro is gone: the
compiler proper never sees the name `NOMINAL`, which is why a macro has no type and no scope and,
without extra options, cannot be inspected in a debugger. In step 2 the function has a **mangled**
name, `_Z8gain_fori`, which encodes its parameter types so that overloads get different symbols;
`nm -C` and `c++filt` turn it back. Step 3's symbol table says what this file *offers* (`T`,
defined in the text section) and what it *needs* (`U`, undefined); `.LC0` is the constant 511.0,
in a read-only section. And step 4 is the linker matching every `U` with a `T` from another object
file or library. "Undefined reference" means that no file on the command line offered the symbol;
"multiple definition" means that two did. Both are link errors, not compile errors: the compiler
was satisfied by the declaration and never saw the other files.

One more rule saves an afternoon. The linker reads its arguments from left to right and takes
from a static library only the object files that resolve a symbol *already* missing. So a
library must come after the files that use it: `g++ main.o -lcalib` works and `g++ -lcalib
main.o` reports undefined references to functions that are in the library. CMake orders the line
for you from the targets' dependencies, which is one reason to state them (Chapter 32).

### Static and shared libraries

A **static library** (`libcalib.a`) is an archive of object files. The linker copies the object
files a program needs into the executable, and the library is not needed at run time. A **shared
library** (`libcalib.so`) is linked at run time: the executable records that it needs the
library, and the dynamic loader (`ld-linux-x86-64.so.2`) finds it, maps it into memory and
resolves the symbols when the program starts. Many programs share one copy in memory, and an
update of the library reaches them all without relinking, which is also the risk: the program now
depends on a file outside itself.

```text
$ ldd calibrate
	linux-vdso.so.1
	libcalib.so => build/libcalib.so
	libc.so.6 => /lib/x86_64-linux-gnu/libc.so.6
	/lib64/ld-linux-x86-64.so.2
$ readelf -d calibrate | grep -E 'NEEDED|RUNPATH'
 0x0000000000000001 (NEEDED)             Shared library: [libcalib.so]
 0x0000000000000001 (NEEDED)             Shared library: [libc.so.6]
 0x000000000000001d (RUNPATH)            Library runpath: [build]
```

The loader searches for each `NEEDED` library first in `LD_LIBRARY_PATH`, then in the
executable's **run path** (`RUNPATH`, written by the linker; CMake sets it to the build
directory and rewrites it on install), then in the cache of `ldconfig` and the system
directories (`ld.so(8)` gives the whole order, with the older `RPATH`, which comes first). "error while
loading shared libraries: libcalib.so: cannot open shared object file" means that search failed;
`ldd` shows which library and where it looked.

### Symbols, visibility and the missing symbol

The most common link error of a shared library is the one of Exercise F3.2. A library is built
from some of its source files but not all, and since a shared library may have undefined symbols
(another library might provide them at load time), the library links. The error appears only when
a program is linked against it:

```text
/usr/bin/ld: libcalib.so: undefined reference to `gain_for(int)'
```

`nm -C` on the object files finds the file that uses `gain_for` (`U`) and shows that none defines
it (`T`). The second lesson of the exercise is what a shared library **exports**. By default,
every function with external linkage is visible to every program that loads the library, and
everything visible becomes part of the library's interface: someone will call it. Compiling with
`-fvisibility=hidden` and marking the interface explicitly keeps the internals internal:

```{.cmake include="exercises/f3/e2_shared_library/solution/CMakeLists.txt" snippet="lib"}
```

```text
$ nm -DC --defined-only libcalib.so
00000000000010f9 T calib_energy(int)
```

MiniDAQ links its own code statically into its programs and uses shared libraries only for the
system's libraries (the C and C++ runtimes, OpenSSL). Chapter 32 explains why, and how CMake
builds and installs both kinds.

### Sanitizers and warnings are compiler options

The sanitizers that Chapters 1, 2 and 3 rely on are not separate tools. They are options of the
compiler and the linker, which add checking code to the program: `-fsanitize=address,undefined`
for memory errors and undefined behavior, `-fsanitize=thread` for data races. The instrumented
program runs slower (about twice for AddressSanitizer, five to fifteen times for ThreadSanitizer)
and reports the first error it sees with a stack trace. Warnings are options too: `-Wall -Wextra
-Wpedantic -Wconversion -Werror` is a contract that the build enforces. MiniDAQ's presets name
these combinations, so `cmake --preset asan-ubsan` is all you type.

::: box-mistakes
- Fixing "cannot open shared object file" with a global `LD_LIBRARY_PATH` in a login script. It
  hides the problem on your machine and nowhere else.
- Exporting every symbol of a shared library and later discovering that a customer's program
  calls an internal function.
- Mixing object files compiled with different `-std=` or ABI-changing flags in one program.
:::

## Looking at a running program

### Processes and `/proc`

`ps aux` lists every process: its user, process id (PID), CPU and memory use and command line.
`ps -eLf` lists threads too, and `pgrep -a minidaq` finds processes by name. `top` (or `htop`)
shows them live; in `top`, `H` toggles threads and `1` shows each CPU. Everything `ps` knows comes
from `/proc/<pid>/`:

| File | What it holds |
|-------------------------|----------------------------------------------------------|
| `cmdline`, `environ` | The arguments and environment, separated by `\0` |
| `status` | State, threads, memory (VmRSS), signal masks (SigBlk) |
| `fd/` | One link per open file descriptor, to the file or socket |
| `maps` | Every memory mapping: the executable, libraries, heap, stacks |
| `task/<tid>/` | The same, per thread |

`lsof -p <pid>` lists the open files and sockets of a process in a readable form, and `ss -ltnp`
lists the listening TCP sockets with their processes: the first two commands to run when a
service says "address already in use".

### `strace`: the conversation with the kernel

A program does nothing outside its own memory without asking the kernel, through a **system
call**: open a file, read a socket, start a thread, sleep. `strace` prints each system call a
process makes, with its arguments and its result. It is the fastest way to answer "what is it
doing?" for a program you did not write and cannot rebuild. Here is the start of `minidaq_server`,
traced with `strace -f -tt` (follow threads, print times), shortened:

```text
28617 rt_sigaction(SIGSEGV, {sa_handler=0x559fd9d2984b, ...}, NULL, 8) = 0
28617 rt_sigprocmask(SIG_BLOCK, [INT TERM], NULL, 8) = 0
28617 socket(AF_INET, SOCK_STREAM|SOCK_CLOEXEC|SOCK_NONBLOCK, IPPROTO_IP) = 3
28617 bind(3, {sa_family=AF_INET, sin_port=htons(0), sin_addr=inet_addr("127.0.0.1")}, 16) = 0
28617 listen(3, 8) = 0
28617 eventfd2(0, EFD_CLOEXEC|EFD_NONBLOCK) = 4
28617 clone3({flags=CLONE_VM|CLONE_FS|CLONE_FILES|CLONE_SIGHAND|CLONE_THREAD|...}, 88) = 28619
28617 write(1, "minidaq_server: control API on 1"..., 90) = 90
28617 rt_sigtimedwait([INT TERM],  <unfinished ...>
28619 poll([{fd=3, events=POLLIN}, {fd=4, events=POLLIN}], 2, 100) = 0 (Timeout)
```

Read it as a story. The main thread installs a crash handler, blocks SIGINT and SIGTERM *before*
starting any thread, so that every thread inherits the mask and only one place receives them.
It creates the listening socket (descriptor 3) and an `eventfd` (descriptor 4), starts the control
thread (`clone3` returns its thread id), prints its banner and waits for a signal. The control
thread polls both descriptors, waking every 100 ms. When SIGTERM arrives, the trace shows the main
thread receiving it in `rt_sigtimedwait` and writing 8 bytes to descriptor 4, which wakes the
control thread at once instead of after its timeout. Chapter F4 explains each of these calls, and
Exercise F3.3 reads the whole recorded trace with a program.

Useful options: `-e trace=network` (or `file`, `process`, `signal`) to show one family of calls,
`-p <pid>` to attach to a running process, `-c` to count calls and time instead of printing them,
`-o file` to write the trace to a file. `strace` slows the traced program considerably; never
leave it attached to an acquisition. `ltrace` does the same for calls into shared libraries.

### Core dumps

When a program dies of a fatal signal (a segmentation fault, an abort), the kernel can write a
**core dump**, an image of its memory, that a debugger opens after the fact. On Ubuntu,
`systemd-coredump` collects them when it is installed: `coredumpctl list` shows the crashes and
`coredumpctl gdb <pid>` opens one in `gdb`. Elsewhere, `ulimit -c unlimited` in the shell allows a
core file and `/proc/sys/kernel/core_pattern` says where it goes. Chapter 21 uses core dumps and
MiniDAQ's own crash report to find where the server hung.

### Working on a machine that is somewhere else

The acquisition computer of a scanner is in a cabinet, and you reach it over the network.
`ssh daq@scanner-07` opens a shell there, after checking your key (`ssh-keygen` makes a key
pair; the public half goes into `~/.ssh/authorized_keys` on the remote machine, and the private
half never leaves yours). `scp file daq@scanner-07:/tmp/` copies a file, and `rsync -av
dir/ daq@scanner-07:dir/` copies a directory and sends only what changed.

A command started over `ssh` dies when the connection drops, which on a hospital network it
will. Start long work inside `tmux`: `tmux new -s soak` opens a session, Ctrl-B then D detaches
from it, and `tmux attach -t soak` comes back to it the next morning from another connection,
with the output still there. A service does not need this, since systemd owns it; a four-hour
measurement started by hand does.

On a medical device every one of these sessions is an access to the system that somebody is
answerable for. Expect named accounts instead of a shared one, keys instead of passwords, a log
of who connected, and a rule about what may be copied off the machine. Ask before you copy a
data file to your laptop "to have a look": it may hold patient data (Chapter 12).

::: box-askteam
How are core dumps collected on your scanner's acquisition computer, and who may read them? A
core dump holds everything that was in the process's memory, which can include patient data and
keys: on a medical device it is sensitive data, with a retention rule.
:::

## Worked example: the service that does not start

A colleague installs a new build on a bench, and the service fails. Here is the order of
questions, and the command that answers each:

1. *Did it start at all, and how did it end?* `systemctl status minidaq` shows `failed`, the exit
   status `1/FAILURE` and the last log lines.
2. *What did it say?* `journalctl -u minidaq -b -n 50` shows
   `minidaq_server: error while loading shared libraries: libssl.so.3: cannot open shared object
   file`. The program never ran: the loader failed.
3. *Which library, and where was it looked for?* `ldd /opt/minidaq/current/bin/minidaq_server`
   shows `libssl.so.3 => not found`.
4. *Which package provides it?* `apt-file search libssl.so.3` (or `dpkg -S` on a machine that has
   it) names `libssl3t64`. The bench's image lacked the package; the build's SBOM (Chapter 7)
   lists it as a dependency, and the installation check should have caught it.

Had the loader succeeded and the program failed, the next steps would be `strace -f -o trace.txt`
on a manual start, a search of the trace for `= -1 E` (each failed system call, with its error
name: `ENOENT` a missing file, `EACCES` a permission, `EADDRINUSE` a port in use), and `ss -ltnp`
or `ls -l` on what the failed call named. Most "it does not start" problems end within these five
commands, before any debugger.

## Exercises {.unnumbered}

**Exercise F3.1 (E): The run with the most dropped blocks.** *Goal:* turn a one-liner that works
on its author's directory into a script that works on every directory: names with spaces,
summaries without the line, numbers compared as numbers, an empty directory and a missing
argument reported with an exit status. *Starter:* `exercises/f3/e1_most_drops/`.
*Acceptance:* `tests/test_most_drops.py` runs the script on eight directory layouts. *Time:* 45
minutes.

**Exercise F3.2 (M): A shared library, built, loaded and fixed.** *Goal:* fix the link error of a
shared library from the linker's message and `nm`, then make the library export only its
interface. *Starter:* `exercises/f3/e2_shared_library/`. *Acceptance:*
`tests/test_shared_library.py` builds the project, runs the program, checks `ldd` and requires
that `nm -D` lists `calib_energy` and not `gain_for`. *Time:* 45 minutes.

**Exercise F3.3 (M): An strace of the server, read line by line.** *Goal:* read a recorded
`strace -f` of `minidaq_server` by eye, then write a reader that answers the same questions for
any trace: calls, failures, threads, signals, exit codes and open descriptors. *Starter:*
`exercises/f3/e3_strace_reader/`. *Acceptance:* `tests/test_strace_reader.py` checks the parser
and its answers on the recorded trace. *Time:* 90 minutes.

**Exercise F3.4 (A): A release script that deletes the wrong directory.** *Goal:* audit a
recorded change that adds `rm -rf ./$STAGE/*` to a release script, write the findings in
`REVIEW.md` and fix the script. *Starter:* `exercises/f3/e4_audit_rm_empty/` (`CHANGE.md` holds
the change). *Acceptance:* `tests/test_stage_release.py`, in scratch directories, checks that an
empty, unset or climbing `STAGE` deletes nothing, that names with spaces and hidden leftovers are
handled, and that a missing file fails the release. *Time:* 45 minutes.

## Reading MiniDAQ {.unnumbered}

1. **`packaging/systemd/minidaq.service`.** Read the unit from top to bottom, with `man
   systemd.service` and `man systemd.exec` at hand. Which lines say how the service is restarted,
   and when systemd gives up? Which user does it run as, and which line keeps it from gaining
   privileges later? Make a list of the `Protect...` and `Restrict...` lines and say, for each,
   what an attacker who took over the process could no longer do. Why is `RestrictRealtime` *not*
   set? (The comment says; Chapter 4 explains.)
2. **`CMakePresets.json`.** List the configure presets and, for each, the compiler, the build
   type and the options it adds. Which preset builds what ships? Which preset would you use to
   find a data race, and which to find a use after free?
3. **`packaging/`.** Follow one installed file from the repository to the machine: the
   `sysusers` file creates the user, the `udev` rule gives its group the devices, the `sysctl`
   file sets the kernel's limits, and `minidaq.env` holds the site settings the unit reads. What
   would break if the `sysusers` file were missing?

Then read Chapter 4's introduction on scheduling, and Chapter 21's section on core dumps.

## Check yourself {.unnumbered}

1. What do the nine letters of `rwxr-x---` mean, and which octal number sets them?
2. Why does `ls $dir` fail on a directory named `night shift`, and what is the fix?
3. What do `set -e`, `set -u` and `set -o pipefail` each change?
4. Where does a program that runs as a systemd service write its log, and how do you read it?
5. Why does MiniDAQ's service run as its own user, and how does it reach the device files?
6. What programs does `g++ main.cpp -o main` run, in order?
7. What is the difference between a static and a shared library, at link time and at run time?
8. A program fails with "cannot open shared object file". Which two commands do you run first?
9. Why should a shared library hide everything except its interface?
10. Where would you look to see which files a running process has open?
11. In the strace of the server, why does the main thread block SIGINT and SIGTERM before it
    starts any thread?
12. Why is a core dump sensitive data on a medical device?
13. What is the octal mode of `-rw-r-----`, and which permission deletes a file?
14. What does `if` test in a shell script, and what do `&&` and `||` do with it?
15. What do `"${STAGE:?}"` and `trap '...' EXIT` each protect against?
16. What do `T` and `U` mean in the output of `nm`, and which step reports an undefined reference?
17. Why does a library come after the object files that use it on the link line?
18. After editing a unit file, what must you run before `systemctl restart`, and what does exit
    status 203 tell you?

## Summary {.unnumbered}

- The shell splits, expands, splits again and globs before it runs a command. Quote every
  variable, start every script with `set -euo pipefail`, and treat names as data.
- Small tools connected by pipes, and exit statuses that tell the truth, are how Unix programs
  are combined.
- Packages go under `/usr`, configuration under `/etc`, state under `/var/lib`, an application
  under `/opt`. `/proc` and `/sys` are the kernel's live view. Services run under systemd, log to
  the journal and run as their own user.
- `g++` drives the preprocessor and compiler, the assembler and the linker. `nm`, `objdump`,
  `readelf` and `ldd` answer most questions about what was built and what it needs.
- A shared library is found at run time by its run path and the loader's search; export only its
  interface.
- `ps`, `/proc`, `lsof`, `ss` and `strace` show what a running program is doing; a core dump shows
  where it died.

## Further reading {.unnumbered}

- William Shotts, *The Linux Command Line*, 2nd edition, No Starch Press, 2019, and free at
  <https://linuxcommand.org/tlcl.php>. The shell from the beginning.
- The GNU Bash manual, "Shell Expansions",
  <https://www.gnu.org/software/bash/manual/bash.html#Shell-Expansions>, and ShellCheck,
  <https://www.shellcheck.net>.
- Brian Ward, *How Linux Works*, 3rd edition, No Starch Press, 2021. The system under the shell:
  boot, systemd, devices, the file system hierarchy.
- John R. Levine, *Linkers and Loaders*, Morgan Kaufmann, 1999, and Ulrich Drepper, "How To Write
  Shared Libraries", 2011, <https://www.akkadia.org/drepper/dsohowto.pdf>.
- The manual pages: `bash(1)`, `systemd.service(5)`, `systemd.exec(5)`, `journalctl(1)`,
  `ld.so(8)`, `strace(1)`, `proc(5)`.

```{=latex}
\setcounter{chapter}{0}
\renewcommand{\thechapter}{\arabic{chapter}}
\renewcommand{\theHchapter}{\arabic{chapter}}
```
