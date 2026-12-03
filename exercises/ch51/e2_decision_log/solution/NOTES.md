# Exercise 51.2: notes

The starter fails nine of the eleven tests: it checks the owner by the presence of the word
`Owner:` (so `Owner: ?` passes), knows nothing of reasons, IDs, dates or DONE lines, and keeps
superseded decisions in force.

Design choices:

- The meetings are sorted by their dates before anything is read, so the files' order does not
  matter: "first on" and "supersedes ... never decided" are statements about time.
- `fields` splits a line on its field names, so the statement keeps any colon it has and a field
  may be missing or out of order.
- A decision taken again under the same ID is reported and not recorded again: the first decision
  under an ID is the one in force until a new ID supersedes it.
- Overdue actions are found after all the meetings are read, since the DONE line may be in a later
  meeting, and reported under the meeting that assigned the action, where its owner will look.
- The regular expressions use `fullmatch` for whole lines (coding standard, rule 3.6); the DONE
  line uses `match` with a word boundary because a note may follow its ID.

By hand:

1. Most teams find that the reasons are the missing part: what was decided is remembered, why is
   not, and the decision is reopened when someone new asks.
2. A bad decision with its date and its reason can be reviewed and superseded; a decision edited
   in place makes every earlier piece of work look wrong, and nobody can say what the team
   believed when a change was made. In a regulated project that is a record that changed after
   the fact.
3. A decision that is expensive to undo or that changes an interface, a format, a requirement, a
   risk control or a class goes to an ADR or a change request; the meeting's line then names it
   (`Because: see ADR 0045`). A meeting decides who does what and when; the controlled documents
   decide what the product is.
