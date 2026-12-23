# The book's writing style

The rules every chapter of *Detector to Diagnosis* follows, written for the edit that made the
book shorter and easier to read (December 2026). A reader opens the book at work, in the middle
of a task: every sentence must be quick to read and say one thing. The text stays concrete,
measured and plain; what changes is the length of its sentences and how often it says a point.

## The rules

1. **One idea per sentence.** Aim for 20 words on average. Split any sentence over 35 words; none
   may be over 40. A list of more than three items, or of items that are clauses, becomes a
   bulleted list.
2. **A parenthesis over ten words becomes its own sentence.** Short glosses stay: "(vDSO)",
   "(Chapter 6)".
3. **A list is introduced by a colon or set as a bulleted list.** Never put a comma list inside a
   clause ("Every number, sensitivity, count-rate curves, the image itself, is computed...").
4. **The rule first, then the reason, then the number.**
5. **Name a record, then cite it.** Running text calls a hazard, a control or a problem report
   by what it is ("the silent-loss hazard", "the sorter's tie defect"), with its identifier in
   parentheses the first time in a section and not again. At most one identifier per paragraph
   and eight per 1,000 words of running text (MDQ-PR, CR, SRS, H-, RC-, ADR, TL-). Where a
   paragraph needs more, end the section with one line, "Records: ...". Identifiers inside
   "Regulated" boxes, tables, code and exercise files are fine.
6. **Say each point once per chapter.** The chapter opens with one "why" box of at most 90
   words: why the chapter matters, told through one scene from the work, without "The lesson of
   this chapter". The summary lists what to remember in at most five bullets, and what the
   chapter leaves out goes in its last bullet. None repeats another.
7. **Dated facts go in a table**: a standard's edition, a guidance's revision, a recognition or
   harmonisation date. The prose keeps one sentence that points to it.
8. **Point back, do not teach again.** A topic an earlier chapter teaches gets one sentence and a
   reference ("Chapter F5 shows how to start and stop a thread"), not a second explanation.
9. **What the chapter leaves out is one or two sentences** in the summary's last bullet: name
   it and where to read about it. No separate section.
10. **Whole sentences.** Shortening never drops the articles, the verb or the subject. "Thousands
    of switches per second mean a stage blocks, migrations an unpinned thread" becomes "Thousands
    of switches per second mean that a stage blocks. Migrations mean an unpinned thread." A
    sentence has at most two colons and semicolons together; a third starts a new sentence or a
    list.
11. **A section opens with its intuition.** The first paragraph after a section heading says the
    idea in plain words; it needs no heading of its own ("The intuition" is not used).
12. **"Ask your team" marks what differs between scanners and companies:** a hardware rate, a
    procedure, who approves. It is written in parentheses, "(ask your team)", or with what to
    ask, "(ask your team which edition applies)". How to use this book explains it once.
13. **Code needs a lead-in.** Every listing, in the chapters and in the solutions manual, follows
    a sentence that says what to look at in it. Two listings never follow each other without one.
14. **One "On the job" box per chapter, from a procedure the chapter already has.** The steps a
    reader follows at work for the chapter's main task (read a core dump, add a requirement,
    rate a hazard) go in a box with an id and a title that names the task:

    ```text
    ::: {.box-steps #steps-ch21 title="On the job: read a core dump"}
    1. ...
    :::
    ```

    Three to nine numbered steps, each an imperative sentence with the command or file it needs,
    and a pointer to the section that explains it. The box replaces the numbered list it came
    from, so it adds no content. Find it fast links to it.
15. **First Edition.** Never mention earlier versions or editions of the book. MiniDAQ's own
    release history may be used as an example.

## What an edit keeps

- Every number, measurement, code listing, test name, exercise and milestone.
- Every anchor (`{#...}`), figure block, index span (`[text]{.idx}`), box (`::: box-...`) and
  cross reference. A section title that another chapter or `chapter-cards.json` names keeps its
  wording.
- Every "ask your team" marker.

After an edit, run `python3 book/tools/prose.py check`, `python3 book/tools/xrefs.py .` and
`python3 book/tools/index_terms.py .` from the repository root. `prose.py report` gives each
chapter's numbers and `prose.py long FILE 35` lists its long sentences; the test `book.prose`
runs the check, with the limits of rules 1 and 5. An index phrase that no longer occurs is either put back in the text,
where it is the right word, or removed from `book/index-terms.txt`.

## Examples

**Chapter 4.** Before (90 words, two sentences):

> With memory locked and prefaulted, the remaining ways for a stage to enter the kernel are the
> ones it calls itself: system calls (a `write` to a log file, a `clock_gettime` that falls out
> of the virtual dynamic shared object, or vDSO, into a real system call), and blocking on a
> lock. Keep logging off the hot path (in Chapter 6 the stages only count, and a monitor thread
> in the control service turns counts and faults into log and audit records), never call a
> function that may allocate (Chapter 2), and count the faults in tests so that a regression
> shows up as a failing test rather than as a field report.

After (65 words, six sentences):

> Once memory is locked and prefaulted, a stage enters the kernel only when it asks to: through
> a system call, or by blocking on a lock. Three rules follow. Do not log on the hot path: count,
> and let a monitor thread write the log (Chapter 6). Do not call anything that may allocate
> (Chapter 2). Count page faults in the tests, so that a regression fails a test instead of
> reaching the field.

**Chapter 10.** Before:

> Every number the physicists and the clinicians later look at, sensitivity, count-rate curves,
> randoms fractions, the image itself, is computed from the pairs the sorter keeps.

After:

> Every number the physicists and clinicians look at comes from the pairs the sorter keeps:
> sensitivity, count-rate curves, randoms fractions and the image itself.

**Chapter 15.** Before (105 words):

> Most interfaces are not designed from nothing. A console inherited from an earlier scanner, or
> a command-line client and a JSON status that grew over three releases without a usability
> process, as MiniDAQ's did, is a *user interface of unknown provenance* (UOUP): developed
> before, without the records that clause 5 would have left. The standard's normative Annex C
> gives a reduced process for it, which starts from the use specification and from what the
> post-production information (complaints, service reports, problem reports) says about use
> errors, identifies the use-related hazards, and controls them through the risk file.

After (70 words):

> Most user interfaces are inherited, not designed. MiniDAQ's command-line client and JSON
> status grew over three releases without a usability process. The standard calls this a *user
> interface of unknown provenance* (UOUP). Its Annex C gives a reduced process:
>
> 1. Start from the use specification and from field reports of use errors.
> 2. Identify the use-related hazards.
> 3. Control them in the risk file.
