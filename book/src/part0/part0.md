```{=latex}
\mainmatter
```

# Part 0: Foundations {.part}

Part 0 is the on-ramp for a reader who can write a loop and a function in some language and wants
the rest from first principles: the language, the Linux system under it, threads, the classic
designs and a DAQ's data structures. Part I starts where it ends. Its chapters carry letters, F1
to F7, so that Chapters 1 to 51 keep their numbers.

- **Chapter F1** is C++ from the ground up: how a program is compiled and linked, values,
  references and pointers, classes and RAII, templates, the standard library, and errors.
- **Chapter F2** walks the standards from C++11 to C++23, one feature at a time, on a running
  example, and says which compiler has which feature.
- **Chapter F3** is Linux for the C++ engineer: the shell, the system, the toolchain, and how to
  look at a running program.
- **Chapter F4** is Linux systems programming: processes, file descriptors, signals, event loops,
  shared memory and a first socket, each wrapped in RAII.
- **Chapter F5** is concurrency from zero: threads, data races, mutexes, condition variables,
  deadlock, tasks and thread pools, up to the first atomic.
- **Chapter F6** is design patterns in modern C++, at the level of the code: each pattern in its
  classic and its modern form, with what it costs.
- **Chapter F7** is data structures and algorithms for a DAQ, from the standard containers to a
  lock-free stack, and how to test them.

Instead of a MiniDAQ milestone, each chapter ends with **Reading MiniDAQ**: a guided reading of
the project's code with a reviewer's questions. Part 0 changes nothing in MiniDAQ.

Each chapter has four exercises. The last, marked (A), is an audit of a change a coding assistant
proposed: you write down what is wrong and why, then fix it until its acceptance tests pass. Saying
precisely what is wrong with code you did not write is the skill the rest of the book assumes most.

**If you already know a chapter's topic**, answer its *Check yourself* questions in the solutions
manual first. If you can answer them without looking, skip the chapter; Part I depends on Part 0's
content, not on the order you read it in. `ctest --preset debug -L foundations` runs all of Part
0's exercise tests at once.
