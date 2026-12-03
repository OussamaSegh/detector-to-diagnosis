# Exercise 51.3 (E): Review comments an author can act on

**Goal.** Check the comments of a code review for what makes them hard to act on: a blocking
finding without a reason, words that tell the author they should not have needed the comment, a
remark about the author instead of the code, an order written as a question. Then give the
review's verdict from the labels and what is resolved. The labels are the severities of the code
review checklist's section 7, and praise.

**Time.** 40 minutes.

**What to write** (`review.py`):

- `parse(text)`: `(comments, problems)`. Each non-blank line `path:line: label: text` is a
  `Comment(path, line, label, text)` with an integer line; a label outside blocker, major, minor,
  question and praise is `(n, "unknown label 'x'")`; any other line is
  `(n, "not 'path:line: label: text'")`.
- `check(comments)`: `[(index, message)]`, in the order of the comments:
  - a blocker or major without a reason (`because`, `so that`, a checklist `section N` or
    `item N.M` or `§N`, a requirement `SRS-...`, `ACC-...`, `RC-...`, a hazard `H-n` or a problem
    report `MDQ-PR-nnn`): `"a blocker says what, not why: give the reason, the requirement or the
    checklist item"` (with `major` for a major);
  - each of just, simply, obviously, clearly, of course, trivially, as a whole word in any case:
    `"'just' says the author should not have needed this comment; say what and why"`;
  - `you always`, `you never`, `you forgot`, `you didn't`, `you did not`, `you should have`:
    `"'you forgot' is about the author, not the code"`;
  - a question without a question mark: `"a question without a question mark is an order"`.
- `verdict(comments, resolved=())`: `"changes requested"` while a blocker or major finding's index
  is not in `resolved`, otherwise `"approved"`; questions and minors do not block.

**Starter.** `starter/review.py` parses loosely, checks nothing, and requests changes for any
comment that is not praise.

**Acceptance** (`tests/test_review.py`): a well-formed review; malformed lines and an unknown
label; reasons in each form; the words, as whole words only; the personal phrases; a question
that orders; the verdict with blockers, majors, minors and questions, resolved or not.

**Then, by hand.**

1. Rewrite these three comments so that they pass and the author can act on each without asking:
   "this is wrong", "just use a lock", "you forgot the test again".
2. You receive "a.cpp:40: blocker: this design will not scale." on your change. Write the reply
   that moves the discussion forward.
3. What does a review comment need that no check can see?
