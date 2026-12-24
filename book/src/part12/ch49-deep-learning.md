# Deep learning for PET, from zero {#ch49}

::: box-why
Learned methods now denoise short scans and replace parts of reconstruction, and an engineer will be
asked whether to trust them. A research group's network made a two-minute scan look like a
ten-minute one, with a higher PSNR on every test image. On a phantom, its two smallest hot spheres
were fainter than in the noisy image. The training data had no small lesions. This chapter builds a
network, its training and its evaluation in numpy, outside the product, where MiniDAQ keeps it.
:::

**Before you start.** Chapters 28, 30 and 31, calculus to the chain rule, and matrix products.
Everything runs in numpy. PyTorch, if installed, is a second oracle in one test. Reading: about 1.5
hours. Exercises: 5 hours. Milestone: 1 hour. If time is short, do Exercises 49.3 and 49.4.

## What a network computes

A *neuron* computes a weighted sum of its inputs plus a *bias*, and passes it through an
*activation*, usually ReLU(*z*) = max(*z*, 0). A *layer* is many neurons reading the same inputs; a
*network* is layers in sequence. Training chooses the weights and biases, the *parameters*. Without
activations, a network is one matrix and computes only linear functions.

A *convolutional* layer suits images: each output pixel is a weighted sum of a 3 × 3 neighborhood
with the same weights everywhere, a learned filter like Chapter 30's. A layer from *C* channels to
*K* has 9*CK* weights and *K* biases, whatever the image size. Exercise 49.2's network has three (1
→ 8 → 8 → 1) with ReLU between: 737 parameters, small enough to test completely. With each pixel's
zero-padded neighborhood laid out as a row, the convolution is a matrix product:

```{.python include="exercises/ch49/e1_backprop/solution/nn.py" from="def conv2d(x, w, b):" to="return y.transpose(0, 3, 1, 2)"}
```

One linear layer trained on noisy and clean pairs becomes the Wiener filter, which treats an edge
and a noise fluctuation of the same size alike. With activations, a network can average widely in a
uniform region and along an edge but not across it, rules it learns from the training data and that
may not suit an image unlike them.
The whole file is `exercises/ch49/e1_backprop/solution/nn.py`.

## Learning as optimization

Training minimizes a *loss*, here the mean squared error (MSE) against the clean image, by *gradient
descent*: each parameter moves a small step, the *learning rate*, against its gradient. *Stochastic*
gradient descent estimates the gradient from a random *mini-batch*. An *epoch* is one pass over the
data, and a random seed controls the randomness.

Gradients differ by orders of magnitude between layers, so one learning rate does not suit all.
*Adam* scales each parameter's step by a running mean of its gradient over the square root of a
running mean of its square, corrected for their start at zero:

```{.python include="exercises/ch49/e2_denoiser/solution/denoiser.py" from="for p, g, mp, vp in zip(" to="p[k] = p[k] - lr"}
```

On Exercise 49.2's data, 15 epochs of Adam lowered the validation error to 0.27 of the noisy input's.
Plain gradient descent, in the same time, lowered it to 0.81 (`measurements/part12/ch49/results.txt`
and the solution's `NOTES.md`).
The whole file is `exercises/ch49/e2_denoiser/solution/denoiser.py`.

## Backpropagation

*Backpropagation* applies the chain rule from the loss backward. Each layer's backward pass takes
the gradient with respect to its output and returns those with respect to its input and parameters.
The whole pass costs about two forward passes, whatever the number of parameters.

For a convolution, the gradient with respect to the input is a convolution of the output's gradient
with the filter flipped in both directions. The starter of Exercise 49.1 uses the unflipped filter,
a common slip that is right only for symmetric filters.

Hand-written gradients need an oracle. The *finite difference* needs no library: change one
parameter by ±ε, evaluate the loss twice, divide by 2ε. Exercise 49.1 checks every gradient against
it to 10^−5^ relative. One test also compares the layer with PyTorch's `conv2d` and autograd to
10^−9^, and reports itself skipped without PyTorch, which CR-0040 admits as an optional test oracle,
not a dependency.

## A denoiser for low-count images

A scan of half the time has about √2 times the relative noise, so a denoiser that recovers a longer
scan's quality would lower dose or scan time. Exercise 49.2 trains one on 24 × 24 phantoms (a
uniform disc with one to three hot discs) and their Poisson low-count versions. Real low-count
images are reconstructions with correlated noise, on which such a denoiser must be validated before
its output means anything.

