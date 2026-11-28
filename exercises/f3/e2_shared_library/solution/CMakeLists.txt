# Exercise F3.2, solution: a shared library that exports only its interface.
cmake_minimum_required(VERSION 3.28)
project(calib LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# [snippet:lib]
add_library(calib SHARED src/calib.cpp src/gain.cpp)  # gain.cpp defines gain_for()
target_include_directories(calib PUBLIC include PRIVATE src)
# Hidden by default: only the names marked CALIB_API leave the library.
set_target_properties(calib PROPERTIES
  CXX_VISIBILITY_PRESET hidden
  VISIBILITY_INLINES_HIDDEN ON)
# [/snippet:lib]

add_executable(calibrate app/calibrate.cpp)
target_link_libraries(calibrate PRIVATE calib)
