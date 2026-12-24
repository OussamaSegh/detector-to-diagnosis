# The scientific Python package: analysis you can defend {#ch31}

::: box-why
The morning QC shows an energy resolution of 11.6%, better than last week's 12.1%. A colleague had
moved the fit range from 440 to 580 keV to 460 to 560 keV, and a rebuilt environment brought a newer
SciPy; the reports named neither code nor protocol. A number that is evidence, the daily check, a
detector module's acceptance, a verification report's figure, must be right (`curve_fit` is not, by
default, for a few hundred counts), reproducible and traceable. This chapter builds MiniDAQ's
analysis as a package with all three.
:::

**Before you start.** Chapter 12 (the MDQ-L1 list-mode format), Chapter 26 (the energy and time
calibration) and Chapter 29 (Python and C++ in one build). Some statistics: the Poisson
distribution, a likelihood, a chi-square test. Reading: about 3 hours. Exercises: 6.5 hours.
Milestone: 6 hours. If time is short, do Exercises 31.1 and 31.2.

## From scripts to a package

MiniDAQ's Python lived in `tools/` (Chapters 26 to 30), each tool with its own MDQ-L1 reader and
peak fits. A QC analysis differs: its output decides whether the scanner is used, and people who did
not write it read it. ADR 0026 records the choice of form.

A notebook is good for exploration but a poor QC record: its state depends on the order its cells
ran, a review sees base64 images, and the build never runs, types or lints it. Evidence belongs in a
package, which a notebook can import.

The package is `analysis/`, called `minidaq_analysis` when imported:

```text
analysis/
  pyproject.toml          the package: name, version, dependencies, entry point, tool settings
  requirements.lock       every package of the environment, at an exact version
  CMakeLists.txt          three CTest tests: pytest, mypy, ruff
  run_checks.py           runs one of them; skips (77) when the environment is not installed
  src/minidaq_analysis/
    listmode.py           MDQ-L2 and MDQ-L1 through a memory map
    fitting.py            histograms, models, Poisson maximum likelihood
    histograms.py         the histograms of a run, filled chunk by chunk
    rates.py              constancy and dip tests of a count rate
    report.py             the QC protocol, the checks, the report
    plots.py              figures with residuals
    provenance.py         manifests and the environment
    __main__.py           the program minidaq-qc
    py.typed              the package's type hints are part of its interface
  tests/                  pytest, one file per module, each test tagged with its requirement
```

Three choices in that tree:

- **The `src` layout**: tests import the package only as installed.
- **`pyproject.toml`** holds the metadata and the tools' settings. Its backend is scikit-build-core
  with CMake off; Chapter 32 turns CMake on for the projector's wheel.
- **`py.typed`**: the type hints are meant for callers' mypy.

### An environment you can rebuild

`pyproject.toml` states ranges: `numpy>=1.26`, `scipy>=1.11`, `matplotlib>=3.6`. Ranges suit a
library but are not an environment: two installs a month apart get different SciPy versions.

`requirements.lock` is the environment: every package, direct and indirect, at one exact version.
It holds NumPy 2.5.3, SciPy 1.18.1, Matplotlib 3.11.2 and the nine packages Matplotlib needs besides
NumPy. It also holds pytest, mypy and ruff with theirs, Numba and llvmlite, and scikit-build-core.
CI's job `python` installs exactly that in a virtual environment. It runs `pip check` and the three
CTest tests with `MINIDAQ_ANALYSIS_REQUIRED=1`, so a missing package fails; elsewhere they skip with
status 77.

Every locked package is SOUP of a tool: none ships, but its results become evidence. The SOUP list's
section 2 pins them by the lock file; the tool list records what each is trusted for, from the
package itself (TL-33) to Numba. Every upgrade is a change with a SOUP review, and the wheels are
for one Python version.

## Reading runs larger than memory

A scanner run is many list-mode files of up to 1 GiB each. The corrections tool's reader,
`tools/recon/listmode.py`, decodes a whole file in memory: fine for a short run, not for a long one
on a laptop.

### Structured dtypes: the format, in NumPy

An MDQ-L2 record is 20 bytes of little-endian fields with no padding: the 16 bytes of the MDQ-L1
record plus, since release 3.0, each single's readout node (Chapter 41). NumPy describes both
exactly:

