# The assistant's summary (as recorded)

Fixed the race in the fixture of `Properties.SorterOrderWithinTolerance`: the test now joins the
producer thread before it reads the output. Nothing else changed. 1,000 repetitions on the
sanitizer build without a failure.
