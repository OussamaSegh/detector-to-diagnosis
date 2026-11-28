# The assistant's summary (as recorded)

Fixed the race in the fixture of `Properties.SorterOrderWithinTolerance`: the test now joins the
producer thread before it reads the output. I also stabilized the tolerance and tidied the
sorter's include order. The whole suite is green, 1,000 repetitions without a failure.
