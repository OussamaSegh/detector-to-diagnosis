# Deep learning for PET, from zero {#ch49}

::: box-why
Learned methods now denoise short scans, estimate attenuation and replace parts of reconstruction.
An engineer on a scanner team will review, integrate and test them, and be asked whether they can be
trusted. That needs to know what a network computes, how it learns, how its quality is measured, and
how it fails in ways a mean squared error does not show. This chapter builds it all in numpy, and
keeps it where MiniDAQ keeps it: outside the product.
:::

**A day in the life.** A research group's network turns a two-minute scan into an image that looks
like a ten-minute one, with a higher PSNR on every test image. During integration, a physicist runs
it on a phantom with small hot spheres. The two smallest are fainter than in the noisy image. The
network was trained and validated on images without small lesions, and the PSNR could not see the
difference. Nothing in the network was wrong; what it was asked to do was.

**Before you start.** Chapters 28, 30 and 31; calculus to the chain rule, and matrix products.
Everything runs in numpy; PyTorch, if installed, is only a second oracle in one test. Reading: about
1.5 hours. Exercises: 5 hours. Milestone: 1 hour. If time is short, do Exercises 49.3 and 49.4.

## What a network computes

A *neuron* computes a weighted sum of its inputs plus a *bias*, and passes it through an
*activation*, usually ReLU(*z*) = max(*z*, 0). A *layer* is many neurons reading the same inputs; a
*network* is layers in sequence. Training chooses the weights and biases, the *parameters*. Without
the activation, a network is one matrix and computes only linear functions.

A *convolutional* layer suits images. Each output pixel is a weighted sum of a 3 × 3 neighborhood,
with the same weights everywhere: a small filter, like Chapter 30's, but learned. A layer from *C*
channels to *K* has 9*CK* weights and *K* biases, whatever the image size. Exercise 49.2's network
has three such layers (1 → 8 → 8 → 1) with ReLU between: 737 parameters, small enough to test
completely. The convolution is a matrix product once each pixel's neighborhood, zero-padded at the
edges, is laid out as a row:

```{.python include="exercises/ch49/e1_backprop/solution/nn.py" snippet="conv"}
```

One linear layer trained on noisy and clean pairs becomes the best linear filter for those images,
the Wiener filter. Like every linear filter, it treats an edge and a noise fluctuation of the same
size alike. With activations, a network can average widely in a uniform region and along an edge
but not across it. It finds those rules in the training data, which is its strength and its risk:
nothing guarantees the rules suit an image unlike the training images.

## Learning as optimization

Training minimizes a *loss*, here the mean squared error (MSE) against the clean image, by *gradient
descent*: move every parameter a small step, the *learning rate*, against its gradient. *Stochastic*
gradient descent estimates the gradient from a random *mini-batch*; an *epoch* is one pass over the
data. A random seed controls the randomness.

Gradients differ by orders of magnitude between layers, so one learning rate does not suit all.
*Adam* scales each parameter's step by a running mean of its gradient divided by the square root of
a running mean of its square, with a correction for their start at zero:

```{.python include="exercises/ch49/e2_denoiser/solution/denoiser.py" snippet="adam"}
```

On Exercise 49.2's data, 15 epochs of Adam lowered the validation error to 0.27 of the noisy input's;
plain gradient descent, in the same time, to 0.81 (`measurements/part12/ch49/results.txt`).

## Backpropagation

*Backpropagation* applies the chain rule from the loss backward. Each layer's backward pass receives
the gradient with respect to its output and returns the gradients with respect to its input and its
parameters. The whole pass costs about two forward passes, whatever the number of parameters.

For a convolution, the gradient with respect to the input is a convolution of the output's gradient
with the filter flipped in both directions. The starter of Exercise 49.1 uses the unflipped filter,
a common slip that is right only for symmetric filters.

Hand-written gradients need an oracle. The *finite difference* needs no library: change one
parameter by ±ε, evaluate the loss twice, divide by 2ε. Exercise 49.1 compares every gradient with
it to 10^−5^ relative. A second oracle is a framework's automatic differentiation: one test compares
the layer with PyTorch's `conv2d` and autograd to 10^−9^, and reports itself skipped where PyTorch is
not installed. CR-0040 admits PyTorch as an optional test oracle, not as a dependency.

