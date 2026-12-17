# Standalone build of the engine-independent spatial core and its tests (no Unreal needed).
#   cmake -S Tests/Core -B build/core && cmake --build build/core -j && ./build/core/yr_core_tests
cmake_minimum_required(VERSION 3.16)
project(YRCoreTests CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()
set(CORE ${CMAKE_CURRENT_SOURCE_DIR}/../../Source/YRSpatial)
file(GLOB CORE_SRC ${CORE}/Private/Core/*.cpp)
add_executable(yr_core_tests ${CORE_SRC} ${CMAKE_CURRENT_SOURCE_DIR}/Main.cpp)
target_include_directories(yr_core_tests PRIVATE ${CORE}/Public)
if(MSVC)
  target_compile_options(yr_core_tests PRIVATE /W4 /WX /EHs-c-)
else()
  # mimic Unreal's strictness: warnings are errors, shadowing included; no exceptions or RTTI
  target_compile_options(yr_core_tests PRIVATE -Wall -Wextra -Wshadow -Werror -fno-exceptions -fno-rtti)
endif()
