```{=latex}
\setcounter{chapter}{2}
\renewcommand{\thechapter}{F\arabic{chapter}}
\renewcommand{\theHchapter}{F\arabic{chapter}}
```

# Linux for the C++ engineer: the shell and the toolchain {#chf3}

::: box-why
A scanner's acquisition computer, its build servers and its test benches run Linux, and there you
find out why a service did not start or what a stuck process is doing. One night a bench's release
job ran a new cleaning step, `rm -rf ./$STAGE/*`, with `STAGE` unset, and the shell ran
`rm -rf ./*`: an empty variable is an empty string. By morning the home directory was empty. One
`set -u` and one `${STAGE:?}` would have stopped it. You will audit that change in Exercise F3.4.
:::

**Before you start.** A Linux machine or virtual machine set up as *How to use this book* describes,
and Chapter F1's compilation model. Reading: about 4 hours, best done at a terminal. Exercises: 3 to
4 hours. Reading MiniDAQ: 45 minutes.

## The shell

The shell reads a line, splits it into words, expands what it finds in them, and runs the result.
Every beginner's surprise comes from that middle step: the line you typed is not the command that
runs.

### Files, directories and permissions

Everything starts at the root, `/`. A path that starts with `/` is absolute; any other is
relative to the **working directory** (`pwd` prints it, `cd` changes it). `ls -l` lists a
directory with the details:

```text
$ ls -l build/debug/minidaq/apps/minidaq_server packaging/minidaq.env
-rwxr-xr-x 1 dev dev 5309400 Nov 27 15:02 build/debug/minidaq/apps/minidaq_server
-rw-r--r-- 1 dev dev     249 Nov 24 09:12 packaging/minidaq.env
```

The first column is the type (`-` a file, `d` a directory, `l` a link) and the permissions, read
below. `chmod 0750 dir` sets them and `chown` changes the owner. `root` may do anything, which is
why services should not run as root.

The commands you will use every day: `cp`, `mv`, `rm`, `mkdir -p`, `ln -s` (a symbolic link),
`cat`, `less`, `head`, `tail -f` (follow a growing log), `du -sh` and `df -h` (disk use), `file`
(what kind of file is this?).

### Finding your way without a search engine

Three habits make the terminal less of a memory test:

- **Ask the tool.** `man grep` opens the manual page (`/word` searches, `q` leaves). `man 2 open`
  is the system call and `man 3 printf` the library function, as in `open(2)`. `apropos socket`
  lists the pages that mention a word.
- **Let the shell type.** Tab completes a command, a file name, a `git` branch or a `systemctl`
  unit. A name that does not complete does not exist where you think it does.
- **Use the history.** Ctrl-R searches earlier commands, and `!!` is the previous one (`sudo !!`).

Ctrl-C sends `SIGINT`, which ends most programs. Ctrl-D ends a program's terminal input. Ctrl-Z
suspends the command; `fg` and `bg` continue it in the foreground or background. A command ended
with `&` starts in the background, `jobs` lists them, and `kill %1` ends the first.

### Reading permissions

Take the line `-rwxr-x--- 1 minidaq daq 5309400 Nov 27 15:02 minidaq_server` apart. After the
type come three groups: `rwx` for the owner (`minidaq`), `r-x` for the group (`daq`), `---` for
everyone else. Each group is one octal digit, with read 4, write 2 and execute 1, so this mode is
`0750`. The kernel uses the first group that applies, even if a later one would allow more.

For a directory, `r` lists the names, `w` creates, renames and deletes entries, and `x` lets a
process pass through. So deleting a file needs write permission on its *directory*, and a
world-readable file is unreachable if any directory on its path lacks `x`. When "Permission
denied" makes no sense, `namei -l /var/lib/minidaq/runs/0042.mdql` prints each step's permissions.

A new file gets the mode its creator asks for, less the process's **umask**: with the usual `022`,
`0666` becomes `0644`. A service that writes patient-related data sets `UMask=0027` in its unit
file, so other users can read nothing it creates.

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

A **pipe** `|` connects one program's standard output to the next one's standard input, and both
run at once. `grep` selects lines, `sed` edits them, `cut` and `awk` take fields, `sort` and
`uniq -c` count, `xargs` turns lines into arguments, and `find` walks directories:

```text
$ find measurements -name '*.run.json' -newer VERSION | xargs grep -l '"fault"'
```

### A pipeline, built one stage at a time

Build a pipeline from the left, look at the output after each stage, and add the next. Which three
boards dropped the most packets in tonight's log? Among thousands of other lines, it has these:

