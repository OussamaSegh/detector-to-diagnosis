# Exercise 42.2: notes

The starter fails every test but the first: it forgets the delayed window, so its cut keeps
delayed coincidences the lost node could have been part of; it does not count the foreign
singles, which are dropped data; it ignores a fault; and its cut follows whichever lost node is
listed first instead of the one lost earliest.

Design choices:

- **Complete until, not "until the loss".** A coincidence whose earlier single is at `t` was
  formed from the singles up to `t + window` (prompt) or `t + delay + window` (delayed). Every
  node's singles are there up to the lost node's last time, so the coincidences are complete up
  to `t_last - (window + delay)`. The subtraction is the requirement; the property test of
  `NodeMerge.UpToCompleteUntilARunThatLostANodeEqualsTheOracle` checks it against the oracle.
- **No time is no data.** A node lost before it delivered anything leaves no time from which
  any coincidence is complete; the cut keeps nothing rather than everything.
- **The cut is a separate, explicit function.** The verdict says what is complete; using part of
  a scan is a decision a person makes with that statement in hand (ADR 0050). Nothing in the
  pipeline calls `cut`.
