# Deep learning for PET, from zero {#ch49}

::: box-why
Learned methods are now part of PET research and of commercial reconstruction software: networks
that denoise a short scan, estimate attenuation without a CT, or replace parts of the reconstruction
itself. An engineer on a scanner team will review them, integrate them, test them and be asked
whether they can be trusted. That needs more than a framework's tutorial. It needs to know what a
network computes, how it learns, how its quality is measured, and how it fails in ways a mean
squared error does not show. This chapter builds all of it in numpy, small enough to read in full
and to test line by line, and keeps it where MiniDAQ keeps it: outside the product.
:::

**A day in the life.** A research group presents a network that turns a two-minute scan into an
image that looks like a ten-minute one. The slides show a higher peak signal-to-noise ratio on every
test image, and the images are cleaner than anything the team's filters produce. The team is asked
to integrate it as an option of the reconstruction tool. During the integration, a physicist runs
the tool on a phantom with small hot spheres, the kind used to check that a scanner can see small
lesions, and the two smallest spheres are fainter than in the noisy image, one of them barely above
the background. The network had been trained and validated on images without small lesions, and the
ratio on the slides could not see the difference. Nothing in the network was wrong. What it had been
asked to do was.

## Learning objectives {.unnumbered}

After this chapter you can:

1. Describe a neural network as a composition of layers with parameters, and a convolutional layer
   as a small filter learned from data.
2. Train a network by gradient descent on mini-batches with Adam, and say what the learning rate and
   the optimizer change.
3. Derive the backward pass of a layer, implement it, and test it against finite differences and,
   optionally, an independent framework.
4. Build and train a small residual denoiser for low-count images in numpy.
5. Split data so that the validation estimates the error on a new patient, and recognize leakage.
6. Judge a denoised image by the task it serves, with contrast recovery of small lesions as well as
   the mean squared error, and recognize when a network hides or invents structure.
7. Say what a learned component in a medical device needs that a filter does not, and why MiniDAQ
   keeps it outside its product.

## Prerequisites and estimated time {.unnumbered}

Chapter 28 (OSEM), Chapter 30 (image quality), Chapter 31 (scientific Python). Calculus to the chain
rule, and matrix products. No GPU and no deep-learning framework: everything runs in numpy, and
PyTorch, if installed, serves only as a second oracle in one test. Reading: about 3.5 hours.
Exercises: 5 hours. Milestone: 1 hour. If time is short, do Exercises 49.3 and 49.4.

## What a network computes

A *neuron* computes a weighted sum of its inputs, adds a *bias*, and passes the result through a
simple nonlinear function, the *activation*. The most common activation today is the rectified
linear unit, ReLU(*z*) = max(*z*, 0). A *layer* is many neurons that read the same inputs, and a
*network* is layers in sequence, each reading the previous one's outputs. The weights and biases are
the network's *parameters*; *training* chooses them.

Without the activation, a network would be a product of matrices, which is one matrix, and could
compute only linear functions. With it, a network of enough layers can approximate any reasonable
function of its inputs. That is a statement of what is possible, not of what training finds, and the
difference is the subject of most of this chapter.

An image is a poor input for a layer whose every neuron reads every pixel: a 128 × 128 image has
16,384 inputs, and a layer of as many neurons would have 268 million weights, most of them
describing relations between pixels that have nothing to do with each other. A *convolutional* layer
uses what images are made of instead. Each output pixel is a weighted sum of a small neighborhood of
the input, 3 × 3 pixels here, and the same weights are used at every position. The weights form a
small filter, as the smoothing filters of Chapter 30 do, except that they are learned. A layer has
several such filters, each producing one *channel* of output, and the next layer's filters read all
of them. A convolutional layer from *C* channels to *K* channels with 3 × 3 filters has 9*CK*
weights and *K* biases, whatever the image's size.

The network of Exercise 49.2 has three such layers, from 1 channel to 8, from 8 to 8, and from 8 to
1, with ReLU between them: 737 parameters. It is tiny by any modern standard, which is the point.
Every operation in it is a few lines of numpy, and its behavior on the exercise's images can be
tested exhaustively.

Its forward pass, the convolution, is a matrix product once the neighborhoods are laid out side by
side:

```{.python include="exercises/ch49/e1_backprop/solution/nn.py" snippet="conv"}
```

