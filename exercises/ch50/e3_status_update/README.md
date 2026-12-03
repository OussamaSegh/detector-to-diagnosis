# Exercise 50.3 (M): A status update a reader can act on

**Goal.** Check a written status update against four rules that make it useful to a reader who
is not in the work: the outcome first, an ask with a name and a date when something is needed,
dates instead of relative times, and no undefined acronyms. A check cannot make an update good,
but it catches the mistakes that make one useless, before the reader has to ask.

**Time.** 60 minutes.

**What to write** (`status.py`), `check(text, today, glossary=())` returning `[(line, message)]`:

1. The first non-blank line starts with `Done:`, `On track:`, `At risk:` or `Blocked:`; otherwise
   `"the first line does not start with Done:, On track:, At risk: or Blocked:"`. It has at most
   25 words; otherwise `"the first line has N words; keep it to 25"`.
2. An `At risk:` or `Blocked:` update has a line that starts with `Ask:` (otherwise, on the first
   line, `"a Blocked or At risk update has no line 'Ask: who, what, by YYYY-MM-DD'"`), which holds
   `by YYYY-MM-DD` (`"the ask has no date 'by YYYY-MM-DD'"`) not before `today` (`"the ask's date
   D is before today"`).
3. Every relative time, as a whole word and in any case: today, tonight, tomorrow, yesterday,
   soon, ASAP, EOD, this week, next week, last week, next month, and the days of the week:
   `"relative time 'W': give the date"`, with the word as written.
4. Every acronym (two or more capitals, as a whole word, a plural `s` allowed) that is neither in
   `glossary` nor defined at or before its first use as `(QC)`: `"'QC' is used before it is
   defined"`, once per acronym. Identifiers with hyphens or digits (`CR-0042`, `MDQ-PR-096`) and
   code spans are not acronyms; a relative time such as `ASAP` is reported only as rule 3.

**Starter.** `starter/status.py` reports only an update over 200 words.

**Acceptance** (`tests/test_status.py`): a good update passes; the state and the length of the
headline; the ask, its date and a date in the past; relative times with their lines, and a word
that only contains one; acronyms defined, undefined, in the glossary, reported once; identifiers
and code left alone.

**Then, by hand.**

1. Rewrite this update so that it passes and a clinical applications specialist can act on it:
   "Sorter refactor mostly done, some QC issues with the DT model, will look at it tomorrow, might
   slip the RC."
2. What can no check of this kind see in an update? Name three things.
3. Write your own last status update again with the rules. What did it lose, and what did it gain?
