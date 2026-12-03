```{=latex}
\frontmatter
```

# About this edition {.unnumbered}

This is the **Third Edition**, **version {{version}}** ({{date}}), of *Detector to Diagnosis*.
The first edition was released Part by Part, each Part bumping the minor version, and version
1.0.0 was the complete, packaged book. The Second Edition, version 2.0.0, added Part X and
moved MiniDAQ to interfaces that broke compatibility with the first edition's. The Third
Edition, version 3.0.0, is the last: it adds the foundations from zero (Part 0), the
acquisition at scale built with agents (Part XI), parallel computing and GPUs (Part XII), the
engineer among people (Part XIII) and two appendices, and it moves MiniDAQ to interfaces that break compatibility again. The version
of this file is printed on the title page and in every output file name.

| Part | Chapters | Version | Status |
|--------------------------|-----------|------|------|
| I. Modern, low-latency C++ | 1 to 7 | 0.1.0 | complete |
| II. PET physics and data acquisition | 8 to 12 | 0.2.0 | complete |
| III. Medical device software standards | 13 to 17 | 0.3.0 | complete |
| IV. Testing, verification and quality | 18 to 21 | 0.4.0 | complete |
| V. Hardware, embedded Linux and networking | 22 to 25 | 0.5.0 | complete |
| VI. Calibration, corrections and reconstruction | 26 to 30 | 0.6.0 | complete |
| VII. Scientific Python and the build | 31 to 32 | 0.7.0 | complete |
| VIII. MiniDAQ 1.0 and the work after it | 33 to 34 | 0.8.0 | complete |
| IX. Beyond the acquisition: the hospital, the team and the tools | 35 to 37 | 0.9.0 | complete |
| Appendix A. Software architecture and design | | 0.9.0 | complete |
| The first edition, complete and packaged | 1 to 37, Appendix A | 1.0.0 | complete |
| X. Time, flight and the years after release | 38 to 40 | 2.0.0 | complete |
| The Second Edition | 1 to 40, Appendix A | 2.0.0 | complete |
| 0. Foundations | F1 to F7 | 3.0.0 | complete |
| XI. The acquisition at scale, built with agents | 41 to 45 | 3.0.0 | complete |
| XII. Parallel computing, GPUs and learned reconstruction | 46 to 49 | 3.0.0 | complete |
| XIII. The engineer among people | 50 to 51 | 3.0.0 | complete |
| Appendices B and C. The skills map; agent patterns and templates | | 3.0.0 | complete |
| The Third Edition | F1 to F7, 1 to 51, Appendices A to C | 3.0.0 | complete |

**For readers of the first edition.** What changed between 1.0.0 and 2.0.0, in the order of the
releases (the CHANGELOG of the companion repository lists every change):

- **1.1.0** gave the book a new interior: page design, figures and the thumb tabs.
- **1.2.0** checked every listing, figure and cross-reference with new tools, and added the web
  edition, one page per chapter.
- **1.3.0** added time markers to the front-end boards' data (register map 1.2) and signed run
  records, calibration tables and reports.
- **2.0.0** is the breaking release. C++23 is the baseline (GCC 13, Clang 18): with GCC,
  `minidaq::Expected` is now `std::expected` itself, and the first edition's shim remains only for
  Clang 18, whose standard library hides `std::expected`. The shipped server is built without the
  simulator and refuses simulated data. The control API moves to major version 3 and the acquisition
  configuration to schema 2 (3.1 and 2.1 at this release), with renamed fields: a 1.x configuration
  or a 2.x request is refused with a message that names `docs/migration-2.0.md`, and
  `tools/migrate_config.py` converts a configuration. Every listing, exercise and solution uses the
  new interfaces. Part X adds Chapter 38, on clock distribution and a monitor of the scanner's time
  base, Chapter 39, time of flight in the reconstruction, and Chapter 40, the maintenance of a
  released product, with MiniDAQ's own history from 1.0 to 2.0 as its example.

**For readers of the second edition.** What changed between 2.0.0 and 3.0.0:

- **2.1.0 to 2.3.0** added the fourth exercise of Chapters 26 to 40, the agent gate and the agent
  files under document control, several readout nodes in the simulator, the latency judged
  against the previous release, and the illustrations and photos.
- **3.0.0** is the second breaking release. The platform is Ubuntu 26.04 (GCC 15, Clang 21,
  OpenSSL 3.5), so `minidaq::Expected` is `std::expected` with both compilers and the shim is
  gone. The control API moves to major version 4, with pushed events; the acquisition
  configuration to schema 3, with a required topology of readout nodes; and the list-mode format
  to MDQ-L2, whose records name each single's readout node (MDQ-L1 files are still read). A 2.x
  configuration or request is refused with a message that names `docs/migration-3.0.md`, and
  `tools/migrate_config.py` converts a configuration. Part 0 teaches C++, Linux, concurrency,
  design patterns and data structures from zero for a reader who has not used them. Part XI
  builds the largest change MiniDAQ has had, readout over several PCs and the loss of one of
  them, the way the work is now done: specified precisely, built with an agent, reviewed and
  verified as code nobody on the team wrote, with the team's own agent tooling under the quality
  system. Part XII parallelizes the reconstruction on the CPU and the GPU and ends with learned
  reconstruction. Part XIII turns to the people around the code: writing and speaking for
  physicists, clinicians, quality and regulatory specialists and leads, and working in a small
  regulated team, from estimates and reviews to disagreement and the way toward technical lead. Every Part has an audit exercise, marked (A), in which the reader reviews a
  change instead of writing one.

The companion zip (`detector-to-diagnosis-companion-X.Y.Z.zip`) contains MiniDAQ, every
exercise starter and solution, the Python analysis package and the complete regulatory file with
the release records of every version, and its `COMPANION.md` says how to build and test it. The
companion repository holds the same files with their history and one git tag per chapter
(`ch00` is the empty starting point, then `f1` to `f7`, and `ch01`, `ch02` and so on, to `ch51`).
Every code listing in this book is included from that repository at build time, so every listing
is compiled and tested.

Hardware numbers in this book are typical values for a brain PET scanner and are marked
*assumption: confirm with team*. The copyright page says what the book is not a substitute
for.
