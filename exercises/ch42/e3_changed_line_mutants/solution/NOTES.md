# Exercise 42.3: notes

The starter fails two of the three tests: it mutates the whole file, and a single kind of
operator that the changed lines do not have.

Design choices:

- **Only the changed lines.** A full mutation run of MiniDAQ takes hours (Chapter 18); the lines a
  change touched take seconds, and they are the ones whose tests the review must judge.
- **The tokenizer, not a search.** A `<` in a comment or a string is not an operator; a regular
  expression cannot tell, the tokenizer can.
- **What the survivors say.** Against the change's own test, three mutants live: `>=` to `>`
  (no test at exactly the timeout), `and` to `or` and the removed `not` in `another_delivers`
  (no test of an idle run, so the rule that every silent node is merely silent is not tested at
  all). Each is a sentence of SRS-MRG-008 that the change's test does not check. The strong suite
  is those sentences written as checks, and it kills every mutant.
- **A survivor is a question, not a verdict.** An equivalent mutant (one that cannot change the
  behaviour) also survives; the reviewer decides which it is. Here none is.
