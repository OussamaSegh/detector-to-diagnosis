# Exercise 49.1 (M): Backpropagation through a convolution

**Goal.** Derive and write the backward pass of a 3 x 3 convolution with padding, and check it
against finite differences, the oracle that needs no library.

**Time.** 90 minutes.

**What to write** (`nn.py`): `conv2d_backward(x, w, dy)`, the gradients of a loss with respect to
the input, the weights and the biases, given its gradient `dy` with respect to the output.

**Starter.** `starter/nn.py`: the forward passes and the gradients of the weights and biases are
right; the gradient of the input is a convolution of `dy` with the same weights, without asking
which inputs each output read.

**Acceptance** (`tests/test_nn.py`): the output keeps the input's size; a single weight is a shift,
with zeros from the padding; the gradients of the weights, the biases and the input agree with
central differences to 10^-5 relative. If PyTorch is installed, the forward pass and the three
gradients also agree with `torch.nn.functional.conv2d` and autograd to 10^-9; without it, that
test is skipped.

**Then, by hand** (`NOTES.md`): why is the input's gradient a convolution with the flipped
kernel? Why are finite differences a good oracle for a test and a bad method for training?
