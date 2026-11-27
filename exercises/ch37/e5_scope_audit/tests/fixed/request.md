# Request given to the assistant (recorded, Exercise 37.5)

> `Properties.SorterOrderWithinTolerance` fails about once in fifty runs on the CI's sanitizer
> build. The race is in the test's fixture: the producer thread may still be writing when the
> test reads its output. Fix the race. Change nothing else.

Scope: minidaq/tests/unit/test_properties.cpp