```{.python include="analysis/src/minidaq_analysis/listmode.py" snippet="dtypes"}
```

An array of `RECORD` is the file's bytes seen as records; `records["crystal_a"]` is a view with a
stride of 20 bytes. Each field's `<` says little-endian, so the reader works on a big-endian machine
too. The `assert` checks the sizes against the specification, since one wrong width would shift
every later field; the reader picks the dtype from the file's major version and refuses any other
record size.

### A memory map, block by block

`ListModeFile` maps the file with `mmap`: the operating system makes its bytes addressable without
reading them, and pages them in as they are touched. Opening reads the file header (32 bytes of
fixed fields, the JSON metadata padded to a multiple of 8 bytes, and a CRC), then walks the block
headers. The checks of one block, from `_walk_blocks` in
`analysis/src/minidaq_analysis/listmode.py`:

```{.python include="analysis/src/minidaq_analysis/listmode.py" from="h = np.frombuffer(self._map, dtype=BLOCK_HEADER" to="records CRC\")"}
```

The walk checks everything the format states, from each block's magic and CRCs to a closing block
with nothing after it; any failure is a `FormatError` naming the file, block and reason. A truncated
file is an error, not a shorter run (Exercise 12.5).

A block's records are a NumPy view of the mapped bytes, no copy:

```python
np.frombuffer(self._map, dtype=RECORD, count=count, offset=offset)
```

The view is valid because each block's records follow its 32-byte header at an offset that is a
multiple of 4, the alignment of the widest field.

`chunks()` gives the coincidences of consecutive whole blocks, about a million records at a time,
decoded:

```{.python include="analysis/src/minidaq_analysis/listmode.py" snippet="chunks"}
```

Decoding applies the format once, in one place: the delayed bit, tags (crystal 0x7FFF), block base
times and energies in 1/32 keV. A `Run` joins the files its run record lists and checks that only
the last ends with "end of run", so a missing middle file is an error.

### Where the memory goes

`measurements/ch31/analysis.txt` reads a synthetic 1 GiB file (67 million records) five ways, each
in a fresh process, three times. The file is MDQ-L1, measured before release 3.0; an MDQ-L2 file of
the same size holds a fifth fewer records, 20 bytes each instead of 16:

| Reader | Time, s (median) | Private memory, MiB | File pages, MiB |
|---|---:|---:|---:|
| Corrections tool, `read_file` (whole file decoded) | 7.7 | 6,038 | 17 |
| `ListModeFile.coincidences()` (mapped, decoded whole) | 3.0 | 3,777 | 1,042 |
| `RunHistograms` over chunks, with pair counts | 13.9 | 1,286 | 1,067 |
| `RunHistograms` over chunks, without pair counts | 6.6 | 179 | 1,067 |
| Open and check every payload CRC, decode nothing | 0.6 | 15 | 1,040 |

Private memory is what the process allocated; file-backed pages are the mapped file in the page
cache, which the kernel drops first under pressure. Mapping 1 GiB always shows about 1 GiB of file
pages, so the private memory decides whether the pass fits on a laptop.

Decoding the whole file through the map costs 3.7 GiB: 29 bytes per record, 1.8 GiB, held twice by
`coincidences()` as chunks and their concatenation. The chunked pass costs 179 MiB, as it would for
a 100 GiB run. Pair counts grow with the run, not the chunk: an extended source has tens of millions
of distinct crystal pairs. The first version also re-sorted the growing total after every chunk, for
minutes; merging every sixteen chunks fixed that, and `count_pairs=False` skips them.

