# Exercise F6.2 (M): One strategy, three ways, measured

**Goal.** The pair stage counts neighboring singles that the coincidence window accepts. The
window is a strategy: the counting loop does not care how it decides. The starter has the
inheritance form (`WindowPolicy`). Write the same strategy as a template parameter and as a
`std::function`, then measure the three.

**Time.** 60 minutes.

**Acceptance tests** (`tests/test_pairing.cpp`): each form counts 3 pairs within 4 ns in a small
list, the template form accepts any callable, and the three agree on 10,000 singles.

**Benchmark.** Configure with benchmarks on and run `f6_e2_strategy_three_ways_solution_bench`
(or `_starter_bench`) from a release build. Compare the time per million singles of the three
forms, and explain the order you see.

**Hint.** The template form needs a `requires` clause that says what a window is: something
callable with a time difference that returns something convertible to `bool`.
