# Chapter 42: mutants of the node merge's loss check

`mutation-loss-check.txt` is the report of `tools/mutation_test.py` over the lines of
`NodeMerge::check` (`minidaq/src/processing/node_merge.cpp`, lines 105 to 140, the snippet
`check`), made on 2026-11-29 in the Ubuntu 26.04 build (GCC 15, preset debug), with:

```text
tools/mutation_test.py minidaq/src/processing/node_merge.cpp --build build/debug \
    --target minidaq_unit_tests --lines 105-140 \
    --test 'build/debug/minidaq/tests/minidaq_unit_tests --gtest_filter=NodeMerge.*:MergedNodesDetector.*:AcquisitionService.ALostNode*:AcquisitionService.ReportsNoNodes*'
```

Result: 19 mutants; 5 killed by a failing test, 13 killed by a timeout of 120 s (the tests wait
for a loss or an end that the mutant never gives), 1 survived; score 94.7%.

**The survivor and its disposition.** Line 107, `loss_timeout_.count() <= 0` to `< 0`: with a
timeout of 0 the mutant goes on into the check, where every node is quiet (`now - last >= 0`), so
no node delivers, every node is set silent and none is ever lost. It differs from the original
only in the state it reports (`silent` instead of `delivering`) for a configuration whose loss
detection is off, which no test asks for. Judged equivalent for the loss rule; no test added.

**Not measured here.** No fault injection with `tc netem`: the machine's kernel has no `sch_netem`
module (network namespaces and veth pairs work). See Chapter 42.