The function `_patches` copies each pixel's 3 × 3 neighborhood in every channel into one row, with
zeros past the image's edges (the *padding*), so that the output keeps the input's size. Then each
output channel is a row of weights times each pixel's row of neighbors, one matrix product for the
whole batch.

## From a filter to a learned filter

A single convolutional layer without an activation is a linear filter, the kind Chapter 30 applied
to reconstructed images, with its coefficients chosen by training instead of by a formula. Trained
on pairs of noisy and clean images to minimize the squared error, it becomes the best linear filter
for those images in that sense, which is the Wiener filter of signal processing: it smooths as much
as the noise and the images' structure justify, and no more. That is already useful, and it has the
limit of every linear filter. It treats an edge and a noise fluctuation of the same size the same
way, because it cannot know which is which: it smooths both or neither.

The activations change that. A network of several layers with ReLU between them computes a filter
whose behavior depends on the image: in a uniform region it can average widely, and near an edge it
can average along the edge and not across it. Filters designed by hand do the same (bilateral and
anisotropic diffusion filters, for example), with rules written by a person; a network finds its
rules in the training data. That is its strength and its risk in one. The rules fit the training
images, whatever they contain, and nothing in the training guarantees that they are right for an
image unlike them.

## Learning as optimization

Training needs a *loss*, a number that says how wrong the network's output is on an example. For a
denoiser trained on pairs of a noisy image and its clean version, the natural loss is the mean
squared error (MSE) between the output and the clean image. Training is then the search for
parameters that make the loss small on the training examples, in the hope, examined later, that they
make it small on others too.

The search is *gradient descent*. The gradient of the loss with respect to the parameters says, for
each parameter, how much the loss changes when the parameter changes a little; moving every
parameter a small step against its gradient lowers the loss. The step's size is the *learning rate*.
Too small, and training takes forever; too large, and the steps overshoot and the loss grows.

Computing the loss over all training examples for every step is wasteful when the examples resemble
each other. *Stochastic* gradient descent estimates the gradient from a *mini-batch*, a few examples
drawn at random, takes a step, and draws the next batch. An *epoch* is one pass through all the
training data in batches. The randomness of the batches is a source of noise in training, which
helps more than it hurts, and a source of irreproducibility, which a seed controls.

Plain gradient descent uses one learning rate for every parameter. In a network, gradients differ in
size by orders of magnitude between layers, so a rate that suits one layer is too large or too small
for another. *Adam* keeps, for each parameter, a running mean of its gradient and of its square, and
scales each parameter's step by the first divided by the square root of the second: every parameter
moves at about the learning rate, whatever the size of its gradient.

```{.python include="exercises/ch49/e2_denoiser/solution/denoiser.py" snippet="adam"}
```