The network is *residual*: it predicts the noise and subtracts it, so it starts near the identity.
On 256 training images, 15 epochs took 7.0 seconds. On 64 unseen phantoms, the error fell from
0.0831 for the noisy images to 0.0226 (`results.txt`).

Better than a filter? Only for a stated measure on stated data. The best Gaussian filter by error, σ
= 0.5 pixels, reached 0.0485, twice the network's. On small lesions the network's error was lower
too (0.0135 against 0.0368), but its contrast recovery slightly lower (0.815 against 0.842): a
trade, which the task decides.

## Reading a training curve

The training loss fell fast at first (0.0704, 0.0499, 0.0436...), then slowly to 0.0229. If both
training and validation errors fall, the network learns something general; otherwise:

- **Training falls, validation stops or rises:** overfitting. Stop at the best validation epoch
  (*early stopping*), add data or shrink the network. Here the two ended close (0.0229 and 0.0226).
- **Loss grows or jumps:** the learning rate is too large.
- **Loss stays flat:** a gradient defect, a rate far too small, or dead activations. The gradient
  check and a test that the network fits one batch find these first.

## Generalization and leakage

What matters is the error on unseen examples. A *validation* set guides choices around training; a
*test* set, used once at the end, estimates the final error. Every look at a set to make a decision
uses up some of its independence, so held-out data stay held out.

Held-back data must be new the way use will be: in medical imaging, by patient. Neighboring slices
of one scan are nearly the same image, so a random split of slices puts each validation slice's
neighbors in training: *leakage*. Exercise 49.3 measures it with a nearest-neighbor model, which
only recognizes. On 40 subjects of 6 slices each, a random split gave an error of 0.0019, 45 times
better than doing nothing. A split by subject gave 0.3177, four times worse (`results.txt`): a
factor of 170. The solution's split keeps every slice of a subject in one set:

```{.python include="exercises/ch49/e3_leakage/solution/split.py" snippet="split"}
```

Other leaks: one patient scanned twice, one acquisition reconstructed two ways, a normalization
computed before the split, a site whose images all fell in one set. Split by the unit that will be
new, before anything is computed from the data.

## Judging an image by its task

MSE and its logarithmic form, PSNR, average over pixels: a denoiser that erases a lesion improves
thousands of pixels, spoils a dozen, and the average improves. Judge it by the task (Chapter 30).
The *contrast recovery* of a lesion is (lesion mean / background mean − 1) / (true ratio − 1): 1
when it keeps its contrast, 0 when it has vanished. The exercise's selection keeps only the models
that pass the task's threshold:

```{.python include="exercises/ch49/e4_audit_lesion/solution/select_model.py" snippet="select"}
```

Exercise 49.4 shows the choice this forces, with Gaussian filters as denoisers of increasing
strength:

| Filter width σ (pixels) | PSNR on the validation set (dB) | Contrast recovery of small lesions |
|---:|---:|---:|
| 0 (none) | 15.52 | 1.020 |
| 0.50 | 18.92 | 0.857 |
| 0.75 | 20.40 | 0.676 |
| 1.00 | 19.94 | 0.552 |
| 1.50 | 18.63 | 0.366 |
| 3.00 | 15.73 | 0.126 |

Chosen by PSNR, as the exercise's agent chose, the best is σ = 0.75, with a third of the lesions'
contrast gone. Among the filters that keep 80% of the contrast, σ = 0.5 still gains 3.4 dB. The 80%
comes from a clinical requirement: what the scan must show.

