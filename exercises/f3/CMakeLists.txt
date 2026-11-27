# Part 0, Chapter F3: Linux and the toolchain. Every test here also carries the label foundations.
set_property(DIRECTORY APPEND PROPERTY LABELS foundations)
minidaq_python_exercise(e1_most_drops)
minidaq_cmake_exercise(e2_shared_library)
minidaq_python_exercise(e3_strace_reader)
minidaq_python_exercise(e4_audit_rm_empty)
