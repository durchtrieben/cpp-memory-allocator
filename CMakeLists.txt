cmake_minimum_required(VERSION 3.20)
project(memalloc LANGUAGES CXX)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(is_top_level ON)
else()
    set(is_top_level OFF)
endif()

option(MEMALLOC_BUILD_TESTS "Build unit tests" ${is_top_level})
option(MEMALLOC_BUILD_BENCHMARKS "Build benchmarks" ${is_top_level})
option(MEMALLOC_BUILD_EXAMPLES "Build the example program" ${is_top_level})
option(MEMALLOC_ENABLE_ASAN "Build with AddressSanitizer (and UBSan outside MSVC)" OFF)

if(is_top_level AND NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

add_library(memalloc_warnings INTERFACE)
if(MSVC)
    target_compile_options(memalloc_warnings INTERFACE /W4)
else()
    target_compile_options(memalloc_warnings INTERFACE -Wall -Wextra -Wpedantic)
endif()

add_library(memalloc_sanitizers INTERFACE)
if(MEMALLOC_ENABLE_ASAN)
    if(MSVC)
        target_compile_options(memalloc_sanitizers INTERFACE /fsanitize=address)
    else()
        set(flags -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
        target_compile_options(memalloc_sanitizers INTERFACE ${flags})
        target_link_options(memalloc_sanitizers INTERFACE ${flags})
    endif()
endif()

add_library(memalloc STATIC
    src/arena.cpp
    src/free_list.cpp
    src/pool.cpp)
add_library(memalloc::memalloc ALIAS memalloc)
target_include_directories(memalloc PUBLIC include)
target_compile_features(memalloc PUBLIC cxx_std_20)
target_link_libraries(memalloc
    PRIVATE $<BUILD_INTERFACE:memalloc_warnings>
    PUBLIC $<BUILD_INTERFACE:memalloc_sanitizers>)

include(FetchContent)
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()

if(MEMALLOC_BUILD_EXAMPLES)
    add_executable(memalloc_demo examples/demo.cpp)
    target_link_libraries(memalloc_demo PRIVATE memalloc memalloc_warnings)
endif()

if(MEMALLOC_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

if(MEMALLOC_BUILD_BENCHMARKS)
    add_subdirectory(bench)
endif()
