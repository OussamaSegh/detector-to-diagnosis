cmake_minimum_required(VERSION 3.28)

file(READ "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" MINIDAQ_VERSION_FILE)
string(STRIP "${MINIDAQ_VERSION_FILE}" MINIDAQ_VERSION_FULL)
# VERSION may carry a pre-release suffix (0.2.0-dev); CMake wants only X.Y.Z.
string(REGEX MATCH "^[0-9]+\\.[0-9]+\\.[0-9]+" MINIDAQ_VERSION "${MINIDAQ_VERSION_FULL}")

project(minidaq
  VERSION ${MINIDAQ_VERSION}
  DESCRIPTION "MiniDAQ: a simulated PET data acquisition chain (companion code for Detector to Diagnosis)"
  LANGUAGES CXX)

if(PROJECT_IS_TOP_LEVEL)
  # The baseline (ADR 0035), forced so that a build directory configured before keeps no 20; in
  # the cache, so that the release bundle records it.
  set(CMAKE_CXX_STANDARD 23 CACHE STRING "C++ standard (23, ADR 0035)" FORCE)
  set(CMAKE_CXX_STANDARD_REQUIRED ON)
  set(CMAKE_CXX_EXTENSIONS OFF)
  set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
# MiniDAQ uses no C++20 modules. Newer CMake versions scan for them with Clang
# and put @file.modmap arguments into compile_commands.json, which clang-tidy
# cannot read (seen with the CMake on GitHub's ubuntu-24.04 runner).
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
endif()

option(MINIDAQ_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" ON)
option(MINIDAQ_BUILD_TESTS "Build unit and component tests" ON)
option(MINIDAQ_BUILD_BENCHMARKS "Build Google Benchmark micro-benchmarks" ON)
option(MINIDAQ_BUILD_EXERCISES "Build exercise solutions (and their tests)" ON)
option(MINIDAQ_BUILD_STARTERS "Build exercise starters (their tests fail until you solve them)" OFF)
option(MINIDAQ_USE_SYSTEM_DEPS "Use system packages for GoogleTest/Benchmark/json instead of pinned FetchContent" OFF)
set(MINIDAQ_SANITIZERS "" CACHE STRING "Semicolon list of sanitizers: address;undefined | thread")
option(MINIDAQ_BUILD_FUZZERS "Build libFuzzer targets (Clang only; instruments all code for coverage)" OFF)
option(MINIDAQ_HARDENING "Compiler and linker hardening for shipped builds (ADR 0008)" OFF)
option(MINIDAQ_WITH_SIMULATOR "Link the simulator (synthetic source, simulated boards) into the server; OFF for the product (CR-0029)" ON)
# Chapter 29: the reconstruction's C++ projector as a Python module (pybind11, ADR 0024). Not
# with sanitizers or fuzzing: the module would be loaded into an uninstrumented Python.
if(MINIDAQ_SANITIZERS OR MINIDAQ_BUILD_FUZZERS)
  set(_recon_python_default OFF)
else()
  set(_recon_python_default ON)
endif()
option(MINIDAQ_BUILD_RECON_PYTHON "Build the recon_cpp Python module (needs the Python headers)" ${_recon_python_default})
option(MINIDAQ_REPRODUCIBLE "Path-independent debug information and __FILE__ for shipped builds (Chapter 20)" OFF)

# The instruction set is the platform's (platform/platform.json: amd64, the x86-64 baseline), not
# the compiler's default. Ubuntu 26.04's amd64v3 packages, which GitHub's runner image installs,
# make GCC default to x86-64-v3: its FMA then contracts a * b + c and changes the last bit of
# results that the exercises compare exactly, and the programs would need an AVX2 processor that
# the platform does not promise (CR-0043, MDQ-PR-115). Set it empty to keep the compiler's default.
set(MINIDAQ_X86_64_ARCH "x86-64" CACHE STRING "-march of x86-64 builds (the platform's baseline)")
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64)$" AND MINIDAQ_X86_64_ARCH)
  add_compile_options("$<$<COMPILE_LANGUAGE:C,CXX>:-march=${MINIDAQ_X86_64_ARCH};-mtune=generic>")
endif()

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(Warnings)
include(Sanitizers)
include(Hardening)
include(Reproducible)
include(Dependencies)

if(MINIDAQ_BUILD_TESTS)
  enable_testing()
  include(GoogleTest)
endif()

add_subdirectory(minidaq)
add_subdirectory(recon)
add_subdirectory(analysis)

if(MINIDAQ_BUILD_BENCHMARKS)
  add_subdirectory(benchmarks)
endif()

if(MINIDAQ_BUILD_FUZZERS)
  add_subdirectory(fuzz)
endif()

if(MINIDAQ_BUILD_EXERCISES OR MINIDAQ_BUILD_STARTERS)
  add_subdirectory(exercises)
endif()
