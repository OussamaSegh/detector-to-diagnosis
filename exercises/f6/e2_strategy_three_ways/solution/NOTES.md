# Notes on the solution

**Three forms of one idea.** Inheritance chooses at run time through a virtual call; a template
chooses at compile time and lets the compiler inline the window into the loop; `std::function`
chooses at run time without a class hierarchy, through a call the compiler cannot see through.

**What was measured.** On the book's machine (a 4-core Xeon at 2.3 GHz, GCC 13, `-O2`),
medians of 5 repetitions over a million singles: template 0.66 ms, virtual 0.82 ms,
`std::function` 1.66 ms. The virtual form is close to the template because GCC can see the one
implementation behind the pointer and partly devirtualizes the call. `std::function` costs
about 2.5 times the template: an indirect call per single that nothing can inline.

**What the numbers mean.** At 70 M singles per second, 1 ns per single is 7 % of a core. The
choice matters in the per-event loop and nowhere else. A configuration object, a command
handler or a plug-in boundary pays the indirect call a few times per run and should use
whichever form is clearest.

**MiniDAQ's choice.** The coincidence sorter takes its window mode (`fixed`, `per_single`) and
its multiples policy (four, named after GATE's) as enums in `SorterConfig`
(`minidaq/include/minidaq/processing/coincidence_sorter.hpp`) and switches on them. The set is
closed and comes from the configuration, so a `switch` that the compiler checks for missing
cases (`-Wswitch`) is the simplest strategy of all. Strategy objects pay off when the set is open.
