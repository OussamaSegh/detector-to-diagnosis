# Part I: Modern, low-latency C++ for data acquisition {.part}

Part I asks for more work than any other part of the book: seven chapters, with the longest
exercises. Fast, low-latency C++ for a continuous stream of detector data is the core of a DAQ
engineer's work. A brain PET scanner can produce tens of millions of singles per second. Your code
must keep up without dropping events or letting latency grow without bound. It must also stay
maintainable and auditable for the life of the product.

Part I is written for an engineer who already uses C++, Linux and threads every day. If one of
its chapters starts above where you are, Part 0 has the chapter that leads to it:

| Part I chapter | Start with |
|---|---|
| Chapter 1 | Chapters F1 and F2 |
| Chapter 2 | Chapter F7 |
| Chapter 3 | Chapter F5 |
| Chapter 4 | Chapters F3 and F4 |
| Chapter 6 | Chapter F6 |

The chapters build on each other and on MiniDAQ, the running project:

- **Chapter 1** sets the language baseline: ownership, strong types, error handling,
  concepts, compile-time work and undefined behavior.
- **Chapter 2** is about memory: caches, data layout, allocation and bit-packed event
  words.
- **Chapter 3** turns MiniDAQ into a multi-threaded pipeline connected by lock-free
  queues.
- **Chapter 4** makes it deterministic on Linux: CPU isolation, memory locking and tail
  latency.
- **Chapter 5** is performance engineering: benchmarks you can trust, profilers, SIMD and
  regression gates.
- **Chapter 6** is architecture: layers, the acquisition state machine, the control API
  and decision records.
- **Chapter 7** is safe and secure C++: coding standards, static analysis, fuzzing,
  hardening and the SBOM.
