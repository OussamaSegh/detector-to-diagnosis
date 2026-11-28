# Exercise 49.4 (A): Review an agent's choice of denoiser

**Goal.** Review how a coding agent chose a denoiser for low-count images and reported it, find
what its evaluation cannot see, and correct the selection.

**Time.** 60 minutes.

**Starter.** `starter/`: the change as the agent left it, with its task and summary in
`AGENT_CHANGE.md`. The candidates and both datasets are in `tests/lesions.py`.

**Acceptance** (`tests/test_select.py`): the agent's own test still passes (the chosen denoiser
gains 3 dB of PSNR on the validation set); the chosen denoiser keeps at least 0.8 of the contrast
of small lesions; it is the best PSNR among those that do; `contrast_recovery` is 1 for the clean
images and 0 for flat ones.

**Then** write the review in `NOTES.md`.