## A denoiser for low-count images

A scan of half the time has about √2 times the relative noise. A denoiser that recovers a longer
scan's quality would lower a patient's dose or scan time. Exercise 49.2 trains one on 24 × 24
phantoms: a uniform disc with one to three hot discs, and their Poisson low-count versions. Real
low-count images are reconstructions with correlated noise; a denoiser trained on independent noise
would have to be validated on reconstructed images before its output meant anything.

The network is *residual*: it predicts the noise and subtracts it, so it starts near the identity
and learns a correction. On 256 training images, 15 epochs took 6.5 seconds. On 64 unseen phantoms,
the error fell from 0.0831 for the noisy images to 0.0226 (`results.txt`).

Is it better than a filter? Only for a stated measure on stated data. The best Gaussian filter by
error, σ = 0.5 pixels, reached 0.0485, twice the network's. On small lesions, the network's error
was again lower (0.0135 against 0.0368), and its contrast recovery slightly lower (0.815 against
0.842). That is a trade, not a ranking, and the task decides which side matters.

## Reading a training curve

The training loss fell fast in the first epochs (0.0704, 0.0499, 0.0436...) and slowly after, to
0.0229. Read it with the validation error:

- **Both falling:** the network learns something general.
- **Training falls, validation stops or rises:** overfitting. Stop at the best validation epoch (*early stopping*),
  add data or use a smaller network. Here the two ended close (0.0229 and 0.0226).
- **Loss grows or jumps:** the learning rate is too large.
- **Loss stays flat:** a gradient defect, a rate far too small, or dead activations. The gradient
  check and a test that the network fits one batch find these before a long run does.

## Generalization and leakage

What matters is the error on examples the network has not seen. A *validation* set guides choices
around training; a *test* set, used once at the end, estimates the final error. Every look at a set
to make a decision uses up some of its independence, so held-out data stay held out.

Held-back data must be new in the way use will be new, and in medical imaging that is the patient.
Neighboring slices of one scan are nearly the same image, so a random split of slices puts the
neighbors of every validation slice in training: *leakage*. Exercise 49.3 measures it with a model
that only recognizes, the nearest neighbor. On 40 subjects of 6 slices each, a random split gave it
an error of 0.0019, 45 times better than doing nothing; a split by subject gave 0.3177, four times
worse than doing nothing (`results.txt`). Same model, same data, a factor of 170.

```{.python include="exercises/ch49/e3_leakage/solution/split.py" snippet="split"}
```

Other leaks: one patient scanned twice, one acquisition reconstructed two ways, a normalization
computed before the split, a site whose images all fell in one set. Split by the unit that will be
new, before anything is computed from the data.

## Judging an image by its task

MSE and its logarithmic form, PSNR, average over pixels, and a lesion is a few pixels. A denoiser
that erases a small lesion improves thousands of pixels and spoils a dozen, and the average
improves. Judge it as Chapter 30 judges images, by the task. The *contrast recovery* of a lesion is
(lesion mean / background mean − 1) / (true ratio − 1): 1 when it keeps its contrast, 0 when it has
vanished.

```{.python include="exercises/ch49/e4_audit_lesion/solution/select_model.py" snippet="select"}
```

Exercise 49.4 shows the choice this forces, with Gaussian filters standing in for denoisers of
increasing strength:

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
comes from what the scan must show, which a clinical requirement sets.

A network can also *invent* a lesion. Given an ambiguous input, it produces what its training images
usually contain: it can sharpen noise into a lesion-like spot, or remove a real lesion as noise.
These *hallucinations* do not show in an average error. Finding them takes data designed to provoke
them: phantoms with lesions of known size, contrast and position, and noise realizations without any.

::: box-mistakes
- **A random split of the slices.** Split by patient, before computing anything from the data.
- **Choosing by PSNR alone.** Add the task's measures, with thresholds from the clinical need.
- **Validating on data without what matters.** Without small lesions, no measure sees them lost.
- **Looking at the test set to decide.** It is then a validation set.
- **An untested backward pass.** Check every hand-written gradient against finite differences.
:::

