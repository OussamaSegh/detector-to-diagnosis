# Exercise 49.2: notes

- 15 epochs of Adam took 6.5 s on the book's machine; the training loss fell from 0.0704 to
  0.0229 and the validation error from 0.0831 (the noisy input) to 0.0226, 0.27 of the input
  (`measurements/part12/ch49/results.txt`). The network has 737 parameters.
- Plain gradient descent at the same learning rate reaches 0.0675 in the same time: Adam's step
  is scaled per parameter by the size of its recent gradients, so the small gradients of the first
  layers move as fast as the large ones of the last.
- On small lesions (radius 1.5 pixels, three times the background) at the training noise, the
  network lowered the error from 0.0694 to 0.0135 and kept 0.815 of the lesions' contrast. A
  lower error and a fainter lesion at once: the loss rewards the first and does not see the second.
- "Better than a Gaussian filter" needs the same evaluation for both, on data neither was tuned
  on, with the measures that matter to a reader (contrast recovery, detectability, bias in a
  region), not only the mean squared error.