A network can also *invent* a lesion: given an ambiguous input, it produces what its training images
usually contain, sharpening noise into a lesion-like spot or removing a real lesion as noise. Such
*hallucinations* do not show in an average error. Finding them takes phantoms with lesions of known
size, contrast and position, and noise realizations without any.

::: box-mistakes
- **Validating on data without what matters.** Without small lesions, no measure sees them lost.
- **Looking at the test set to decide.** It is then a validation set.
:::

## Testing and reviewing a learned component

A network is code and data, and both are tested:

- **Each layer:** shapes, known answers and a gradient check (Exercise 49.1).
- **The network:** it fits one small batch almost exactly, and a residual network starts near the
  identity. The same seed gives the same bits, and a short training lowers the loss by a stated
  factor.
- **The data pipeline:** the split is by subject, tested (Exercise 49.3), and the normalization uses
  the training set only.
- **The evaluation:** its measures on images with a known answer, such as a contrast recovery of 1
  for clean images (Exercise 49.4). It is the code least often tested.

Whether the network is good enough for its use is the clinical evaluation's question, with data the
team never trained or tuned on. A review asks for evidence in order:

::: {.box-steps #steps-ch49 title="On the job: review a learned component"}
1. **Ask about the data.** Which scanners, sites, protocols and patients? Is the split by patient,
   and tested? Does the test set hold what the device must keep (small, low-contrast lesions) and
   what it must not invent?
2. **Ask about the code and the claim.** Are hand-written layers checked against an oracle, and the
   framework, its version and the seed recorded? Does the claim say what was measured, on what,
   against which fairly tuned alternative?
3. **Ask about the evaluation.** Which measures come from the task, with thresholds from where? Is
   the spread over several trainings reported, or the best one?
:::

The same seed should give the same network to the bit on one machine, as Exercise 49.2's test
requires. GPU frameworks need `torch.use_deterministic_algorithms` for that, at a cost. Different
seeds still give different images, sometimes where it matters: report the spread over seeds.

::: box-regulated
A learned component of a medical device is device software, and IEC 62304 applies. It adds the data:
the training, validation and test sets are part of the design, with their sources, selection and
split by patient. These rules change often; check each date before you rely on it.

| Document | What it says | Date |
|---|---|---|
| Good Machine Learning Practice (FDA, Health Canada, MHRA) | ten guiding principles, among them independent training and test sets and evaluation in clinically relevant conditions | October 2021 |
| IMDRF N88 | adopts them as its ten principles | January 2025 |
| FDA final guidance, predetermined change control plan | how a network that changes after release plans its changes | December 2024, reissued August 2025 |
| FDA draft guidance, AI-enabled device software functions | what a submission says about the model, its data and its life-cycle performance | January 2025, still a draft at the time of writing |
| EU AI Act, Regulation (EU) 2024/1689 | high-risk when it is, or is a safety component of, a product under Annex I (the MDR included) that needs third-party assessment | in force 1 August 2024 |
| Digital Omnibus on AI, Regulation (EU) 2026/1744 | moves the high-risk obligations for such products from 2 August 2027 to 2 August 2028; the MDR stays in Annex I, Section A | in force 27 July 2026 |

A network fixed at release is a *locked* algorithm, verified like other software. A learned
reconstruction in a scanner assessed by a notified body is high-risk under the AI Act when its
failure would endanger health, as a wrong image can. The same network in a research tool is not. The training framework, its version and seeds belong to the
released network's configuration, as the compiler to a binary's.
:::

## Why it stays outside MiniDAQ's product

This chapter's networks are exercises, outside even the research tool: a denoiser's error says
little about a reader's task, and a learned component brings its data, framework and evaluation into
the design file. PyTorch as a dependency would be a SOUP item reviewed at every upgrade; as a test
oracle it needs none of that.

The habits transfer: every hand-written gradient has an oracle, every split is by patient, every
claim about an image is about a task, and "improves the images by 4.9 dB" starts a review.

::: box-askteam
1. Which learned components are in our products or tools, and what were they trained, validated and
   tested on?
2. Were the splits by patient? By site? Who checked?
3. Which measures besides MSE or PSNR accepted each one, and has anyone looked for lesions removed
   or invented, with phantoms designed for it?
:::

## Exercises {.unnumbered}

Every exercise is numpy Python that runs in seconds on a laptop, without a GPU or a framework.

**Exercise 49.1 (M): Backpropagation through a convolution.** *Goal:* derive and write the backward
pass of a 3 × 3 convolution with padding, and test it against finite differences. *Time:* 90
minutes. Files: `exercises/ch49/e1_backprop/`.

**Exercise 49.2 (M): A denoiser for low-count images.** *Goal:* train a residual convolutional
network with Adam in numpy and measure it on phantoms it has not seen. *Time:* 90 minutes. Files: `exercises/ch49/e2_denoiser/`.

**Exercise 49.3 (E): A validation set without leakage.** *Goal:* split subjects, not slices, and
measure how much a random split flatters a model. *Time:* 45 minutes. Files: `exercises/ch49/e3_leakage/`.

**Exercise 49.4 (A): Review an agent's choice of denoiser.** *Goal:* review how a coding agent chose
and reported a denoiser, find what its evaluation cannot see, and correct the choice. *Time:* 60
minutes. Files: `exercises/ch49/e4_audit_lesion/`.

## MiniDAQ milestone: learned methods as tested research code {.unnumbered}

::: box-milestone
**Goal.** The book's learned methods run in numpy with tests that need no framework. PyTorch is an
optional oracle that the default build never installs, and every number of the chapter comes from a
script. **Start:** tag `ch48`. **End:** tag `ch49`.
:::

1. Add Exercises 49.1 to 49.4 with their tests. The test against PyTorch reports itself skipped
   where PyTorch is absent.
2. Under CR-0040, list PyTorch as a test-only, optional package of the analysis environment, outside
   the product, with the reason.
3. Run `measurements/part12/ch49/run.py` and record its output.
4. Add the review checklist of the section "Testing and reviewing a learned component" to the team's
   review notes.

**Definition of done.** The default build and CI install no framework, and every solution passes.
With PyTorch installed, the oracle test passes too. Every starter fails, and `results.txt` holds
every number the chapter quotes. Tag `ch49`.

## Summary {.unnumbered}

- A network is layers of weighted sums and nonlinear activations. Adam trained the exercise's
  network to 0.27 of the input's error in 7.0 s. Hand-written gradients are tested against finite
  differences, and optionally against PyTorch.
- A split by slice leaked: the nearest-neighbor model looked 45 times better than doing nothing, and
  was nearly four times worse on new subjects. Split by patient.
- MSE and PSNR average over pixels. Choosing by PSNR alone picked a filter that kept 0.676 of the
  lesions' contrast; a task-based constraint picked one that kept 0.857.
- Networks can remove real structure and invent false structure; data designed to provoke both are
  part of the evaluation.
- A learned component brings its data, framework and evaluation into the design file. MiniDAQ keeps
  them outside its product, with PyTorch only an optional test oracle. Networks inside the
  reconstruction (unrolled iterations), learned attenuation and scatter, larger architectures
  (U-Nets, transformers, diffusion models), uncertainty and the frameworks are left out.

## Further reading {.unnumbered}

- I. Goodfellow, Y. Bengio and A. Courville, *Deep Learning*, MIT Press, 2016.
- D. E. Rumelhart, G. E. Hinton and R. J. Williams, "Learning representations by back-propagating
  errors", *Nature* 323, 1986.
- D. P. Kingma and J. Ba, "Adam: a method for stochastic optimization", *International Conference on
  Learning Representations*, 2015.
- K. He, X. Zhang, S. Ren and J. Sun, "Deep residual learning for image recognition", *IEEE
  Conference on Computer Vision and Pattern Recognition*, 2016.