```text
2026-11-27T02:14:07 link board=12 dropped=3 reason=sequence_gap
2026-11-27T02:14:09 link board=4 dropped=1 reason=sequence_gap
```

Each stage of the pipeline below adds one step, numbered in its comment:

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

`awk` splits each line into fields (`$1`, `$2`...) and runs its program once per line; the last
stage keeps a sum per board. `sort -rn` sorts numerically, largest first.

Two cautions. A question that comes back every week, or whose answer goes into a record, becomes
a script or a Python program with tests (Exercise F3.1). And a pipeline counts what its first
`grep` lets through: if the log format changes, the answer silently becomes "no drops". Check the
first stage's line count.

### How the shell reads a line

The shell processes a line in a fixed order:

1. Split it into words at unquoted spaces.
2. Expand each word: variables `$x`, command substitution `$(...)`, arithmetic `$((...))`, `~`.
3. Split the *results* of unquoted expansions again at spaces.
4. Expand globs (`*`, `?`, `[...]`) against file names.

Steps 3 and 4 are the traps:

```text
$ dir="night shift"
$ ls $dir          # two arguments: "night" and "shift"
$ ls "$dir"        # one argument: "night shift"
$ STAGE=
$ echo rm -rf ./$STAGE/*     # rm -rf .//bin .//build .//src ... every file here
```

Double quotes stop the split and the glob but allow `$` expansions; single quotes stop
everything. **Quote every variable**, `"$x"`, unless you want it split, which is almost never.

### Variables and the environment

`x=5` sets a shell variable (no spaces around `=`). `export x` puts it in the **environment**,
the `NAME=value` strings every program inherits and reads with `getenv`. `NAME=value command` sets
a variable for one command. `PATH` lists the directories searched for a command; `which g++` shows
which one was found.

### Exit status, conditions and loops

Every command ends with an **exit status** from 0 to 255: 0 is success, anything else a failure.
`if` runs a command and looks at its status.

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

Three expansions guard against the opening story's empty variable. `"${STAGE:?}"` stops the
script when `STAGE` is unset or empty. `"${OUT:-build/out}"` uses a default instead.
`"${1:?usage: $0 DIRECTORY}"` stops and names the missing argument.

A script that creates temporary files removes them on every way out with a `trap`, the shell's
form of a destructor:

```bash
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT              # runs when the script ends, except by SIGKILL
```

A function, `check_record() { local path="$1"; ...; }`, declares its variables `local`, because
every other variable is global.

Know where the shell stops. For structured data (JSON, quoted CSV), more than about fifty lines,
or logic that needs a test, write Python. In MiniDAQ's `tools/`, shell scripts start programs and
Python programs make decisions.

### A script that is safe

By default the shell carries on after a failed command, treats an unset variable as empty, and
judges a pipeline by its last command. Every script in this book starts by changing that:

```{.bash include="exercises/f3/e1_most_drops/solution/most_drops.sh" snippet="script"}
```

`set -e` stops at the first failed command, `set -u` makes an unset variable an error, and
`set -o pipefail` fails a pipeline when any command in it fails. `set -e` has exemptions. A failure
in an `if` or `while` condition, before `&&` or `||`, after `!`, or in a function called from such a
place does not stop the script. So still check the commands that matter. Beyond
those, check the arguments, send messages to standard error and results to standard output, exit
non-zero on any failure, and never parse `ls` (`find -print0` with `read -d ''` handles every
name). Run `shellcheck` on every script.

::: box-mistakes
- `cd somewhere` without checking it worked, followed by a destructive command.
- `for f in $(cat list)`: it splits names at spaces.
:::

## Packages and the system

### Packages and the file system hierarchy

Ubuntu installs software as **packages** with `apt` (`apt install g++ cmake ninja-build`,
`apt show <package>`). `dpkg -L <package>` lists a package's files, and `dpkg -S <file>` names the
package that installed a file. Where things go follows the Filesystem Hierarchy Standard:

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

`/proc` and `/sys` are not on disk: the kernel produces their contents when you read them
(`/proc/cpuinfo`, `/proc/<pid>/`, `/sys/class/net/<if>/statistics/`).

### Services: systemd and the journal

A **service** is a program that `systemd`, the system's first process, starts and supervises
from a **unit file**. Five commands come up constantly:

```text
$ systemctl status minidaq          # running? since when? the last log lines
$ sudo systemctl restart minidaq
$ systemctl cat minidaq             # the unit file as systemd sees it
$ journalctl -u minidaq -b          # the service's log since the last boot
$ journalctl -u minidaq -f          # follow it
```

A service writes its messages to standard output or error, and systemd puts them in the
**journal** with a timestamp, the service name and the process id; `journalctl` filters them.

