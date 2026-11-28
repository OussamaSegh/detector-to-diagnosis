# Exercise 49.2 (M): A denoiser for low-count images

**Goal.** Train a small residual convolutional network in numpy to remove the noise of low-count
images, and measure it on images it has not seen.

**Time.** 90 minutes.

**What to write** (`denoiser.py`): `train(noisy, clean, epochs, batch, lr, seed)` with Adam: for
each mini-batch, the gradients (given, `gradients()`), then for each parameter the first and
second moments of its gradient, their bias correction, and the step.

**Starter.** `starter/denoiser.py` updates the parameters with plain stochastic gradient descent
at Adam's learning rate: it learns, too slowly.

**Acceptance** (`tests/test_denoiser.py`), with 256 training phantoms and 64 others for
validation (`tests/phantoms.py`): the training loss falls by half in 15 epochs; the validation
error is below 0.4 of the noisy input's; the same seed gives the same bits.

**Then, by hand** (`NOTES.md`): what is the network's validation error, and what does it do to
a small hot lesion (Exercise 49.4's measure)? What would you need to know before calling it
better than a Gaussian filter?