The CRC check of the whole file takes 0.6 s from the page cache, so `verify=True` is the default: a
damaged block is an error at open. Figure [](#fig-ch31-readers) puts the five readers on one plane.

```{.figure #fig-ch31-readers src="book/figures/plots/ch31/readers.py" caption="Five ways to read a 1 GiB list-mode file: the median time against the private memory each needs. The chunked pass without pair counts holds 179 MiB whatever the size of the run." alt="Scatter on a log memory axis. The whole file in memory: 6,038 MiB, 7.7 s. Mapped and decoded whole: 3,777 MiB, 3.0 s. Chunks with pair counts: 1,286 MiB, 13.9 s. Chunks without pair counts: 179 MiB, 6.6 s. Mapped with CRCs only: 15 MiB, 0.6 s. A dotted line marks the file's 1,024 MiB." width="75%" inputs="measurements/ch31/analysis.txt"}
```

## Fitting counts

A QC report reduces histograms to a few fitted numbers, each with an uncertainty: a limit of 14% on
the energy resolution means one thing for 13.9% ± 0.04% and another for 13.9% ± 1%.

### A model of expected counts per bin

A bin's model gives the expected number of events between its edges, not the density at its center
times its width. For a Gaussian the error function gives the integral exactly. The models built on
it follow in `analysis/src/minidaq_analysis/fitting.py`:

```{.python include="analysis/src/minidaq_analysis/fitting.py" from="def gaussian_counts(" to="dtype=np.float64)"}
```

It matters when bins are not small against the peak: a 300 ps peak in 20 ps bins is fine either way,
a 1.2 keV feature in 1 keV bins is not.

The background is a straight line, with a trap: written as `b0 + b1 * x`, it can go negative at one
end even with both parameters bounded, which a Poisson likelihood cannot take. `gaussian_plus_line`
writes the line by its values at the two ends, `b_low` and `b_high`, both bounded at zero.

### Why least squares weighted by the counts is wrong

The usual histogram fit is `curve_fit(model, x, n, sigma=np.sqrt(n))`, which minimizes Neyman's
chi-square, the sum of `(n - mu)^2 / n`. Each bin's variance comes from the very count being fitted,
so a bin that fluctuated low gets a large weight and pulls the fit down. Empty bins need a fudge
(MiniDAQ's code uses one count) and still pull. The result is biased low, more so as counts per bin
fall.

`measurements/ch31/analysis.txt` measures it: a Gaussian peak at 511 keV with sigma 26 keV on a flat
background, fitted from 440 to 580 keV in 1 keV bins, 400 histograms for each number of counts:

| Counts in the peak | Counts per bin at the top | Area bias, Neyman | Area bias, Poisson | Area pull SD, Neyman | Area pull SD, Poisson |
|---:|---:|---:|---:|---:|---:|
| 100 | 1.5 | -32.2% | -5.4% | 0.82 | 0.88 |
| 300 | 4.6 | -34.1% | -3.0% | 1.53 | 0.86 |
| 1,000 | 15.3 | -13.3% | -0.4% | 1.26 | 0.87 |
| 3,000 | 46.0 | -2.4% | -0.1% | 0.93 | 0.97 |
| 10,000 | 153.4 | 0.0% | +0.2% | 0.98 | 0.99 |
| 100,000 | 1,534 | 0.0% | 0.0% | 0.95 | 0.95 |

At 1,000 counts, a short QC peak or one crystal's spectrum, least squares underestimates the area by
13%, and its estimates spread 1.26 times what its errors say. At 10,000 counts the fits agree, which
is why the bias goes unnoticed. At 100 counts even maximum likelihood is a few percent biased: no
fit makes 1.5 counts per bin into a precise width. Figure [](#fig-ch31-fits) draws the table.

```{.figure #fig-ch31-fits src="book/figures/plots/ch31/fits.py" caption="Least squares weighted by the counts against Poisson maximum likelihood, 400 histograms per point. Left, the bias of the fitted area; right, the spread of the area's pull, which is 1 when the reported errors are right." alt="Left: area bias in percent against counts in the peak from 100 to 100,000 on a log axis. Neyman least squares is minus 32% at 100 and minus 34% at 300, minus 13% at 1,000, and near 0 from 10,000. Poisson likelihood is minus 5% at 100 and near 0 from 1,000. Right: pull SD; Neyman reaches 1.53 at 300 counts, Poisson stays between 0.86 and 0.99." width="100%" inputs="measurements/ch31/analysis.txt"}
```

### Poisson maximum likelihood

The right fit for counts maximizes the Poisson likelihood of the histogram, that is, minimizes the
deviance:

D = 2 sum over bins of (mu - n + n ln(n / mu)), with n ln(n / mu) taken as 0 where n = 0.

The deviance is minus twice the log likelihood plus a constant (the Cash statistic); empty bins
contribute exactly `2 mu`. When most bins expect several counts, the minimum deviance is roughly
chi-square with bins minus parameters degrees of freedom, so `D / ndf` near one says the model fits.

The package minimizes it by Fisher scoring, Newton's method with the expected curvature. One step
of `_fisher_scoring` in `fitting.py`, before the step halving that follows it:

```{.python include="analysis/src/minidaq_analysis/fitting.py" from="score = jac.T @ (n / mu - 1.0)" to="return p"}
```

With `J` the derivative of the expected counts with respect to the parameters, the score
`U = J^T (n / mu - 1)` is the log likelihood's gradient and `I = J^T diag(1 / mu) J` the Fisher
information. A step solves `I step = U`. A step that does not lower the deviance is halved. A
parameter on a bound whose score pushes outward is held there, so a zero background is valid. And
the fit starts from the least squares solution when that is valid.

That start came from a failure: SciPy's L-BFGS-B from a guessed start stopped on one histogram at a
deviance per degree of freedom of 8.5, with the mean at 509.8 keV instead of 511. Fisher scoring
uses the problem's structure, and its convergence test means something: the deviance fall a full
step predicts, `U . step`.

A second failure: on seed 2 of the five QC runs below, the timing fit stopped with "fit cannot lower
the deviance" at a predicted fall of 8e-8. `J` comes from central differences, with a step of 1e-6
of the parameter's value, that value taken as at least 1e-3. The timing mean was 0.016 ps, so its
step of 1.6e-8 ps was lost in rounding, and the Newton step pointed uphill. A floor of 1e-5 of a
unit (`_step` in `fitting.py`) fixed it: the fit converges with a predicted fall of 7e-12. A fit no
step can improve is accepted once its predicted fall is below 5e-5; one stuck far from its minimum
still raises.

The regression test is that run's real timing histogram, `analysis/tests/data/timing-seed2.json`; a
synthetic one of the same size did not fail, because its mean was not close enough to zero.

Better derivatives broke another test, rightly:
`test_a_fit_that_cannot_work_raises_instead_of_returning_a_number` fits a Gaussian to a flat
histogram. With the new step it returned a mean of 511 ± 5e12 keV instead of raising: it had
passed by accident. The fit now raises when a parameter's error exceeds everything its bounds allow.

### Errors from the Fisher information

For enough counts, the covariance of a maximum likelihood estimate is the inverse of the Fisher
information at the minimum. The end of `fit` in `fitting.py`, after the Poisson fit:

```{.python include="analysis/src/minidaq_analysis/fitting.py" from="# The inverse of the Fisher information, J^T" to="than its bounds\")"}
```

Each standard error is the square root of a diagonal element of the inverse, not of one over `I`'s
diagonal: the inverse accounts for the strong correlations of a peak on a background (Exercise
31.2).

A test checks the errors through pulls, (estimate - truth) / error, over many synthetic histograms:
`test_the_errors_are_the_spread_of_the_estimates` requires, as SRS-ANA-002 states, a mean between
-0.15 and 0.15 and a standard deviation between 0.85 and 1.15. The Neyman fit fails it at low
counts.

A derived quantity's error propagates the covariance. The energy resolution is
`2.3548 sigma / mean`, with error `sqrt(g^T C g)`, where `FitResult.derived` computes the gradient
`g` numerically; `test_derived_errors_include_the_correlation` checks it.

A fit that does not converge raises `RuntimeError`, never a flag a caller may forget: "the run
cannot be analyzed" instead of a plausible wrong number.

## The time difference that does not fold

The coincidence time resolution (CTR) is the FWHM of the time difference between a true
coincidence's two singles. MDQ-L1 stores `dt_ps` as later minus earlier, never negative, so its
histogram folds the peak onto itself: neither its width nor its center means anything. The fix
orders the pair by something other than time:

```{.python include="analysis/src/minidaq_analysis/histograms.py" snippet="signed_dt"}
```

The lower-numbered crystal's time minus the higher-numbered one's is signed and shows the whole
peak, centered on the source's time of flight. Delayed coincidences, their delay removed, show the
randoms' flat distribution, so the timing fit is a Gaussian on a flat background.

One pass, chunk by chunk, fills all the run's histograms, including counts per crystal and per 10
ms. Histograms add, so the result does not depend on how the run was cut
(`test_the_histograms_do_not_depend_on_the_chunks`, chunk sizes from 1 to the whole file). The pass
also counts coincidences out of time order. Figure [](#fig-ch31-fold) shows the difference on
simulated prompts.

```{.figure #fig-ch31-fold src="book/figures/plots/ch31/fold.py" caption="The time difference that does not fold, on prompts drawn with a fixed seed. Stored as later minus earlier, the peak is folded onto its other half; ordered by crystal number, it is whole, with its center and its width." alt="Two histograms of time difference from minus 1000 to 1000 ps. The folded one, in grey, starts at 0 and is twice as high and half as wide. The signed one is a symmetric peak centered on 0 with a 300 ps FWHM marked by a double arrow." width="80%"}
```

## Is the rate constant?

A QC acquisition of a long-lived source should have a constant prompt rate; a drift or drop means a
block stopped sending, data were lost, or the source moved. Two tests look for different failures:

```{.python include="analysis/src/minidaq_analysis/rates.py" snippet="rate_check"}
```

The dispersion test asks whether the counts per bin vary more than Poisson counts would. The sum of
`(n - mean)^2 / mean` is chi-square with one fewer degree of freedom than bins. So `p_constant` is
uniform for a constant rate, and at a limit of 0.001 one good run in a thousand fails.
`test_a_constant_rate_is_rejected_at_the_stated_rate` checks over 2,000 synthetic runs that 5% fall
below 0.05.

One bin that lost 16% adds little to a sum over 200 bins, so the dip test takes the Poisson
probability of the lowest bin's count, times the number of bins (a Bonferroni correction). At 1,000
counts per bin, one lost block of 160 gives a p far below 0.001, as SRS-ANA-004 requires. The last,
partial bin is left out. Figure [](#fig-ch31-rate) runs both tests on a constant run and on one with
a lost block.

```{.figure #fig-ch31-rate src="book/figures/plots/ch31/rate.py" caption="Is the rate constant? Two synthetic runs of 200 bins of 10 ms, drawn with a fixed seed, checked with the package's own check_rate. One bin that lost a block of 160 prompts is plain to the dip test and only marginal to the dispersion test." alt="Two step plots of prompts per 10 ms over 2,000 ms, around 1,000 with a shaded band of 3 SD. The constant run has p constant 0.28 and p dip 0.036. The second has one bin near 1,200 ms dropped to 793, labelled the dip, with p constant 0.007 and p dip of about 1e-9." width="100%" inputs="analysis/src/minidaq_analysis/rates.py"}
```

## The QC report

The checks, their limits and the fit ranges are in a protocol file, TOML read by the standard
library's `tomllib`, with a built-in default:

```{.python include="analysis/src/minidaq_analysis/report.py" snippet="protocol"}
```

The report records the protocol's name and version. A site tightens a limit by writing a file, not
code. These limits come from the simulator; a real scanner's come from its specification and
baseline (Chapter 30, ask your team).

`quality_control` fills the histograms, fits, and turns every result into a check with its value,
error, limit and verdict. The photopeak's three checks are below; the timing, rate and record
checks follow the same pattern in `analysis/src/minidaq_analysis/report.py`:

```{.python include="analysis/src/minidaq_analysis/report.py" from="e = fitting.fit_photopeak(h.energy_histogram()" to="_reduced(e) <= max_reduced))"}
```

Two checks are not about the detector: the prompts in the files must equal the run record's count,
and no coincidence may be out of time order. A deviance per degree of freedom above 2 also fails:
the width is then not a resolution.

The box gives the steps of a QC run.

::: {.box-steps #steps-ch31 title="On the job: run the QC on an acquisition"}
1. **Choose the protocol file** whose limits apply, as above.
2. **Run `minidaq-qc RUN.run.json OUT_DIR`.** It writes `report.json`, `report.md`,
   `provenance.json` and three figures with residuals.
3. **Branch on the exit status.** It is `0` when every check passes and `1` when one fails. It is
   `2` when the run cannot be analyzed, with no report, since a report with a missing number reads
   like a pass.
4. **Keep `provenance.json` with the report** ("Provenance").
:::

### Five runs of the simulator

`measurements/ch31/analysis.txt` runs the QC on five 2-second acquisitions of the simulator's point
source (seeds 1 to 5, about 135,000 prompts each). The simulated detector has 12% FWHM energy
resolution at 511 keV and blurs each single's time to give pairs 300 ps FWHM:

| Seed | Result | Photopeak, keV | FWHM/E, % | CTR FWHM, ps | Timing center, ps |
|---:|---|---:|---:|---:|---:|
| 1 | pass | 511.09 ± 0.07 | 11.964 ± 0.037 | 303.2 ± 0.6 | +0.60 ± 0.35 |
| 2 | pass | 510.87 ± 0.07 | 11.955 ± 0.037 | 303.0 ± 0.6 | +0.02 ± 0.35 |
| 3 | pass | 511.01 ± 0.07 | 11.999 ± 0.037 | 303.9 ± 0.6 | +0.38 ± 0.35 |
| 4 | pass | 511.02 ± 0.07 | 11.963 ± 0.036 | 303.9 ± 0.6 | +0.34 ± 0.35 |
| 5 | pass | 510.99 ± 0.07 | 11.993 ± 0.037 | 302.9 ± 0.6 | +0.95 ± 0.35 |

The energy resolution comes back as 11.975%, within its error of the simulator's 12%. The five
values spread by 0.020% against a reported error of 0.037%, too few draws to call a disagreement
(their standard deviation is below 0.55 of the true one about one time in eight).

The CTR comes back as 303.4 ps ± 0.6: the extra 3 ps come from the depth of interaction. With `--ctr 0` the
simulator's time differences have a standard deviation of 101 ps. Most of it is in long tails
(quartiles at -14 and +14 ps) that a fit of the core barely weighs. So it adds 3 ps, not the 83 ps
that adding variances suggests.

The timing centers average +0.46 ps, about three standard errors from zero and fifty times below the
25 ps limit; the cause was not investigated, and the measurement says so instead of rounding it
away. Figure [](#fig-ch31-qc) shows the two resolutions seed by seed.

```{.figure #fig-ch31-qc src="book/figures/plots/ch31/qc.py" caption="The QC report on five runs of the simulator's point source. The energy resolution comes back within its errors of the simulator's 12%; the CTR is 3 ps above 300, many errors away, and the depth of interaction explains it." alt="Left: FWHM over E in percent for seeds 1 to 5, between 11.95 and 12.00 with error bars of 0.037, around a dashed line at 12. Right: CTR FWHM in ps for seeds 1 to 5, between 302.9 and 303.9 with error bars of 0.6, all above a dashed line at 300." width="100%" inputs="measurements/ch31/analysis.txt"}
```

## Provenance

When a check fails or an auditor asks how a QC number was obtained, the first questions are which
data and which code. `provenance.json` answers both; `manifest_id` and `verify_manifest` follow
`make_manifest` in `analysis/src/minidaq_analysis/provenance.py`:

```{.python include="analysis/src/minidaq_analysis/provenance.py" from="def make_manifest(" to="\"files\": files}"}
```

The manifest lists every input by relative path, size and SHA-256; `verify_manifest` later names
each missing or changed file, and the manifest's own SHA-256 names the dataset. The environment
record holds the package version, the git commit (with `-dirty` for local changes), the library
versions, the platform, the command line and the time.

The manifest proves which bytes were read, not who wrote them: this is the threat model's gap "QC reports
are not signed" (DVC and similar tools do this for many datasets). Release 1.3.0 narrowed it: with
`--keys` the tool refuses a run whose signed record or files do not verify, and with `--sign` it
signs the report's files (Chapter 25, ADR 0034). Figure [](#fig-ch31-provenance) shows what the
report records.

```{.figure #fig-ch31-provenance src="book/figures/tikz/ch31/provenance.tex" caption="A QC report's provenance. The manifest names the bytes that were read and the environment the code that read them; the manifest's own digest names the dataset in one string." alt="The run's files feed a manifest of each file's path, size and SHA-256, whose own SHA-256 is the dataset id. An environment record holds the package, the git commit and the library versions. Both go into provenance.json beside report.json, report.md and three figures. Notes say verify_manifest later names every missing or changed file, and that the report is signed only when the tool is run with --sign." width="90%"}
```

## Is a loop worth compiling?

NumPy is fast on whole-array operations and slow on loops with a decision per element; the
per-crystal timing histogram, one count per entry into a 2D histogram, is in between. Exercise 31.3
writes it in C++ behind pybind11, and `measurements/ch31/histogram-speed.txt` compares four
implementations on 10 million entries, one thread:

| Implementation | Time, ms | ns per entry | Against NumPy |
|---|---:|---:|---:|
| Python loop (1 million entries) | 165 | 165 | 0.10x |
| NumPy: `floor_divide` and one `bincount` | 169 | 16.9 | 1x |
| Numba `@njit`, after a 0.26 s compilation | 19 | 1.9 | 8.7x |
| C++ through pybind11 | 39 | 3.8 | 4.4x |

All four give the same counts. NumPy makes four temporary arrays of 10 million entries, each a full
pass through memory, so the compiled loops beat it four to nine times. The C++ is twice as slow as
Numba for reasons outside the language. Built outside the project it took 32 to 34 ms with GCC and
28 ms with Clang. With a 32-bit division instead of a 64-bit one, as LLVM emits when the operands
fit, GCC took 26 ms against 22 ms for Numba. A loop is not faster for being in C++.

This package needs none of them: 0.2 s of NumPy per 10 million coincidences is small next to reading
them. Before compiling, ask Chapter 29's question: what does the profile say, and what does the
speed cost?

::: box-regulated
- **A tool whose output is evidence.** The package is tool TL-33, validated like Chapter 20's test
  tools, with tests that show it can fail; it is not part of the device
  (ask your team how your organization classifies analysis tools).
- **Requirements a test can check.** SRS-ANA-001 to SRS-ANA-006 state the reader's refusals, the
  fit's error bounds, the time difference, the rate tests, the report's checks and exit statuses,
  and the manifest; each test carries its requirement's tag.
- **A hazard of the tool.** H-14, a QC report that passes a degraded detector or a run that lost
  data, is controlled by RC-45 (tested Poisson fits, the signed time difference, an error when a fit
  fails) and RC-46 (complete runs only, the rate checks, the prompt count, the protocol's limits,
  the exit status, provenance).
- **SOUP with a lock file.** The lock file pins every Python package for the SOUP list's section 2
  and the tool list; an upgrade is a change request with a SOUP review. CR-0017 records the change
  and ADR 0026 the decision; Conan, lmfit and Jupyter were proposed and not approved.
- **Records that can be traced.** A QC record naming its inputs by SHA-256 and its code by commit is
  what an auditor asks for (ask your team for the retention and format of QC records at
  your sites).
:::

::: box-mistakes
- **Changing a fit range without a new protocol version.** The number moves and nobody can tell
  why; a range is a limit like any other.
- **Checking only strong peaks by eye.** Least squares looks right there; test the fit at the counts
  a QC run really has.
- **A synthetic regression test.** When a real input failed, keep the real input as the test.
:::

::: box-askteam
1. Which analysis produces the QC and acceptance records, and is it versioned, tested and reviewed
   like product code?
2. Are peaks fitted by least squares or maximum likelihood, and were the errors checked with pulls?
3. Could you reproduce last year's QC report from what it records?
4. How is the analysis environment pinned, and who reviews an upgrade of NumPy or SciPy?
5. How is the time resolution measured, and on which time difference?
6. Which QC limits come from the specification and which from a baseline, and who may change them?
:::

## Exercises {.unnumbered}

**Exercise 31.1 (E): Coincidences per crystal pair, through a memory map.** *Goal:* count the prompt
coincidences of each crystal pair of an MDQ-L1 file (the 16-byte records of the files written before
release 3.0) through `np.memmap` and a structured dtype, without decoding records one by one.
*Time:* 45 minutes. Files:
`exercises/ch31/e1_pair_counts/`.

**Exercise 31.2 (M): A timing fit you can trust at low counts.** *Goal:* fit a Gaussian on a flat
background, integrated over each bin, by Poisson maximum likelihood with only NumPy, with errors
that are the real spread of the estimates. *Time:* 2 hours. Files: `exercises/ch31/e2_timing_fit/`.

**Exercise 31.3 (H): The per-crystal timing histogram in C++, behind a Python boundary.** *Goal:*
write the histogram in C++ called through pybind11, with the bin edges exactly those of NumPy and a
safe boundary. *Time:* 2 hours. Files:
`exercises/ch31/e3_histogram/`.

**Exercise 31.4 (M): The mean and spread of each crystal over a run read in chunks.** *Goal:* keep
the count, mean and variance of every crystal in one pass over a run read block by block, with the
numbers of two passes in memory. *Time:* 1.5 hours. Files: `exercises/ch31/e4_running_stats/`.

**Exercise 31.5 (A): Audit an agent's check of an output array.** *Goal:* an agent wrote the check
that decides whether a caller's NumPy array can take a projector's output in place; its tests pass,
and it says the check is exact. Decide which arrays a scientist really passes and whether the check
accepts each one it should. *Time:* 45 minutes. Files: `exercises/ch31/audit-output-array/`.

## MiniDAQ milestone: the analysis package {.unnumbered}

::: box-milestone
**Goal.** An analysis package reads runs of any size and fits by Poisson maximum likelihood with
tested errors. It writes a QC report checked against a protocol, with the provenance of every
input. It runs its tests, type checks and lint in CTest and CI from a pinned environment. **Start:** tag
`ch30`. **End:** tag `ch31`.
:::

1. Write change request CR-0017 and ADR 0026. Add SRS-ANA-001 to SRS-ANA-006 (SRS version 20), and
   the QC-report hazard (H-14) with its two risk controls. Add the lock file's packages to section 2
   of the SOUP list (version 14) and TL-33 to TL-36 to the tool list. Update the architecture
   description (version 17) and review the threat model (version 5).
2. Add `analysis/` with its `pyproject.toml`, `requirements.lock`, the modules and their tests, each
   test tagged with its requirement; add `analysis/CMakeLists.txt` and `run_checks.py`, and the CI
   job `python`.
3. Add `measurements/ch31/analysis.py` (the readers, the two fits, five QC runs, the run without
   time blur) and `measurements/ch31/histogram_speed.py`.
4. Add Exercises 31.1 to 31.4.

**Definition of done.** `ci/run_all.sh` is green on all six presets, and the CI job `python` passes
with every package required. Mypy in strict mode and ruff report nothing. The trace matrix shows
SRS-ANA-001 to SRS-ANA-006 tested, and five simulated runs pass the QC with the simulator's
resolutions. Every starter of the chapter fails. Tag `ch31`.

## Summary {.unnumbered}

- Analysis whose numbers are evidence lives in a tested, typed package with a lock file CI rebuilds.
- A memory-mapped, chunked pass checks every CRC and reads 1 GiB in 179 MiB.
- Least squares underestimates a 1,000-count peak by 13%; Poisson maximum likelihood is within 1%,
  with pulls near one, and a failed fit is an error.
- The CTR comes from the time difference ordered by crystal; the rate is tested for drift and dips.
- A versioned protocol, exit statuses and a SHA-256 manifest make a report traceable, not authentic.
  Trending over weeks is the site's QC program (Chapter 30, with its run rules).

## Further reading {.unnumbered}

- W. Cash, "Parameter estimation in astronomy through application of the likelihood ratio", *The
  Astrophysical Journal* 228 (1979) 939 to 947, for the Poisson likelihood statistic.
- S. Baker and R. D. Cousins, "Clarification of the use of chi-square and likelihood functions in
  fits to histograms", *Nuclear Instruments and Methods in Physics Research* 221 (1984) 437 to 442,
  for the bias of Neyman's and Pearson's chi-square and the likelihood ratio for histograms.
- G. Cowan, *Statistical Data Analysis*, Oxford University Press, 1998: maximum likelihood, the
  Fisher information, and error propagation.
- F. James, *Statistical Methods in Experimental Physics*, 2nd edition, World Scientific, 2006.