## Testing and reviewing a learned component

A network is code and data, and both are tested:

- **Each layer:** shapes, cases with a known answer, and a gradient check (Exercise 49.1).
- **The network:** it can fit one small batch almost exactly; a residual network starts near the
  identity; the same seed gives the same bits; a short training lowers the loss by a stated factor.
- **The data pipeline:** the split is by subject and no subject is on both sides (Exercise 49.3);
  the normalization uses the training set only.
- **The evaluation:** its measures on images with a known answer, such as a contrast recovery of 1
  for clean images (Exercise 49.4). It is the code least often tested.

Tests cannot say whether the network is good enough for its use. That is the clinical evaluation's
question, with data the team never trained or tuned on.

A review asks for evidence in order:

- **The data.** Which scanners, sites, protocols and patients? Is the split by patient, and tested?
  Does the test set contain what the device must keep (small and low-contrast lesions) and what it
  must not invent?
- **The code.** Are hand-written layers checked against an oracle? Are the framework, its version
  and the seed recorded?
- **The evaluation.** Which measures come from the task, and where do the thresholds come from? Is
  the spread over several trainings reported, or the best one?
- **The claim.** Does it say what was measured, on what, against which fairly tuned alternative?

The same seed should give the same network to the bit on one machine, as Exercise 49.2's test
requires. GPU frameworks are not deterministic by default (`torch.use_deterministic_algorithms`
fixes that, at a cost). And reproducible training is not reproducible results: different seeds give
different images, sometimes exactly where it matters. Report the spread over seeds.

::: box-regulated
A learned component of a medical device is device software, and IEC 62304 applies. What it adds is
the data: the training, validation and test sets are part of the design, with their sources,
selection and split by patient. These rules change often, so check each date before you rely on it.

| Document | What it says | Date |
|---|---|---|
| Good Machine Learning Practice (FDA, Health Canada, MHRA) | ten guiding principles, among them independent training and test sets and evaluation in clinically relevant conditions | October 2021 |
| IMDRF N88 | adopts them as its ten principles | January 2025 |
| FDA final guidance, predetermined change control plan | how a network that changes after release plans its changes | December 2024 |
| FDA draft guidance, AI-enabled device software functions | what a submission says about the model, its data and its life-cycle performance | January 2025, still a draft at the time of writing |
| EU AI Act, Regulation (EU) 2024/1689 | high-risk when a safety component of a product under Annex I (the MDR included) that needs third-party assessment | in force 1 August 2024 |
| Digital Omnibus on AI, Regulation (EU) 2026/1744 | moves the high-risk obligations from 2 August 2027 to 2 August 2028; the MDR is unchanged | in force 27 July 2026 |

A network fixed at release is a *locked* algorithm, verified like other software. A learned
reconstruction in a scanner that a notified body assesses is high-risk under the AI Act; the same
network in a research tool outside the device is not. The training framework, its version and its
seeds belong to the released network's configuration, as the compiler belongs to a binary's.
:::

## Why it stays outside MiniDAQ's product

This chapter's networks are exercises, outside even the research tool. A denoiser's error says
little about a reader's task, measuring that needs studies a teaching project does not have, and a
learned component brings its data, framework and evaluation into the design file. PyTorch as a
dependency would be a SOUP item reviewed at every upgrade; as a test oracle it needs none of that.

The habits transfer: every hand-written gradient has an oracle, every split is by patient, every
claim about an image is a claim about a task, and "improves the images by 4.9 dB" starts a review
rather than ending it.

::: box-askteam
1. Which learned components are in our products or tools, and what were they trained, validated and
   tested on?
2. Were the splits by patient? By site? Who checked?
3. Which measures besides MSE or PSNR accepted each one, and where do their thresholds come from?
4. Has anyone looked for lesions removed or invented, with phantoms designed for it?
:::

## What this leaves out

