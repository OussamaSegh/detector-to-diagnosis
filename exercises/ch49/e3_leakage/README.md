# Exercise 49.3 (E): A validation set without leakage

**Goal.** Split a dataset of subjects with several slices each so that the validation estimates
the error on a new subject, and see how much a random split of the slices flatters a model.

**Time.** 45 minutes.

**What to write** (`split.py`): `split(subject, validation, seed)`, the indices of the training
and validation slices, with every slice of a subject on the same side.

**Starter.** `starter/split.py` shuffles the slices and cuts, as for independent samples.

**Acceptance** (`tests/test_split.py`), on 40 subjects of 6 slices (`tests/subjects.py`): no
subject on both sides; every slice used once, a quarter of the subjects in validation; the
nearest-neighbor model's error with the split by subject is more than three times its error with
a random split of the slices.

**Then, by hand** (`NOTES.md`): compare both errors with the error of doing nothing. What else in
a medical dataset can leak between training and validation?
