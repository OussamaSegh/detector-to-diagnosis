# Exercise 51.2 (M): Decisions and actions that survive the meeting

**Goal.** Check a team's meeting notes for the three ways a meeting's work is lost: a decision
without its reason, which gets taken again; an action without an owner or a date, which nobody
does; and a decision changed in place, so that nobody can tell what was in force when. Then list
the decisions in force.

**Time.** 75 minutes.

**The notes.** One Markdown text per meeting, in any order:

```
# 2026-11-24 Design review: node loss
- DECISION D-12: Stop the run when a node is lost. Because: a partial ring biases the image. Supersedes: D-7.
- ACTION A-31: Write the change request for the stop path. Owner: software lead. Due: 2026-11-28.
- DONE A-30
- NOTE: anything else
```

**What to write** (`decisions.py`):

- `check(texts, today)`: `[(meeting date, message)]`, in the order of the meetings by date, then
  of their lines, with the overdue actions after the rest:
  - `"D-n has no reason"` for a decision without `Because:`;
  - `"D-n decided again (first on DATE); supersede it under a new ID"` for an ID used twice;
  - `"D-n supersedes D-m, which was never decided"`;
  - `"A-n has no owner"` (missing, empty or `?`) and `"A-n has no due date"`;
  - `"A-n is overdue since DATE"` for an action due before `today` with no `DONE A-n` in any
    meeting, under the meeting that assigned it;
  - `"DONE A-n, which was never assigned"`;
  - `("?", "a meeting without a heading '# YYYY-MM-DD title'")` for notes whose first line is not one.
- `in_force(texts)`: `{decision ID: statement}` of the decisions no later decision supersedes, in
  the order they were taken.

**Starter.** `starter/decisions.py` reports only an action line without `Owner:`, and lists every
decision ever written as in force.

**Acceptance** (`tests/test_decisions.py`): a clean log in either order; every message above;
a superseded decision out of force; decisions in the order taken.

**Then, by hand.**

1. Take the notes of your team's last design meeting (or write the notes of one you remember) in
   this form. How many lines did you have to invent: a reason, an owner, a date?
2. Why is a decision changed in place worse than a decision taken badly?
3. Which of these decisions belong in an architecture decision record or a change request
   instead, and how do you tell?