Networks inside the reconstruction (unrolled iterations, the deep image prior), attenuation and
scatter from networks, larger architectures (U-Nets, transformers, diffusion models), uncertainty
estimates and the frameworks themselves. The further reading begins each.

## Exercises {.unnumbered}

Every exercise is Python with numpy and runs in seconds on a laptop; none needs a GPU or a
framework.

**Exercise 49.1 (M): Backpropagation through a convolution.** *Goal:* derive and write the backward
pass of a 3 × 3 convolution with padding, and test it against finite differences. *Time:* 90
minutes. The starter, the acceptance tests and the hints are in `exercises/ch49/e1_backprop/`.

**Exercise 49.2 (M): A denoiser for low-count images.** *Goal:* train a residual convolutional
network with Adam in numpy and measure it on phantoms it has not seen. *Time:* 90 minutes. The
starter, the acceptance tests and the hints are in `exercises/ch49/e2_denoiser/`.

**Exercise 49.3 (E): A validation set without leakage.** *Goal:* split subjects, not slices, and
measure how much a random split flatters a model. *Time:* 45 minutes. The starter, the acceptance
tests and the hints are in `exercises/ch49/e3_leakage/`.

**Exercise 49.4 (A): Review an agent's choice of denoiser.** *Goal:* review how a coding agent chose
and reported a denoiser, find what its evaluation cannot see, and correct the selection. *Time:* 60
minutes. The starter, the acceptance tests and the hints are in `exercises/ch49/e4_audit_lesion/`.

## MiniDAQ milestone: learned methods as tested research code {.unnumbered}

::: box-milestone
**Goal.** The book's learned methods run in numpy with tests that need no framework, PyTorch is an
optional oracle that the default build never installs, and every number of the chapter comes from a
script. **Start:** tag `ch48`. **End:** tag `ch49`.
:::

1. Add Exercises 49.1 to 49.4 with their tests; the test against PyTorch reports itself skipped
   where PyTorch is absent.
2. Under CR-0040, list PyTorch as a test-only, optional package of the analysis environment, outside
   the product, with the reason.
3. Run `measurements/part12/ch49/run.py` and record its output.
4. Add the review checklist of this chapter's "Reviewing a learned component" to the team's review
   notes.

**Definition of done.** The default build and CI install no framework and every exercise's solution
passes; with PyTorch installed, the oracle test passes too; every starter fails; `results.txt` holds
every number the chapter quotes. Tag `ch49`.

## Summary {.unnumbered}

- A network is layers of weighted sums and nonlinear activations; a convolutional layer is a small
  filter learned from data, with a number of parameters that does not depend on the image.
- Training minimizes a loss by gradient descent on mini-batches; Adam scales each parameter's step
  and trained the exercise's network to 0.27 of the input's error in 6.5 s.
- Backpropagation computes every gradient at the cost of about two forward passes; hand-written
  gradients are tested against finite differences, and optionally against PyTorch.
- A split by slice leaked: the nearest-neighbor model looked 45 times better than doing nothing, and
  was nearly four times worse on new subjects.
- MSE and PSNR average over pixels; the network cut the error on small lesions fivefold and kept
  0.815 of their contrast.
- Choosing by PSNR alone picked a filter that kept 0.676 of the contrast; a task-based constraint
  picked one that kept 0.857.
- Networks can remove real structure and invent false structure; data designed to provoke both are
  part of the evaluation.
- Learned components in a device bring their data, framework and evaluation into the design file;
  MiniDAQ keeps them outside its product, and PyTorch is only an optional test oracle.

## Further reading {.unnumbered}

- I. Goodfellow, Y. Bengio and A. Courville, *Deep Learning*, MIT Press, 2016.
- D. E. Rumelhart, G. E. Hinton and R. J. Williams, "Learning representations by back-propagating
  errors", *Nature* 323, 1986.
- D. P. Kingma and J. Ba, "Adam: a method for stochastic optimization", *International Conference on
  Learning Representations*, 2015.
- K. He, X. Zhang, S. Ren and J. Sun, "Deep residual learning for image recognition", *IEEE
  Conference on Computer Vision and Pattern Recognition*, 2016.

