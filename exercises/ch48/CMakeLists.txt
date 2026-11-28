# Chapter 48: GPU reconstruction. The kernels of the exercises run on Chapter 47's emulator
# (../ch47/simt) over the geometry of common/joseph.hpp; Exercise 48.3 is Python.
find_package(Threads REQUIRED)
function(ch48_simt name)
  foreach(t ch48_${name}_solution ch48_${name}_starter)
    if(TARGET ${t})
      target_include_directories(${t} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../ch47/simt
                                              ${CMAKE_CURRENT_SOURCE_DIR}/common
                                              ${CMAKE_CURRENT_SOURCE_DIR}/${name}/tests)
      target_link_libraries(${t} PRIVATE Threads::Threads)
    endif()
  endforeach()
endfunction()

minidaq_exercise(e1_forward_gpu)
ch48_simt(e1_forward_gpu)
minidaq_exercise(e2_voxel_back)
ch48_simt(e2_voxel_back)
minidaq_python_exercise(e3_osem_on_device)
minidaq_exercise(e4_audit_listmode)
ch48_simt(e4_audit_listmode)
