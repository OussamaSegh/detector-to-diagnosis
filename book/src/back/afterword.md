# Afterword: where to go from here {.unnumbered #afterword}

The book began with one event leaving a decay and ends with a team that specifies, verifies and
records work that an agent may have written. MiniDAQ went the same way: from an empty repository
to a system read by several PCs, with its requirements, its risk file, its release records and
more than a hundred problem reports, each with its evaluation and what was done about it. If you
did the milestones, that file is yours as much as the code is.

**What you can do now.** Appendix B names nine skills and where each was trained. In short:
you can say what must be true of a change before it exists, as a requirement and a test that a
wrong change fails. You can judge code you did not write, with tests, mutants and measurements
instead of an impression. You can decide an interface before anyone builds on it and write the
decision down. You can say what a failure does to a patient's scan and whether a control
reduces that risk. You can show that a tool, a gate or an agent workflow can fail before you
rely on it. You can find what went wrong first, and give a number with its spread. And you know
the physics well enough to distrust a plausible result. And you can say all of it to the people
who decide, in their terms, with numbers they can trust, and work with them when you disagree.
None of this depends on who, or what, typed the code.

**What the book left out.** Each chapter ends with its own list. Four subjects were left out of
the book as a whole, and they are where to study next.

- *Real hardware.* Every detector in this book is simulated, and every hardware number is marked
  *assumption: confirm with team*. A real front end has noise, drift, firmware errata and
  cables. Chapters 9, 22, 24 and 38 give you the questions; the answers are in your scanner's
  interface documents and with the people who built it.
- *AI inside the device.* Chapter 37 puts an assistant in the development process and Chapter 49
  keeps a learned denoiser outside the product. A device whose own function is learned needs
  more: its training data under control, its performance shown on patients it has not seen, a
  plan for how it may change after release, and the rules that regulators have written for it.
  Chapters 13, 37 and 49 name the documents to start from; read their current versions.
- *Many scanners in the field.* MiniDAQ is one scanner on one bench. A manufacturer has an
  installed base: updates rolled out in stages, service logs collected and compared across
  sites, a problem that shows on one unit in fifty. Chapter 25's updates and Chapter 40's
  maintenance are the first steps of that subject, not the whole of it.
- *The clinic.* The book stops at an image in the archive (Chapter 35) and at figures of image
  quality on phantoms (Chapter 30). Whether the image answers a clinical question is shown in
  clinical evaluation, which is another profession's work and the reason for all of yours.

**More audits.** One chapter of each Part from I to X and of Part XIII has an audit exercise,
and every chapter of Parts 0, XI and XII has one. You can make your own for any chapter: take a closed problem report
from `docs/regulatory/problem-reports.json`, put its defect back into the code as it was, and
write the tests that reject that change and accept the fix. On a real project, do the same with
the last defect that reached a release. It is the cheapest training a team has.

**This edition is the last.** No release of the book or of MiniDAQ follows this one. Errors
that readers find are listed on the download page, with what to read instead, and the
repository's issue form "Erratum in the book" is how to report one. The standards, the
guidances and the agent tools the book describes will change; the chapters say "at the time of
writing" where that matters, and the habit they teach is to check the source.

Whatever changes, the work stays the same: say what must be true, show that it is, and put it
on the record.
