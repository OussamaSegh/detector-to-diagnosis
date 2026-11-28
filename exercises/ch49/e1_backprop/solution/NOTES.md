# Exercise 49.1: notes

- Output pixel (h, w) read input (h + i - 1, w + j - 1) with weight w[i, j]. The input's gradient
  collects, for each input pixel, the gradients of the outputs that read it, each times the
  weight it was read with: input (a, b) was read by output (a - i + 1, b - j + 1) with w[i, j].
  Summed over i and j, that is a convolution of dy with the kernel flipped in both directions
  (and the channels transposed). The starter's convolution with the unflipped kernel is right
  only for symmetric kernels, which a trained network does not have.
- Finite differences cost two evaluations of the loss per parameter: 2 x 108 for this layer's
  weights, 2 x 737 for Exercise 49.2's network, and millions for a real one. Backpropagation costs
  about two evaluations for all of them. For a test, the cost is no matter and the independence
  is the point: central differences share no code with the derivation they check.
- With PyTorch installed, the same test runs against autograd, a second, independent oracle. The
  book's measurements ran without it (`measurements/part12/ch49/results.txt`).
