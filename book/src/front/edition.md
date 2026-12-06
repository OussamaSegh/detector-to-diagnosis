```{=latex}
\frontmatter
```

# About this edition {.unnumbered}

This is the **First Edition** of *Detector to Diagnosis* ({{date}}). It has fourteen Parts: the
foundations of C++ and Linux from zero (Part 0); modern, low-latency C++ (Part I); PET physics and
data acquisition (Part II); the medical device standards (Part III); testing and verification
(Part IV); hardware, embedded Linux and networking (Part V); calibration, corrections and
reconstruction (Part VI); scientific Python and the build (Part VII); the system end to end and
the first months on a team (Part VIII); the hospital, the team's workflow and AI-assisted coding
(Part IX); the time base, time of flight and long-term maintenance (Part X); the acquisition at scale, built with agents
(Part XI); parallel computing, GPUs and learned reconstruction (Part XII); and the engineer among
people (Part XIII). Three appendices close it: software architecture and design, the skills map,
and agent patterns and templates.

The whole book follows one system, MiniDAQ, the acquisition software of a teaching PET scanner,
developed as a regulated product. MiniDAQ has its own release history, which the chapters use as
their examples (a release record, a deviation, a maintenance branch, a breaking change and its
migration path): those version numbers belong to the software, not to the book. This edition
describes MiniDAQ {{version}}, on Ubuntu 26.04 with GCC 15, Clang 21 and OpenSSL 3.5. Every Part
has an audit exercise, marked (A), in which you review a change instead of writing one.

The companion zip (`detector-to-diagnosis-companion-X.Y.Z.zip`) contains MiniDAQ, every
exercise starter and solution, the Python analysis package and the complete regulatory file with
the release records of every MiniDAQ version, and its `COMPANION.md` says how to build and test it. The
companion repository holds the same files with their history and one git tag per chapter
(`ch00` is the empty starting point, then `f1` to `f7`, and `ch01`, `ch02` and so on, to `ch51`).
Every code listing in this book is included from that repository at build time, so every listing
is compiled and tested.

Hardware numbers in this book are typical values for a brain PET scanner and are marked
*assumption: confirm with team*. The copyright page says what the book is not a substitute
for.
