# KDP listing: titles, descriptions, keywords and categories

The text to paste into KDP's "Details" page for each printed book and the eBook of *Detector to
Diagnosis*, First Edition. Checked on 2026-12-07 against KDP's help pages: the description holds
at most 4000 characters, tags included, and only `<p> <br> <b> <i> <em> <u> <h4> <h5> <h6> <ul>
<ol> <li>`; seven keyword slots of at most 50 characters; up to three categories; title and
subtitle together under 200 characters. Every description below is under 4,000 characters; the eBook's, the longest, lists every Part.

The paperback and the hardcover split the book differently (KDP binds at most 590 pages in an
8.5 x 11 in paperback on white paper and 550 in a hardcover), so a hardcover volume is not the same book as
the paperback volume of the same number. Their subtitles differ, so KDP does not link them as two
formats of one book. Give each its own ISBN (KDP's free ISBN is per format).

Fields common to every book:

| Field | Value |
|---|---|
| Language | English |
| Book title | Detector to Diagnosis |
| Author | Oussama Seghaier |
| Edition number | 1 |
| Publishing rights | I own the copyright and I hold the necessary publishing rights |
| Primary audience | Not sexually explicit; reading age left empty (adult, professional) |
| AI-generated content | Yes. KDP counts text "created by an AI-based tool" as AI-generated even after substantial edits, and that is this book's text: declare the text as AI-generated. The covers and figures are drawn by the repository's scripts, not by an image generator; those scripts were written with AI too, so declaring the images as well is the answer that cannot be wrong. No translations. |

## Paperback, Volume 1 (8.5 x 11 in)

- Subtitle: `The On-the-Job Guide to Medical Imaging Software in Modern C++. Volume 1: The System and the Process`
- Series: `Detector to Diagnosis (Paperback)`, number 1
- Contents: front matter, Parts 0 to IV (Chapters F1 to F7 and 1 to 21)

Description:

```html
<p><b>A PET scanner turns tens of millions of detected photons per second into an image that a physician trusts.</b> The software in between must keep up, lose nothing without saying so, and show an auditor why it is safe to ship. This book teaches you to build it, and stays on your desk once you have the job.</p>
<p>Volume 1 builds the system and the process around it. You grow MiniDAQ, a simulated PET data acquisition system, from its first strong types to a coincidence sorter and a crash-safe list-mode writer, and you learn the standards that decide what must be true of that code before it ships.</p>
<h4>In this volume</h4>
<ul>
<li><b>Foundations:</b> C++ from the ground up, modern C++, Linux and the toolchain, systems programming, concurrency from zero, design patterns and data structures up to lock-free queues.</li>
<li><b>Low-latency C++:</b> C++20/23 for production code, memory and caches, lock-free pipelines, real-time Linux, profiling, architecture for a long-lived system, and safe and secure C++.</li>
<li><b>PET physics and acquisition:</b> the physics a software engineer needs, readout electronics, coincidence sorting, count-rate performance and dead time, list-mode data and sinograms.</li>
<li><b>Medical device standards:</b> the regulatory landscape, IEC 62304, ISO 14971, ISO 13485 and cybersecurity under IEC 81001-5-1 and the FDA, applied to real code.</li>
<li><b>Testing and quality:</b> unit, system and hardware-in-the-loop tests, continuous integration whose results are verification records, code review, debugging and incident analysis.</li>
</ul>
<p>Every chapter has graded exercises with acceptance tests and a milestone, and every listing is compiled and tested in the companion repository. A "Find it fast" guide at the front takes you from a task at work to the pages that help with it.</p>
<p>Volume 2, <i>From Data to Diagnosis</i>, follows the data from the hardware to the image, the hospital and the team.</p>
```

Keywords:

1. `modern C++ for medical devices`
2. `PET scanner data acquisition software`
3. `IEC 62304 medical device software`
4. `low latency C++ lock free real time Linux`
5. `ISO 14971 risk management software`
6. `software testing verification regulated`
7. `list mode coincidence sorting PET detector`

Categories:

1. Computers & Technology > Programming Languages > C++
2. Medical > Radiology, Radiotherapy & Nuclear Medicine
3. Technology & Engineering > Biomedical

## Paperback, Volume 2 (8.5 x 11 in)

- Subtitle: `The On-the-Job Guide to Medical Imaging Software in Modern C++. Volume 2: From Data to Diagnosis`
- Series: `Detector to Diagnosis (Paperback)`, number 2
- Contents: Parts V to XIII and the appendices (Chapters 22 to 51)

Description:

```html
<p><b>The data comes off the detector. It has to become an image a physician can trust, reach the hospital, and stay safe for the years the scanner is in use.</b></p>
<p>Volume 2 of <i>Detector to Diagnosis</i> starts at the hardware: the boards, the network and the embedded Linux that carry the data. You then calibrate the detector, correct the data, reconstruct the image with OSEM and measure its quality, then take MiniDAQ to its first release and through the work that comes after it: the hospital, the team, the clock, the agents and the GPU.</p>
<h4>In this volume</h4>
<ul>
<li><b>Hardware and embedded Linux:</b> talking to hardware from Linux, high-throughput networking, the FPGA interface contract, and an embedded platform with services, watchdogs and updates.</li>
<li><b>Calibration, corrections and reconstruction:</b> energy and timing calibration, normalization, randoms, scatter, attenuation, dead time and decay, OSEM, a C++ projector behind a Python binding, and image quality.</li>
<li><b>Scientific Python and the build:</b> an analysis package you can defend, and CMake and dependency management treated as an interface.</li>
<li><b>MiniDAQ 1.0 and after:</b> the capstone, end to end, and the first 90 days of taking over an acquisition codebase.</li>
<li><b>The hospital and the team:</b> DICOM and PACS, Git in a regulated team, and AI-assisted coding for medical device software.</li>
<li><b>Time, flight and the years after release:</b> clock distribution, time of flight, maintenance and post-market work.</li>
<li><b>The acquisition at scale, built with agents:</b> specifications an agent cannot misread, verifying code you did not write, interfaces, your own agent tooling, and the agent workflow under the quality system.</li>
<li><b>Parallel computing and GPUs:</b> CPU parallelism, CUDA from zero, GPU reconstruction and deep learning for PET.</li>
<li><b>The engineer among people:</b> writing and speaking across disciplines, and working in a small regulated team.</li>
</ul>
<p>Every chapter has graded exercises with acceptance tests, and every listing is compiled and tested in the companion repository. Appendices cover software architecture, a skills map and patterns for working with agents.</p>
<p>Volume 1, <i>The System and the Process</i>, covers C++, PET physics, the standards and testing.</p>
```

Keywords:

1. `PET image reconstruction OSEM`
2. `medical imaging software engineering C++`
3. `detector calibration and corrections PET`
4. `CUDA GPU reconstruction deep learning PET`
5. `DICOM PACS for software engineers`
6. `AI coding agents regulated software QMS`
7. `embedded Linux FPGA hardware interface`

Categories:

1. Medical > Radiology, Radiotherapy & Nuclear Medicine
2. Computers & Technology > Programming Languages > C++
3. Computers > Software Development & Engineering > Quality Assurance & Testing

## Hardcover, Volume 1 (8.25 x 11 in)

- Subtitle: `The On-the-Job Guide to Medical Imaging Software in Modern C++. Volume 1: Foundations and Modern C++`
- Series: `Detector to Diagnosis (Hardcover)`, number 1
- Contents: front matter, Parts 0 and I (Chapters F1 to F7 and 1 to 7)

Description:

```html
<p><b>The software of a PET scanner must keep up with tens of millions of photons per second, lose nothing without saying so, and stay maintainable for the life of the product.</b> It starts with the language.</p>
<p>Volume 1 of the hardcover edition of <i>Detector to Diagnosis</i> is the C++ and Linux foundation of the whole book. It takes you from a first loop to the lock-free pipelines and real-time code that a data acquisition system runs on, one tested step at a time, as you build MiniDAQ, a simulated PET data acquisition system.</p>
<h4>In this volume</h4>
<ul>
<li><b>Foundations:</b> C++ from the ground up, modern C++, Linux and the toolchain, Linux systems programming, concurrency from zero, design patterns, and data structures up to lock-free queues.</li>
<li><b>C++20/23 for production code:</b> strong types, value semantics, error handling and the parts of the standard library that matter in a long-lived system.</li>
<li><b>Memory, caches and data-oriented design</b>, measured, not guessed.</li>
<li><b>Concurrency and lock-free pipelines</b> for a continuous stream of detector data.</li>
<li><b>Real-time Linux:</b> scheduling, isolation and latency.</li>
<li><b>Profiling and performance engineering</b>, and <b>software architecture</b> for a system that will be maintained for a decade.</li>
<li><b>Safe and secure C++</b> for medical device software.</li>
</ul>
<p>Every chapter has graded exercises with acceptance tests and a milestone, and every listing is compiled and tested in the companion repository. A "Find it fast" guide at the front takes you from a task at work to the pages that help with it.</p>
<p>The hardcover edition has three volumes: <i>Foundations and Modern C++</i>, <i>The Detector and the Process</i>, and <i>From Data to Diagnosis</i>.</p>
```

Keywords:

1. `modern C++20 C++23 for production code`
2. `low latency C++ lock free programming`
3. `real time Linux scheduling and latency`
4. `C++ for medical device software`
5. `concurrency and data oriented design C++`
6. `C++ from scratch for engineers and physicists`
7. `PET scanner data acquisition software`

Categories:

1. Computers & Technology > Programming Languages > C++
2. Computers > Operating Systems > Linux
3. Technology & Engineering > Biomedical

## Hardcover, Volume 2 (8.25 x 11 in)

- Subtitle: `The On-the-Job Guide to Medical Imaging Software in Modern C++. Volume 2: The Detector and the Process`
- Series: `Detector to Diagnosis (Hardcover)`, number 2
- Contents: Parts II to V (Chapters 8 to 25)

Description:

```html
<p><b>A data acquisition engineer owns the code between the detector and the image, and answers for it to an auditor.</b> This volume is about both halves of that job: what the scanner measures, and what must be true of the software before it ships.</p>
<p>Volume 2 of the hardcover edition of <i>Detector to Diagnosis</i> builds MiniDAQ's acquisition, from the readout to a coincidence sorter and a crash-safe list-mode writer, inside the standards and the evidence a medical device needs.</p>
<h4>In this volume</h4>
<ul>
<li><b>PET physics and data acquisition:</b> the physics a software engineer needs, readout electronics and the event stream, coincidence sorting algorithms, count-rate performance and dead time, list-mode data and sinograms.</li>
<li><b>Medical device software standards:</b> the regulatory landscape for a PET scanner, IEC 62304, ISO 14971, ISO 13485 and working in a QMS, and cybersecurity under IEC 81001-5-1 and the FDA.</li>
<li><b>Testing, verification and quality engineering:</b> unit and component tests in C++, integration, system and hardware-in-the-loop testing, continuous integration for regulated software, code review, debugging and incident analysis.</li>
<li><b>Hardware, embedded Linux and networking:</b> talking to hardware from Linux, high-throughput networking, the FPGA firmware interface contract, and an embedded Linux platform with services, watchdogs and updates.</li>
</ul>
<p>Every chapter has graded exercises with acceptance tests and a milestone, and every listing is compiled and tested in the companion repository.</p>
<p>The hardcover edition has three volumes: <i>Foundations and Modern C++</i>, <i>The Detector and the Process</i>, and <i>From Data to Diagnosis</i>.</p>
```

Keywords:

1. `IEC 62304 medical device software`
2. `ISO 14971 ISO 13485 for software engineers`
3. `PET physics for software engineers`
4. `coincidence sorting data acquisition`
5. `medical device cybersecurity IEC 81001-5-1`
6. `continuous integration regulated software`
7. `embedded Linux FPGA hardware interface`

Categories:

1. Medical > Radiology, Radiotherapy & Nuclear Medicine
2. Computers > Software Development & Engineering > Quality Assurance & Testing
3. Technology & Engineering > Biomedical

## Hardcover, Volume 3 (8.25 x 11 in)

- Subtitle: `The On-the-Job Guide to Medical Imaging Software in Modern C++. Volume 3: From Data to Diagnosis`
- Series: `Detector to Diagnosis (Hardcover)`, number 3
- Contents: Parts VI to XIII and the appendices (Chapters 26 to 51): paperback Volume 2 without Part V

Description:

```html
<p><b>The coincidences are on disk. Now they have to become an image a physician can trust, reach the hospital, and stay safe for the years the scanner is in use.</b></p>
<p>Volume 3 of the hardcover edition of <i>Detector to Diagnosis</i> follows the data past the acquisition. You calibrate the detector, correct the data, reconstruct the image with OSEM and measure its quality, then take MiniDAQ to its first release and through the work that comes after it: the hospital, the team, the clock, the agents and the GPU.</p>
<h4>In this volume</h4>
<ul>
<li><b>Calibration, corrections and reconstruction:</b> energy and timing calibration, normalization, randoms, scatter, attenuation, dead time and decay, OSEM, a C++ projector behind a Python binding, and image quality.</li>
<li><b>Scientific Python and the build:</b> an analysis package you can defend, and CMake and dependency management treated as an interface.</li>
<li><b>MiniDAQ 1.0 and after:</b> the capstone, end to end, and the first 90 days of taking over an acquisition codebase.</li>
<li><b>The hospital and the team:</b> DICOM and PACS, Git in a regulated team, and AI-assisted coding for medical device software.</li>
<li><b>Time, flight and the years after release:</b> clock distribution, time of flight, maintenance and post-market work.</li>
<li><b>The acquisition at scale, built with agents:</b> specifications an agent cannot misread, verifying code you did not write, interfaces, your own agent tooling, and the agent workflow under the quality system.</li>
<li><b>Parallel computing and GPUs:</b> CPU parallelism, CUDA from zero, GPU reconstruction and deep learning for PET.</li>
<li><b>The engineer among people:</b> writing and speaking across disciplines, and working in a small regulated team.</li>
</ul>
<p>Every chapter has graded exercises with acceptance tests, and every listing is compiled and tested in the companion repository. Appendices cover software architecture, a skills map and patterns for working with agents.</p>
<p>The hardcover edition has three volumes: <i>Foundations and Modern C++</i>, <i>The Detector and the Process</i>, and <i>From Data to Diagnosis</i>.</p>
```

- Keywords and categories: those of paperback Volume 2, with `scientific Python CMake for physicists` as the seventh keyword.

## Solutions Manual (paperback and hardcover)

- Book title: `Detector to Diagnosis: Solutions Manual`
- Subtitle: `The On-the-Job Guide to Medical Imaging Software in Modern C++`
- Series: none (or number 3 of the paperback series and number 4 of the hardcover series)

Description:

```html
<p><b>A worked solution to every exercise in <i>Detector to Diagnosis</i>, and every chapter's Check yourself questions, with model answers for Part 0 and Chapters 1 to 17, 50 and 51.</b></p>
<p>Each solution walks through the reasoning, shows the key code and names the mistakes the acceptance tests are built to catch. The code comes from the companion repository, where every solution is compiled and passes its tests.</p>
<p>Use it the way a senior colleague's review is used: try each exercise against its acceptance tests first, then read the solution and compare your design with the one in the repository.</p>
<p>The manual serves every volume of the book, in paperback, hardcover and eBook.</p>
```

Keywords:

1. `C++ exercises with solutions`
2. `medical imaging software exercises`
3. `PET data acquisition C++ solutions`
4. `IEC 62304 exercises for engineers`
5. `modern C++ workbook answers`
6. `real time C++ practice problems`
7. `regulated software engineering workbook`

Categories:

1. Computers & Technology > Programming Languages > C++
2. Medical > Radiology, Radiotherapy & Nuclear Medicine
3. Computers > Software Development & Engineering > General

## Kindle eBook (the whole book)

- Subtitle: `The On-the-Job Guide to Medical Imaging Software in Modern C++`
- Series: none

Description:

```html
<p><b>A PET scanner turns tens of millions of detected photons per second into an image that a physician trusts.</b> The software in between must keep up, lose nothing without saying so, and show an auditor why it is safe to ship. This book teaches you to build it, and stays on your desk once you have the job.</p>
<p>You grow MiniDAQ, a simulated PET data acquisition system, from its first strong types to a coincidence sorter, a crash-safe list-mode writer and a reconstructed image, and you learn the standards that decide what must be true of that code before it ships. Then you take it to its first release and through the work that comes after it: the hospital, the team, the clock, the agents and the GPU.</p>
<h4>In this book</h4>
<ul>
<li><b>Foundations:</b> C++ from the ground up, modern C++, Linux and the toolchain, systems programming, concurrency from zero, design patterns and data structures up to lock-free queues.</li>
<li><b>Low-latency C++:</b> C++20/23 for production code, memory and caches, lock-free pipelines, real-time Linux, profiling, architecture for a long-lived system, and safe and secure C++.</li>
<li><b>PET physics and acquisition:</b> the physics a software engineer needs, readout electronics, coincidence sorting, count-rate performance and dead time, list-mode data and sinograms.</li>
<li><b>Medical device standards:</b> the regulatory landscape, IEC 62304, ISO 14971, ISO 13485 and cybersecurity under IEC 81001-5-1 and the FDA, applied to real code.</li>
<li><b>Testing and quality:</b> unit, system and hardware-in-the-loop tests, continuous integration whose results are verification records, code review, debugging and incident analysis.</li>
<li><b>Hardware and embedded Linux:</b> talking to hardware from Linux, high-throughput networking, the FPGA interface contract, and an embedded platform with services, watchdogs and updates.</li>
<li><b>Calibration, corrections and reconstruction:</b> energy and timing calibration, normalization, randoms, scatter, attenuation, dead time and decay, OSEM, a C++ projector behind a Python binding, and image quality.</li>
<li><b>Scientific Python and the build:</b> an analysis package you can defend, and CMake and dependency management treated as an interface.</li>
<li><b>MiniDAQ 1.0 and after:</b> the capstone, end to end, and the first 90 days of taking over an acquisition codebase.</li>
<li><b>The hospital and the team:</b> DICOM and PACS, Git in a regulated team, and AI-assisted coding for medical device software.</li>
<li><b>Time, flight and the years after release:</b> clock distribution, time of flight, maintenance and post-market work.</li>
<li><b>The acquisition at scale, built with agents:</b> specifications an agent cannot misread, verifying code you did not write, interfaces, your own agent tooling, and the agent workflow under the quality system.</li>
<li><b>Parallel computing and GPUs:</b> CPU parallelism, CUDA from zero, GPU reconstruction and deep learning for PET.</li>
<li><b>The engineer among people:</b> writing and speaking across disciplines, and working in a small regulated team.</li>
</ul>
<p>This eBook is the whole book in one file: all fourteen Parts, from C++ foundations to the GPU and the team, with every chapter, exercise and index entry a link. Every chapter has graded exercises with acceptance tests, and every listing is compiled and tested in the companion repository.</p>
```

- Keywords: paperback Volume 1's first five, then `PET image reconstruction OSEM` and `AI coding agents regulated software QMS`.
- Categories: those of paperback Volume 1.

## Which file goes where (KDP's "Content" page)

| Book | Manuscript (interior) | Book cover (upload a cover you already have) | Trim | Bleed |
|---|---|---|---|---|
| Paperback Volume 1 | `detector-to-diagnosis-vol1-v3.0.0-interior.pdf` | `detector-to-diagnosis-vol1-v3.0.0-cover.pdf` | 8.5 x 11 in | No bleed |
| Paperback Volume 2 | `detector-to-diagnosis-vol2-v3.0.0-interior.pdf` | `detector-to-diagnosis-vol2-v3.0.0-cover.pdf` | 8.5 x 11 in | No bleed |
| Paperback Solutions | `detector-to-diagnosis-solutions-v3.0.0-interior.pdf` | `detector-to-diagnosis-solutions-v3.0.0-cover.pdf` | 8.5 x 11 in | No bleed |
| Hardcover Volume 1 | `detector-to-diagnosis-hardcover-vol1-v3.0.0-interior.pdf` | `detector-to-diagnosis-hardcover-vol1-v3.0.0-cover.pdf` | 8.25 x 11 in | No bleed |
| Hardcover Volume 2 | `detector-to-diagnosis-hardcover-vol2-v3.0.0-interior.pdf` | `detector-to-diagnosis-hardcover-vol2-v3.0.0-cover.pdf` | 8.25 x 11 in | No bleed |
| Hardcover Volume 3 | `detector-to-diagnosis-hardcover-vol3-v3.0.0-interior.pdf` | `detector-to-diagnosis-hardcover-vol3-v3.0.0-cover.pdf` | 8.25 x 11 in | No bleed |
| Hardcover Solutions | `detector-to-diagnosis-solutions-hardcover-v3.0.0-interior.pdf` | `detector-to-diagnosis-solutions-hardcover-v3.0.0-cover.pdf` | 8.25 x 11 in | No bleed |
| Kindle eBook | `detector-to-diagnosis-v3.0.0.epub` | `detector-to-diagnosis-v3.0.0-cover.jpg` | | |

Print options for every printed book: black and white interior, white paper (the spines are sized
for white paper; cream needs a rebuild with `BOOK_PAPER=cream`, and an 8.5 x 11 in paperback on cream
holds at most 550 pages). Hardcover cover finish: matte or
glossy, either fits. Leave "Barcode" to KDP: the back cover keeps its area empty.