A minimal unit file for a server (a comment is a line of its own; systemd accepts none after a
value):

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
`systemctl stop` sends `SIGTERM` and waits up to `TimeoutStopSec` before `SIGKILL`: the time a
server has to finish a run cleanly (Chapter F4). `enable` makes the unit start at boot but does
not start it. After editing a unit file, run `systemctl daemon-reload`; forgetting it is the usual
reason a change "does nothing".

When a service fails to start, read the `Active:` line, then the `Process:` line with the exit
status, then the journal. Status 203 means systemd could not execute `ExecStart` (a wrong path, no
execute permission), and 217 that the `User=` does not exist. Neither comes from the program, so
its own log is empty.

### Users, groups and `sudo`

Each process runs as a user and a set of groups (`id` prints yours). `sudo command` runs one
command as root. A service gets its own user (MiniDAQ's `minidaq`, created by
`packaging/sysusers/minidaq.conf`), so a flaw in it gives an attacker that user's rights and
nothing more. A udev rule (`packaging/udev/90-minidaq-feb.rules`) gives the `minidaq` group the
front-end boards' register windows, so the service needs no root (Chapters 22 and 25).

## The toolchain

### What `g++` runs

`g++` is a **driver** (`g++ -v` shows what it runs). `cc1plus` preprocesses and compiles C++ into
assembly, `as` turns that into an object file, and the linker `ld` joins object files and
libraries into an executable. `-E`, `-S` and `-c` stop after each of the first three steps.
Object files and executables are in **ELF** format, which four tools read:

| Tool | Question it answers | Example |
|--------------|-------------------------------------------------|----------------------------------------|
| `nm -C` | Which symbols does this file define (T) and use (U)? | `nm -C calib.cpp.o` |
| `objdump -d` | What machine code did the compiler produce? | `objdump -dC --no-show-raw-insn f.o` |
| `readelf` | What is in the ELF headers and sections? | `readelf -d calibrate` (dynamic section) |
| `ldd` | Which shared libraries will this program load, from where? | `ldd calibrate` |

### The four steps, by hand

Do once by hand what the driver does every time, on a file with one function and one call to a
function defined elsewhere:

```cpp
// gain.cpp
#include "gain.hpp"                    // declares: double gain_for(int channel);
#define NOMINAL 511.0
double calibrated(int channel, double raw) { return raw * gain_for(channel) / NOMINAL; }
```

Run the four steps by hand, one command each:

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

After step 1 the macro is gone: the compiler never sees `NOMINAL`, so a macro has no type, no
scope and no presence in a debugger. In step 2 the function has its **mangled** name,
`_Z8gain_fori` (`c++filt` turns it back). Step 3 shows what the file *offers* (`T`) and *needs*
(`U`); `.LC0` is the constant 511.0. Step 4 is the linking of Chapter F1.

The linker reads its arguments left to right, and takes from a static library only the object
files that resolve a symbol *already* missing. So a library comes after the files that use it:
`g++ main.o -lcalib` works, and `g++ -lcalib main.o` reports undefined references. CMake orders
the line from the targets' dependencies (Chapter 32).

### Static and shared libraries

A **static library** (`libcalib.a`) is an archive of object files; the linker copies the ones a
program needs into the executable. A **shared library** (`libcalib.so`) is linked at run time: the
dynamic loader (`ld-linux-x86-64.so.2`) finds it, maps it and resolves the symbols at start-up.
An update reaches every program without relinking. That is also the risk: the program depends on
a file outside itself.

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

The loader searches for each `NEEDED` library in `LD_LIBRARY_PATH`, then the executable's **run
path** (`RUNPATH`, which CMake sets), then the `ldconfig` cache and the system directories
(`ld.so(8)` adds the older `RPATH`). "cannot open shared object file" means that search failed;
`ldd` shows which library.

### Symbols, visibility and the missing symbol

The most common link error of a shared library is Exercise F3.2's: a library built from some of
its source files but not all. A shared library may have undefined symbols, so it links; the error
appears only when a program links against it:

```text
/usr/bin/ld: libcalib.so: undefined reference to `gain_for(int)'
```

`nm -C` on the object files finds the file that uses `gain_for` (`U`) and shows that none defines
it (`T`). The second lesson is what a shared library **exports**. By default every function with
external linkage is visible, and everything visible becomes interface: someone will call it.
`-fvisibility=hidden` and an explicitly marked interface keep the internals internal:

```{.cmake include="exercises/f3/e2_shared_library/solution/CMakeLists.txt" snippet="lib"}
```

Only the marked function is left in the library's dynamic symbol table:

```text
$ nm -DC --defined-only libcalib.so
00000000000010f9 T calib_energy(int)
```

MiniDAQ links its own code statically and uses shared libraries only for the system's (the C and
C++ runtimes, OpenSSL).

### Sanitizers and warnings are compiler options

The sanitizers of Chapters 1 to 3 are compiler options: `-fsanitize=address,undefined` for memory
errors and undefined behavior, `-fsanitize=thread` for data races. The program runs slower (about
twice for AddressSanitizer, five to fifteen times for ThreadSanitizer). Warnings are options too.
MiniDAQ's presets name these combinations, so you type `cmake --preset asan-ubsan`.

::: box-mistakes
- Fixing "cannot open shared object file" with a global `LD_LIBRARY_PATH` in a login script. It
  hides the problem on your machine and nowhere else.
- Mixing object files compiled with different `-std=` or ABI-changing flags in one program.
:::

## Looking at a running program

### Processes and `/proc`

`ps aux` lists every process with its user, process id (PID), CPU and memory use. `ps -eLf` adds
threads, and `pgrep -a minidaq` finds processes by name. `top` or `htop` shows them live. Everything
`ps` knows comes from `/proc/<pid>/`:

| File | What it holds |
|-------------------------|----------------------------------------------------------|
| `cmdline`, `environ` | The arguments and environment, separated by `\0` |
| `status` | State, threads, memory (VmRSS), signal masks (SigBlk) |
| `fd/` | One link per open file descriptor, to the file or socket |
| `maps` | Every memory mapping: the executable, libraries, heap, stacks |
| `task/<tid>/` | The same, per thread |

`lsof -p <pid>` lists a process's open files and sockets, and `ss -ltnp` the listening TCP sockets
with their processes. Run both when a service says "address already in use".

### `strace`: the conversation with the kernel

A program does nothing outside its own memory without a **system call**: open a file, read a
socket, start a thread, sleep. `strace` prints each one with its arguments and result, the fastest
answer to "what is it doing?". The start of `minidaq_server` under `strace -f -tt` (follow
threads, print times), shortened (`ltrace` does the same for library calls):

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

Read it as a story. The main thread installs a crash handler and blocks SIGINT and SIGTERM
*before* starting any thread, so every thread inherits the mask and only one place receives them.
It creates the listening socket (descriptor 3) and an `eventfd` (descriptor 4), starts the control
thread (`clone3` returns its id), prints its banner and waits for a signal. The control thread
polls both descriptors every 100 ms. When SIGTERM arrives, the main thread receives it in
`rt_sigtimedwait` and writes 8 bytes to descriptor 4, which wakes the control thread at once.
Chapter F4 explains each call, and Exercise F3.3 reads the whole trace with a program.

Useful options: `-e trace=network` (or `file`, `process`, `signal`), `-p <pid>` to attach, `-c` to
count calls and time, `-o file`. `strace` slows the program considerably; never leave it attached
to an acquisition.

### Core dumps

When a program dies of a fatal signal, the kernel can write a **core dump**, an image of its memory,
for a debugger. Ubuntu's default collector is Apport. With the `systemd-coredump` package installed
instead, `coredumpctl list` shows the crashes and `coredumpctl gdb <pid>` opens one in `gdb`.
Chapter 21 uses core dumps to find where the server crashed.

### Working on a machine that is somewhere else

A scanner's acquisition computer is in a cabinet, reached over the network. `ssh daq@scanner-07`
opens a shell there after checking your key; `ssh-keygen` makes the pair, and the private half
never leaves your machine. `rsync -av dir/ daq@scanner-07:dir/` copies only what changed.

A command started over `ssh` dies when the connection drops. Start long work inside `tmux`:
`tmux new -s soak` opens a session, Ctrl-B then D detaches, and `tmux attach -t soak` reattaches the
next morning, output intact.

On a medical device, every session is an access somebody answers for: named accounts, keys, a log
of who connected. Ask before you copy a data file to your laptop: it may hold patient data
(Chapter 12).

::: box-askteam
How are core dumps collected on your scanner's acquisition computer, and who may read them? A
core dump holds everything that was in the process's memory, which can include patient data and
keys: on a medical device it is sensitive data, with a retention rule.
:::

## Worked example: the service that does not start

A colleague installs a new build on a bench, and the service fails. Ask the questions in the box,
in order.

::: {.box-steps #steps-f3 title="On the job: find why a service does not start"}
1. *Did it start at all, and how did it end?* Run `systemctl status minidaq`. It shows `failed`,
   the exit status 127 and the last log lines.
2. *What did it say?* `journalctl -u minidaq -b -n 50` shows
   `minidaq_server: error while loading shared libraries: libssl.so.3: cannot open shared object file`.
   The program never ran: the loader failed.
3. *Which library, and where was it looked for?* `ldd /opt/minidaq/current/bin/minidaq_server`
   shows `libssl.so.3 => not found`.
4. *Which package provides it?* `apt-file search libssl.so.3` (or `dpkg -S` on a machine that has
   it) names `libssl3t64`. The bench's image lacked the package. The build's SBOM (Chapter 7)
   lists it as a dependency, and the installation check should have caught it.
:::

Had the program itself failed, the next step is `strace -f -o trace.txt` on a manual start. Search
the trace for `= -1 E`, each failed system call with its error: `ENOENT` a missing file, `EACCES`
a permission, `EADDRINUSE` a port in use. Most "it does not start" problems end there.

## Exercises {.unnumbered}

**Exercise F3.1 (E): The run with the most dropped blocks.** *Goal:* turn a one-liner that works on
its author's directory into a script that works on every directory. It must handle names with spaces
and summaries without the line, and compare numbers as numbers. It must report an empty directory
and a missing argument with an exit status. *Time:* 45 minutes. Files:
`exercises/f3/e1_most_drops/`.

**Exercise F3.2 (M): A shared library, built, loaded and fixed.** *Goal:* fix the link error of a
shared library from the linker's message and `nm`, then make the library export only its interface.
*Time:* 45 minutes. Files:
`exercises/f3/e2_shared_library/`.

**Exercise F3.3 (M): An strace of the server, read line by line.** *Goal:* read a recorded
`strace -f` of `minidaq_server` by eye, then write a reader that answers the same questions for any
trace: calls, failures, threads, signals, exit codes and open descriptors. *Time:* 90 minutes.
Files: `exercises/f3/e3_strace_reader/`.

**Exercise F3.4 (A): A release script that deletes the wrong directory.** *Goal:* audit a recorded
change that adds `rm -rf ./$STAGE/*` to a release script, write the findings in `REVIEW.md` and fix
the script. *Time:* 45 minutes. Files:
`exercises/f3/e4_audit_rm_empty/`.

## Reading MiniDAQ {.unnumbered}

1. **`packaging/systemd/minidaq.service`.** Read the unit with `man systemd.service` and
   `man systemd.exec` at hand. Which lines say how the service is restarted, and when systemd
   gives up? Which user does it run as, and which line keeps it from gaining privileges? For each
   `Protect...` and `Restrict...` line, say what an attacker who took over the process could no
   longer do. Why is `RestrictRealtime` *not* set? (The comment says; Chapter 4 explains.)
2. **`CMakePresets.json`.** List the configure presets and, for each, the compiler, the build
   type and the options it adds. Which preset builds what ships? Which preset would you use to
   find a data race, and which to find a use after free?
3. **`packaging/`.** Follow one installed file from the repository to the machine. The
   `sysusers` file creates the user, and the `udev` rule gives its group the devices. The
   `sysctl` file sets the kernel's limits, and `minidaq.env` holds the site settings the unit
   reads. What
   would break if the `sysusers` file were missing?

Then read Chapter 4's introduction on scheduling, and Chapter 21's section on core dumps.

## Summary {.unnumbered}

- The shell splits, expands, splits again and globs before it runs a command. Quote every
  variable and start every script with `set -euo pipefail`.
- Configuration lives under `/etc`, state under `/var/lib`, an application under `/opt`. Services
  run under systemd, log to the journal and run as their own user.
- `nm`, `objdump`, `readelf` and `ldd` answer most questions about what was built and what it
  needs.
- A shared library is found at run time by the loader's search; export only its interface.
- `ps`, `/proc`, `lsof`, `ss` and `strace` show what a running program is doing; a core dump shows
  where it died.

## Further reading {.unnumbered}

- William Shotts, *The Linux Command Line*, 3rd edition, No Starch Press, 2026, with a free
  edition at <https://linuxcommand.org/tlcl.php>. The shell from the beginning.
- The GNU Bash manual, "Shell Expansions",
  <https://www.gnu.org/software/bash/manual/bash.html#Shell-Expansions>, and ShellCheck,
  <https://www.shellcheck.net>.
- Brian Ward, *How Linux Works*, 3rd edition, No Starch Press, 2021. The system under the shell:
  boot, systemd, devices, the file system hierarchy.
- John R. Levine, *Linkers and Loaders*, Morgan Kaufmann, 1999, and Ulrich Drepper, "How To Write
  Shared Libraries", 2011, <https://www.akkadia.org/drepper/dsohowto.pdf>.

