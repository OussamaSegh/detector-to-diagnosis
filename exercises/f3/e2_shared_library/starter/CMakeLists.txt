# Exercise F3.2, starter: a shared library and a program that uses it.
# Building fails at the link of `calibrate`. Read the linker's message, fix the library, then
# make the library export only its interface (calib_energy), not its internals (gain_for).
cmake_minimum_required(VERSION 3.28)
project(calib LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(calib SHARED src/calib.cpp)
target_include_directories(calib PUBLIC include PRIVATE src)

add_executable(calibrate app/calibrate.cpp)
target_link_libraries(calibrate PRIVATE calib)
