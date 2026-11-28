# Chapter 47: CUDA from zero. The exercises' kernels run on simt/simt.hpp, the GPU's programming
# model on the CPU, so that they build and are tested without CUDA or a GPU. cuda/ holds the
# same kernels in CUDA, for a reader with a GPU; workflow cuda.yml compiles them.
find_package(Threads REQUIRED)
function(ch47_simt name)
  foreach(t ch47_${name}_solution ch47_${name}_starter)
    if(TARGET ${t})
      target_include_directories(${t} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/simt)
      target_link_libraries(${t} PRIVATE Threads::Threads)
    endif()
  endforeach()
endfunction()

minidaq_exercise(e1_histogram)
ch47_simt(e1_histogram)
minidaq_exercise(e2_tiled_convolution)
ch47_simt(e2_tiled_convolution)
minidaq_python_exercise(e3_overlap)
minidaq_exercise(e4_audit_reduction)
ch47_simt(e4_audit_reduction)
