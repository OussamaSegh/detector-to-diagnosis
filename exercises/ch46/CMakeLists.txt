# Chapter 46: parallel computing on the CPU. OpenMP is optional (CR-0040): with
# -DMINIDAQ_BUILD_OPENMP=ON the exercises are built with it, and without it the same code runs on
# one thread, its pragmas ignored, and its tests still pass.
function(ch46_openmp name)
  foreach(t ch46_${name}_solution ch46_${name}_starter ch46_${name}_solution_bench
            ch46_${name}_starter_bench)
    if(NOT TARGET ${t})
      continue()
    endif()
    target_include_directories(${t} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/${name}/tests)
    if(MINIDAQ_BUILD_OPENMP)
      find_package(OpenMP REQUIRED COMPONENTS CXX)
      target_link_libraries(${t} PRIVATE OpenMP::OpenMP_CXX)
    else()
      target_compile_options(${t} PRIVATE -Wno-unknown-pragmas
                             $<$<CXX_COMPILER_ID:Clang>:-Wno-source-uses-openmp>)
    endif()
  endforeach()
endfunction()

minidaq_exercise(e1_openmp_projector)
ch46_openmp(e1_openmp_projector)
minidaq_exercise(e2_reproducible_sum)
minidaq_python_exercise(e3_roofline)
minidaq_exercise(e4_audit_race)
ch46_openmp(e4_audit_race)