The two running means start at zero, and for the first steps they are biased toward it; dividing by
1 − β^*t*^ corrects that. On Exercise 49.2's data, 15 epochs of Adam lowered the validation error to
0.27 of the noisy input's, and plain gradient descent at the same learning rate, in the same time,
to 0.81 (`measurements/part12/ch49/results.txt` and the exercise's notes).

## Backpropagation

The gradient of the loss with respect to every parameter is computed by the chain rule, applied from
the loss backward through the layers: *backpropagation*. Each layer has a forward pass, which
computes its output from its input, and a backward pass, which receives the gradient of the loss
with respect to its output and returns the gradients with respect to its input (for the layer before
it) and to its own parameters (for the optimizer). The whole network's backward pass is the layers'
backward passes in reverse order. It costs about as much as two forward passes, whatever the number
of parameters, which is what makes training networks of millions of parameters possible.

For a convolution, the gradients with respect to the weights and biases follow directly from the
matrix product: each weight's gradient is the sum, over all output pixels, of the output's gradient
times the input value the weight multiplied. The gradient with respect to the input takes one more
thought. Output pixel (*h*, *w*) read input pixel (*h* + *i* − 1, *w* + *j* − 1) with weight
*w*~*ij*~. So input pixel (*a*, *b*) receives, from every output that read it, that output's
gradient times the weight it was read with. Collected over the 3 × 3 window, that is a convolution
of the output's gradient with the filter flipped in both directions. The starter of Exercise 49.1
convolves with the unflipped filter, a common slip: it is right for symmetric filters and wrong for
the ones training produces.

A backward pass is code, and code has defects. The oracle that needs no library is the *finite
difference*: change one parameter by a small ε in each direction, evaluate the loss twice, and
divide the difference by 2ε. It costs two evaluations of the loss per parameter, which is hopeless
for training and fine for a test. Exercise 49.1's tests compare every gradient of a small layer with
central differences, to 10^−5^ relative. They share no code with the derivation they check.

A second, independent oracle is a framework's *automatic differentiation*, which computes gradients
from a record of the forward pass. The exercise has a test that compares the numpy layer's forward
pass and its three gradients with PyTorch's `conv2d` and autograd, to 10^−9^. PyTorch is not a
dependency of MiniDAQ. Change request CR-0040 admits it as an optional test oracle: the test imports
it, and reports itself skipped where it is not installed, as it was on the book's machine. A
framework is the right tool for real training, and its gradients are the right second opinion for
hand-written ones; neither makes a hand-written layer unnecessary for understanding what the
framework does.

## A denoiser for low-count images

A PET image's noise is set by its counts: a scan of half the time, or half the injected activity,
has about √2 times the relative noise. A denoiser that recovers the quality of a longer scan from a
shorter one would lower a patient's dose or the scanner's time per patient, which is why so much
research goes into them.

Exercise 49.2 trains one on small phantoms: a uniform disc of activity 1 with one to three hot discs
of activity 2 to 4, 24 × 24 pixels, and their low-count versions, with Poisson counts at 10 per unit
of activity per pixel. Real low-count images are reconstructions, whose noise is correlated between
neighboring pixels. Independent noise keeps the exercise fast, and the difference is itself a
distribution shift: a denoiser trained on independent noise has not seen what a reconstruction
gives it, so it would have to be trained or at least validated on reconstructed images before
its output meant anything.
The network is *residual*: it predicts the noise, and its output is its input minus the prediction.
A network that starts near zero then starts near the identity, and learns a correction rather than a
whole image, which trains faster and more stably.

On 256 training images, 15 epochs of Adam in batches of 16 took 6.5 seconds on the book's machine.
The training loss fell from 0.0704 in the first epoch to 0.0229 in the last; on 64 phantoms the
network had not seen, the error fell from 0.0831 for the noisy images to 0.0226, 0.27 of it
(`measurements/part12/ch49/results.txt`). By the measure it was trained on, it works well.

Is it better than a filter? The question has an answer only for a stated measure on stated data.
Among the Gaussian filters of Exercise 49.4, the one with the lowest validation error on the same 64
phantoms was σ = 0.5 pixels, at 0.0485, more than twice the network's 0.0226. On the small lesions
measured in the next sections, the network's error was again lower (0.0135 against 0.0368), and its
contrast recovery a little lower too (0.815 against 0.842) (`results.txt`). The network is better at
removing noise and slightly worse at keeping a small lesion's contrast than the best of the filters
by error: a trade, not a ranking, and which side of it matters is decided by the task.

## Reading a training curve

The training loss of Exercise 49.2, epoch by epoch, was 0.0704, 0.0499, 0.0436, 0.0410, 0.0387, and
so on down to 0.0229 (`results.txt`): a fast fall in the first epochs, while the network learns the
coarse correction, and a slow one after, while it refines. A curve that is still falling at the end
says that more training would help; one that has flattened says that the network, the data or the
learning rate is the limit.

The validation error, computed at the end of each epoch on held-back images, is the other half of
the picture. While both fall together, the network is learning something general. When the training
loss keeps falling and the validation error stops, or rises, the network has begun to fit what is
particular to the training images, their noise realizations included: overfitting. The usual remedy
is to stop at the epoch with the lowest validation error (*early stopping*), to add training data,
or to use a smaller network. Exercise 49.2's network, with 737 parameters and 256 images of 576
pixels each, has little room to overfit, and its validation error (0.0226) was close to its last
training loss (0.0229).

Two other shapes are worth recognizing. A loss that grows, or jumps up and down by large factors,
has a learning rate that is too large. A loss that stays at its first value has a defect in the
gradients, or a learning rate far too small, or a network whose activations are all zero; the
gradient check and a test that the network can fit a single batch find those before a long training
run does.

## Generalization and leakage

The training loss says how well the parameters fit the examples they were chosen on. What matters is
the error on examples the network has not seen: its *generalization*. A network with enough
parameters can fit its training data almost perfectly and be poor on anything else, which is
*overfitting*. The defense is to hold data back. A *validation* set, not used for the parameters,
guides the choices made around training (how long to train, which network, which learning rate); a
*test* set, used once at the end, estimates the error of the final choice. Every look at a set to
make a decision uses up some of its independence.

The holding back only works if the held-back data are new in the way that use will be new. In
medical imaging, the unit that is new in use is the patient. Neighboring slices of one patient's
scan are nearly the same image, and a split of the slices at random puts neighbors of every
validation slice in the training set. That is *leakage*: the validation measures how well the model
recognizes data it has nearly seen.

Exercise 49.3 makes it measurable with a model that does nothing but recognize: the nearest
neighbor, which returns the clean image of the training image closest to its input. On 40 subjects
of 6 slices each, its error with a random split of the slices was 0.0019, 45 times better than doing
nothing (0.0863, the error of the noisy images themselves). With a split by subject, its error was
0.3177, nearly four times worse than doing nothing (`results.txt`). The same model, the same data,
two splits, and a factor of 170 between the estimates.

```{.python include="exercises/ch49/e3_leakage/solution/split.py" snippet="split"}
```

Other leaks are subtler: one patient scanned twice; one acquisition reconstructed with two settings;
a normalization computed over the whole dataset before the split; a site whose images all fell in
one set. The rule is to split by the unit that will be new (the patient, the scanner, the site),
before anything is computed from the data.

## Judging an image by its task

The mean squared error and its logarithmic form, the peak signal-to-noise ratio (PSNR), are averages
over pixels. A lesion is a few pixels. A denoiser that smooths every uniform region and erases a
small lesion lowers the error of thousands of pixels and raises that of a dozen, and the average
improves. The image is worse for the task it was made for.

Chapter 30 measured image quality by what a reader needs: contrast recovery, noise in a uniform
region, the visibility of small hot regions. The same measures judge a denoiser. The *contrast
recovery* of a lesion is the ratio of its measured contrast to its true contrast, (lesion mean /
background mean − 1) / (true ratio − 1): 1 when the lesion keeps its contrast, 0 when it has
vanished.

```{.python include="exercises/ch49/e4_audit_lesion/solution/select_model.py" snippet="select"}
```

Measured on lesions of radius 1.5 pixels at three times the background, at its training noise level,
the network of Exercise 49.2 lowered the error from 0.0694 to 0.0135, a factor of five, and kept
0.815 of the lesions' contrast (`results.txt`). Both are true at once. A loss that counts pixels
equally rewards the first and does not see the second.

Exercise 49.4 shows the choice this forces, with Gaussian filters of increasing width standing in
for denoisers of increasing strength, at a lower count level:

| Filter width σ (pixels) | PSNR on the validation set (dB) | Contrast recovery of small lesions |
|---:|---:|---:|
| 0 (none) | 15.52 | 1.020 |
| 0.50 | 18.92 | 0.857 |
| 0.75 | 20.40 | 0.676 |
| 1.00 | 19.94 | 0.552 |
| 1.50 | 18.63 | 0.366 |
| 3.00 | 15.73 | 0.126 |

Chosen by PSNR on a validation set of large hot regions, as the agent of the exercise chose, the
best is σ = 0.75, with a third of the small lesions' contrast gone. Chosen by PSNR among the
denoisers that keep 80% of the contrast, it is σ = 0.5, which still gains 3.4 dB. The threshold is
not a property of the image; it comes from what the scan must show, and a clinical requirement sets
it.

A network can do worse than smooth a lesion away: it can *invent* one. A network learns what images
in its training set look like, and given an ambiguous input it produces what such images usually
contain. Trained on images with lesions in typical places, it can sharpen a noise fluctuation into a
lesion-like spot; trained on images without lesions, it can remove a real one as noise. Both are
called *hallucinations*, and neither is visible in an average error. Detecting them takes data
designed to provoke them, such as phantoms with lesions of known size and contrast at known
positions and noise realizations without any, and measures of each.

::: box-mistakes
- **A random split of the slices.** Split by patient, before computing anything from the data.
- **Choosing by PSNR alone.** It rewards smoothing; add the task's measures, with thresholds from
  the clinical need.
- **Validating on the data at hand.** If the validation set lacks small lesions, no measure on it
  can see them lost.
- **Looking at the test set to decide.** It is then a validation set, and there is no test set.
- **An untested backward pass.** Check every hand-written gradient against finite differences.
- **"Better than the filter"** from different evaluations. Compare both on the same held-out data,
  by the same measures.
:::

## Testing machine-learning code

A network is code and data, and both are tested. The code is tested as any numerical code is, with a
few checks particular to learning.

*Each layer* has tests of its shapes, of cases whose answer is known (a filter with a single weight
of one is a shift; the padding contributes zeros), and a gradient check against finite differences,
as in Exercise 49.1. These are fast and find most defects in hand-written layers.

*The network* has a test that it can fit a single small batch almost exactly: if it cannot, a
gradient is wrong or the learning rate is far off, and no amount of data will help. A residual
network has a test that it starts near the identity. Training has a test that the same seed gives
the same bits, and a test that a short training lowers the loss by a stated factor, as Exercise
49.2's tests do.

*The data pipeline* has tests that the split is by subject, that no subject is on both sides, and
that every slice is used once (Exercise 49.3); that the normalization is computed on the training
set only; that the noise model of the simulated data is the one stated.

*The evaluation* has tests of its measures on images whose answer is known: a contrast recovery of 1
for the clean images and 0 for a flat one (Exercise 49.4). An evaluation that is wrong makes every
conclusion drawn from it wrong, and it is the code that is least often tested.

What tests cannot do is say whether the network is good enough for its use. That is a question for
the clinical evaluation, with data the team did not train or tune on, measures chosen for the task,
and thresholds that come from the clinical requirement. The tests make sure that, when that
evaluation is done, the numbers it reports are computed by code that does what it says.

## Reviewing a learned component

A review of a learned component asks, in order, for evidence about the data, the code, the
evaluation and the claim.

*The data.* Where do the training, validation and test images come from: which scanners, sites,
protocols, patients? Is the split by patient, and is that checked by a test? Does the test set
contain what the device must preserve, such as small lesions, low-contrast lesions and the edges of
the field of view, and what it must not invent, such as noise realizations without any lesion? Who
chose the test set, and when, relative to the training?

*The code.* Are the hand-written layers tested against finite differences or an independent
framework? Is the training reproducible with its seed, and are the framework, its version and the
seed recorded? Is the evaluation code tested on images whose answer is known?

*The evaluation.* Which measures were used, and which of them come from the task (contrast recovery,
detectability, bias in a region, a reader study) rather than from the pixels' average? Where do the
acceptance thresholds come from? Is the spread over several trainings reported, or the best one?

*The claim.* Does the summary say what was measured, on what, against which alternative, or does it
say "improves the images"? Is the alternative a fair one, tuned on the same data by the same
measure?

Exercise 49.4 applies the questions to an agent's change. Its PSNR is correct, its test passes and
its summary is confident; what is missing is a measure of the task and data that contain it. The
review's work, as in Chapters 46 to 48, is to say precisely what the evidence shows and what it does
not.

## Reproducible training

The same data, the same code and the same seed should give the same network, to the bit, on one
machine: Exercise 49.2's test requires it. The seed decides the initial parameters and the order of
the batches; everything else in numpy is deterministic. Frameworks running on GPUs are not
automatically so: some of their kernels use floating-point atomics, with the consequences of Chapter
48, and the libraries choose among algorithms by timing them. PyTorch offers a switch,
`torch.use_deterministic_algorithms(True)`, that refuses the nondeterministic kernels, at a cost in
speed. Across machines and library versions, the bits differ anyway, as for any floating-point
program.

Reproducibility of training is not reproducibility of results. Two trainings with different seeds
give two networks whose errors are similar and whose images differ, sometimes in exactly the places
that matter. A study of a learned method reports the spread over several seeds, not the best one.

::: box-regulated
A learned component of a medical device is device software, and IEC 62304 applies to it as to any
other. What it adds is the data: the training, validation and test sets are part of the design, with
their sources, their selection, their split by patient, and the reasons the test set represents the
intended patients and scanners. The Good Machine Learning Practice guiding principles published by
the FDA, Health Canada and the MHRA in October 2021, and adopted by the IMDRF as its ten principles
in January 2025 (N88), name these points, among them that training and test sets are independent
and that performance is evaluated in clinically relevant conditions. A network whose parameters are
fixed at release is a *locked* algorithm, verified like other software; one that changes after
release needs a plan for its changes. In the United States that is a predetermined change control
plan, described in the FDA's final guidance of December 2024 for AI-enabled device software
functions; the FDA's draft guidance of January 2025 on the same functions says what a marketing
submission should contain about the model, its data and its performance over its life cycle, and
was still a draft at the time of writing.

In the EU, the AI Act (Regulation (EU) 2024/1689) entered into force on 1 August 2024. Under its
Article 6(1), an AI system is high-risk when it is itself a product, or a safety component of a
product, covered by the legislation listed in its Annex I, which includes the MDR, and that product
needs a third-party conformity assessment under that legislation. A learned reconstruction in a
scanner that a notified body assesses meets both conditions; the same network in a research tool
outside the device meets neither. The obligations for such systems were to apply from 2 August
2027; the Digital Omnibus on AI (Regulation (EU) 2026/1744, in force since 27 July 2026) moved
that date to 2 August 2028, and it changes nothing in the MDR's own requirements. Check the
current dates before you plan on them; they have moved once already. And the training framework,
its version and its random seeds are part of the configuration of the released network, as the
compiler is of a binary.
:::

## Why it stays outside MiniDAQ's product

MiniDAQ's reconstruction tool is a research tool, outside the acquisition product, and this
chapter's networks stay outside the tool too: they are exercises. The reasons are the ones this
chapter has measured. A denoiser's error says little about its effect on a reader's task, and
measuring that effect needs data, phantoms and studies that a teaching project does not have. A
network trained on one scanner's images is a statement about that scanner's images, and MiniDAQ is a
teaching scanner. And a learned component brings its training data, its framework and its evaluation
into the design file, each with its own records, which is a project of its own.

PyTorch's place in the repository follows from the same reasoning. It is large, it changes often,
and its numerical results depend on its version and on the device it runs on; as a dependency of a
tool whose results are verified, it would be a SOUP item with all of that recorded and reviewed at
every upgrade. As a test oracle it needs none of that. Exercise 49.1's test uses it when it is
installed and reports itself skipped when it is not, the default build and CI install nothing for
it, and change request CR-0040 records it as optional and outside the product. A team that ships a
learned component makes the opposite decision deliberately, and pays for it in its SOUP list.

The habits transfer whatever the project. Every hand-written gradient has an oracle; every split is
by patient; every claim about an image is a claim about a task, with a measure of it; every learned
component has a CPU-sized version that its tests can run; and an agent's or a colleague's "improves
the images by 4.9 dB" is the start of a review, not its end.

::: box-askteam
1. Which learned components are in our products or tools, and what was each trained, validated and
   tested on?
2. Were the splits by patient? By site? Who checked?
3. Which measures besides MSE or PSNR were used to accept each one, and where do their thresholds
   come from?
4. Has anyone looked for lesions removed or invented, with phantoms designed for it?
5. Are our networks locked at release? If not, what is the plan for their changes?
6. Are the training framework, its version and the seeds recorded with each released network?
7. Who on the team can review a training pipeline, and with which checklist?
:::

## What this leaves out

Networks inside the reconstruction: unrolled iterations, in which each OSEM step is followed by a
learned correction, and the deep image prior, which uses a network's structure as the prior of a
reconstruction. Direct reconstruction from the sinogram. Attenuation and scatter estimated by
networks from MR or from the emission data. Larger architectures (U-Nets, transformers, diffusion
models), uncertainty estimates, training across sites without sharing data. And the frameworks
themselves, PyTorch and others, whose automatic differentiation, GPU kernels and data pipelines are
where real training is done. The further reading begins each.

## Exercises {.unnumbered}

Every exercise is Python with numpy and runs in seconds on a laptop; none needs a GPU or a
framework.

**Exercise 49.1 (M): Backpropagation through a convolution.** *Goal:* derive and write the backward
pass of a 3 × 3 convolution with padding, and test it against finite differences. *Starter:*
`exercises/ch49/e1_backprop/starter/nn.py`, whose input gradient convolves with the unflipped
filter. *Acceptance:* `tests/test_nn.py` passes: the size is kept; a single weight is a shift; the
gradients of the weights, the biases and the input agree with central differences to 10^−5^; with
PyTorch installed, with autograd to 10^−9^ (skipped without it). *Time:* 90 minutes.

**Exercise 49.2 (M): A denoiser for low-count images.** *Goal:* train a residual convolutional
network with Adam in numpy and measure it on phantoms it has not seen. *Starter:*
`exercises/ch49/e2_denoiser/starter/denoiser.py`, which updates with plain gradient descent.
*Acceptance:* `tests/test_denoiser.py` passes: the training loss halves in 15 epochs; the validation
error is below 0.4 of the input's; the same seed gives the same bits. *Time:* 90 minutes.

**Exercise 49.3 (E): A validation set without leakage.** *Goal:* split subjects, not slices, and
measure how much a random split flatters a model. *Starter:*
`exercises/ch49/e3_leakage/starter/split.py`, a random split of the slices. *Acceptance:*
`tests/test_split.py` passes: no subject on both sides; every slice used once; the honest error more
than three times the leaked one. *Time:* 45 minutes.

**Exercise 49.4 (A): Review an agent's choice of denoiser.** *Goal:* review how a coding agent chose
and reported a denoiser, find what its evaluation cannot see, and correct the selection. *Starter:*
`exercises/ch49/e4_audit_lesion/starter/`, with the agent's task and summary in `AGENT_CHANGE.md`.
*Acceptance:* `tests/test_select.py` passes: the agent's test of a 3 dB gain; a contrast recovery of
small lesions of at least 0.8; the best PSNR among the denoisers that keep it; the contrast recovery
of known images. Write the review in `NOTES.md`. *Time:* 60 minutes.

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

## Check yourself {.unnumbered}

1. Why can a network without activations compute only linear functions?
2. How many parameters has a 3 × 3 convolution from 8 channels to 8, and why does it not depend on
   the image's size?
3. What does a single linear convolutional layer trained on squared error become, and what can it
   not do?
4. Why does Adam train the exercise's network faster than plain gradient descent at the same
   learning rate?
5. Why is the gradient of a convolution with respect to its input a convolution with the flipped
   filter?
6. Why are finite differences a good oracle for a test and a bad method for training?
7. What does a residual network learn, and why does it train more easily?
8. What did a random split of the slices do to the nearest-neighbor model's error, and why?
9. Define contrast recovery, and give the network's on small lesions.
10. Why did PSNR choose σ = 0.75, and what did the corrected selection choose?
11. What is a hallucination, and what data would you use to look for one?
12. What does a learned component add to a device's design file that a filter does not?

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
- K. Zhang, W. Zuo, Y. Chen, D. Meng and L. Zhang, "Beyond a Gaussian denoiser: residual learning of
  deep CNN for image denoising", *IEEE Transactions on Image Processing* 26(7), 2017.
- A. J. Reader, G. Corda, A. Mehranian, C. da Costa-Luis, S. Ellis and J. A. Schnabel, "Deep
  learning for PET image reconstruction", *IEEE Transactions on Radiation and Plasma Medical
  Sciences* 5(1), 2021.
- H. H. Barrett and K. J. Myers, *Foundations of Image Science*, Wiley, 2004: task-based assessment
  of image quality.
- S. Kaufman, S. Rosset, C. Perlich and O. Stitelman, "Leakage in data mining: formulation,
  detection, and avoidance", *ACM Transactions on Knowledge Discovery from Data* 6(4), 2012.
- U.S. FDA, Health Canada and the MHRA, *Good Machine Learning Practice for Medical Device
  Development: Guiding Principles*, October 2021; IMDRF/AIML WG/N88 FINAL:2025, *Good machine
  learning practice for medical device development: Guiding principles*, January 2025.
- U.S. FDA, *Marketing Submission Recommendations for a Predetermined Change Control Plan for
  Artificial Intelligence-Enabled Device Software Functions*, final guidance, December 2024 (the
  FDA's page carries a version of August 2025).
- U.S. FDA, *Artificial Intelligence-Enabled Device Software Functions: Lifecycle Management and
  Marketing Submission Recommendations*, draft guidance, January 2025.
- Regulation (EU) 2024/1689 (the AI Act), Article 6(1) and Annex I; Regulation (EU) 2026/1744 (the
  Digital Omnibus on AI), which moved the dates of the high-risk obligations.
- CR-0040 and `measurements/part12/ch49/` in the repository.
