# The reconstruction's projector in C++ (Chapter 29, ADR 0024): part of the tool tools/recon
# (TL-31), not of the shipped programs. The library is plain C++20; the Python module wraps it.
add_library(recon_projector src/joseph.cpp)
add_library(recon::projector ALIAS recon_projector)
# [snippet:usage]
# The headers are found in the source tree while building, and under the install prefix's
# include/ once installed: the two paths differ, so each is given for its own context.
target_include_directories(recon_projector PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
target_compile_features(recon_projector PUBLIC cxx_std_23)
find_package(Threads REQUIRED)
# The warnings are how MiniDAQ builds its code, not something a user of the library inherits:
# BUILD_INTERFACE keeps them out of the exported target (a static library's private links are
# exported as link-only dependencies, and minidaq::warnings is not installed).
target_link_libraries(recon_projector PUBLIC Threads::Threads
                                      PRIVATE $<BUILD_INTERFACE:minidaq::warnings>)
set_target_properties(recon_projector PROPERTIES EXPORT_NAME projector)
# [/snippet:usage]
# [snippet:openmp]
# Chapter 46 (CR-0040): the projector's threads as an OpenMP team instead of std::jthreads. Off by
# default: the default build and CI need no OpenMP. The chunks stay the same, so the results do.
option(MINIDAQ_BUILD_OPENMP "Run the reconstruction's projector threads with OpenMP (Chapter 46)" OFF)
if(MINIDAQ_BUILD_OPENMP)
  find_package(OpenMP REQUIRED COMPONENTS CXX)
  target_link_libraries(recon_projector PUBLIC OpenMP::OpenMP_CXX)
  target_compile_definitions(recon_projector PRIVATE RECON_OPENMP=1)
  set(RECON_NEEDS_OPENMP ON)
else()
  set(RECON_NEEDS_OPENMP OFF)
endif()
# [/snippet:openmp]
# [snippet:gpu]
# Chapters 47 and 48 (CR-0040): the GPU projector, the kernels of include/recon/kernels.hpp behind
# JosephProjector's interface. Its CPU path is always built and tested; its CUDA path only with
# MINIDAQ_BUILD_CUDA=ON, off by default, which needs the CUDA toolkit (not a GPU: CI compiles it
# without one, workflow cuda.yml). The kernels' tests that need a device carry the label gpu.
add_library(recon_gpu src/gpu_projector.cpp)
add_library(recon::gpu ALIAS recon_gpu)
target_include_directories(recon_gpu PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
target_compile_features(recon_gpu PUBLIC cxx_std_23)
target_link_libraries(recon_gpu PUBLIC Threads::Threads PRIVATE $<BUILD_INTERFACE:minidaq::warnings>)
set_target_properties(recon_gpu PROPERTIES POSITION_INDEPENDENT_CODE ON)
option(MINIDAQ_BUILD_CUDA "Build the GPU projector's CUDA path (Chapter 48; needs the CUDA toolkit)" OFF)
set(MINIDAQ_CUDA_ARCHITECTURES "75;80;86;89;90" CACHE STRING
    "The GPU architectures the CUDA path is compiled for (CMAKE_CUDA_ARCHITECTURES)")
if(MINIDAQ_BUILD_CUDA)
  if(MINIDAQ_SANITIZERS OR MINIDAQ_HARDENING OR MINIDAQ_REPRODUCIBLE OR MINIDAQ_BUILD_FUZZERS)
    # Their flags are directory options, which nvcc would be given and does not take.
    message(FATAL_ERROR "MINIDAQ_BUILD_CUDA: use a debug or release preset, without sanitizers, "
                        "hardening, reproducible paths or fuzzing")
  endif()
  include(CheckLanguage)
  check_language(CUDA)
  if(NOT CMAKE_CUDA_COMPILER)
    message(FATAL_ERROR "MINIDAQ_BUILD_CUDA is ON, but CMake found no CUDA compiler (nvcc). "
                        "Install the CUDA toolkit, or configure with -DMINIDAQ_BUILD_CUDA=OFF.")
  endif()
  set(CMAKE_CUDA_ARCHITECTURES ${MINIDAQ_CUDA_ARCHITECTURES})
  enable_language(CUDA)
  find_package(CUDAToolkit REQUIRED)
  # The kernels are compiled by nvcc in an object library of their own, so that the C++ warning
  # flags of minidaq::warnings, which nvcc does not take, stay on the C++ files.
  add_library(recon_cuda_kernels OBJECT cuda/gpu_projector.cu)
  target_include_directories(recon_cuda_kernels PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
  set_target_properties(recon_cuda_kernels PROPERTIES CUDA_STANDARD 20 CUDA_STANDARD_REQUIRED ON
                                                      POSITION_INDEPENDENT_CODE ON)
  target_compile_options(recon_cuda_kernels PRIVATE
    $<$<COMPILE_LANGUAGE:CUDA>:--Werror=all-warnings -Xcompiler=-Wall,-Wextra>)
  target_link_libraries(recon_cuda_kernels PRIVATE CUDA::cudart)
  target_sources(recon_gpu PRIVATE $<TARGET_OBJECTS:recon_cuda_kernels>)
  target_compile_definitions(recon_gpu PRIVATE RECON_CUDA=1)
  target_link_libraries(recon_gpu PUBLIC CUDA::cudart)
endif()
# [/snippet:gpu]
# The module is a shared object loaded by Python, so the library must be position independent.
set_target_properties(recon_projector PROPERTIES POSITION_INDEPENDENT_CODE ON)

if(MINIDAQ_BUILD_RECON_PYTHON)
  pybind11_add_module(recon_cpp python/recon_cpp.cpp)
  target_link_libraries(recon_cpp PRIVATE recon::projector minidaq::warnings)
  # Chapter 32: scikit-build-core (recon/python/pyproject.toml) sets SKBUILD and installs this
  # component at the root of the wheel's site-packages.
  if(SKBUILD)
    install(TARGETS recon_cpp LIBRARY DESTINATION . COMPONENT recon_python)
  endif()
  # Chapter 48: the GPU projector as the module recon_cuda, with recon_cpp's interface and a
  # device chosen at run time ("cpu" always, "cuda" in a build with CUDA and a device).
  pybind11_add_module(recon_cuda python/recon_cuda.cpp)
  target_link_libraries(recon_cuda PRIVATE recon::gpu minidaq::warnings)
endif()

# Chapter 32: the projector library is installed as a CMake package, `find_package(recon)`
# giving recon::projector, so that another project (a 3D reconstruction, a test bench) can use
# it without copying the source. tests/consumer is such a project, built by the test
# cmake.consumer against an installed copy.
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
# [snippet:install]
install(TARGETS recon_projector EXPORT reconTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT recon_dev)
install(DIRECTORY include/recon DESTINATION ${CMAKE_INSTALL_INCLUDEDIR} COMPONENT recon_dev)
install(EXPORT reconTargets NAMESPACE recon:: DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/recon
        COMPONENT recon_dev)
configure_package_config_file(cmake/reconConfig.cmake.in
  ${CMAKE_CURRENT_BINARY_DIR}/reconConfig.cmake
  INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/recon)
write_basic_package_version_file(${CMAKE_CURRENT_BINARY_DIR}/reconConfigVersion.cmake
  VERSION ${PROJECT_VERSION} COMPATIBILITY SameMinorVersion)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/reconConfig.cmake
              ${CMAKE_CURRENT_BINARY_DIR}/reconConfigVersion.cmake
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/recon COMPONENT recon_dev)
# [/snippet:install]

# The coverage report measures MiniDAQ's code under minidaq/ only (tools/coverage.py), not this
# tool. Its counters cost the projector's inner loop, shared by four threads, a factor of more
# than thirty: tools.recon_cpp outran its timeout once the time-of-flight tests came (CR-0032).
if(CMAKE_CXX_FLAGS MATCHES "-fprofile-instr-generate")
  foreach(t recon_projector recon_cpp recon_gpu recon_cuda)
    if(TARGET ${t})
      target_compile_options(${t} PRIVATE
        -fno-profile-instr-generate -fno-coverage-mapping -fno-coverage-mcdc)
    endif()
  endforeach()
endif()

# Code for the module, a shared object, is built without the hardened preset's -fPIE and -pie.
minidaq_as_shared_object(recon_projector)
minidaq_as_shared_object(recon_gpu)
foreach(t recon_cpp recon_cuda)
  if(TARGET ${t})
    minidaq_as_shared_object(${t})
  endif()
endforeach()

if(MINIDAQ_BUILD_TESTS)
  # Not with sanitizers or fuzzing, whose flags are directory options the consumer would not
  # have. The flags of the build (coverage's, for one) are passed on.
  find_package(Python3 COMPONENTS Interpreter)
  if(NOT MINIDAQ_SANITIZERS AND NOT MINIDAQ_BUILD_FUZZERS AND Python3_Interpreter_FOUND)
    add_test(NAME cmake.consumer
             COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_consumer.py
                     ${CMAKE_COMMAND} ${PROJECT_BINARY_DIR} ${PROJECT_SOURCE_DIR}
                     ${CMAKE_CURRENT_BINARY_DIR}/consumer_test ${CMAKE_GENERATOR}
                     ${CMAKE_CXX_COMPILER} "${CMAKE_CXX_FLAGS}" "${CMAKE_EXE_LINKER_FLAGS}")
    set_tests_properties(cmake.consumer PROPERTIES LABELS "unit" TIMEOUT 300)
  endif()
  add_executable(recon_tests tests/test_joseph.cpp tests/test_gpu_projector.cpp)
  target_link_libraries(recon_tests PRIVATE recon::projector recon::gpu GTest::gtest_main
                                            minidaq::warnings)
  gtest_discover_tests(recon_tests PROPERTIES LABELS "unit")
  if(MINIDAQ_BUILD_CUDA)
    # The same checks on the device; each test reports itself skipped when there is none.
    add_executable(recon_gpu_tests tests/test_gpu_device.cpp)
    target_link_libraries(recon_gpu_tests PRIVATE recon::projector recon::gpu GTest::gtest_main
                                                  minidaq::warnings)
    gtest_discover_tests(recon_gpu_tests PROPERTIES LABELS "gpu" DISCOVERY_TIMEOUT 60)
  endif()
  if(MINIDAQ_BUILD_RECON_PYTHON)
    # The Python tests of tools/recon, run against both projectors: numpy and recon_cpp.
    add_test(NAME tools.recon_cpp
             COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/test_recon_cpp.py)
    set_tests_properties(tools.recon_cpp PROPERTIES LABELS "unit" TIMEOUT 300
      ENVIRONMENT "MINIDAQ_RECON_CPP=$<TARGET_FILE_DIR:recon_cpp>")
    # Chapter 48: the tests of tools/recon on recon_cuda's CPU path, and its own.
    add_test(NAME recon.cuda_module
             COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_recon_cuda.py)
    set_tests_properties(recon.cuda_module PROPERTIES LABELS "unit" TIMEOUT 600
      ENVIRONMENT "MINIDAQ_RECON_CUDA=$<TARGET_FILE_DIR:recon_cuda>;MINIDAQ_RECON_CPP=$<TARGET_FILE_DIR:recon_cpp>")
    # Chapter 32: the same module as a pip wheel, built by scikit-build-core from this project.
    add_test(NAME recon.wheel
             COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_wheel.py
                     ${PROJECT_SOURCE_DIR} ${CMAKE_CURRENT_BINARY_DIR}/wheel_test
                     ${FETCHCONTENT_BASE_DIR})
    set_tests_properties(recon.wheel PROPERTIES LABELS "unit" TIMEOUT 900 SKIP_RETURN_CODE 77)
  endif()
endif()
