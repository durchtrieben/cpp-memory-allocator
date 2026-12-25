set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
FetchContent_Declare(googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.18.0.tar.gz)
FetchContent_MakeAvailable(googletest)

# MSVC refuses to link ASan and non-ASan objects that both use std containers.
if(MSVC AND MEMALLOC_ENABLE_ASAN)
    target_compile_options(gtest PRIVATE /fsanitize=address)
endif()

add_executable(memalloc_tests
    arena_test.cpp
    free_list_test.cpp
    pool_test.cpp
    stl_allocator_test.cpp)
if(MEMALLOC_ENABLE_ASAN)
    target_sources(memalloc_tests PRIVATE asan_test.cpp)
endif()
target_link_libraries(memalloc_tests PRIVATE memalloc memalloc_warnings GTest::gtest_main)

include(GoogleTest)
gtest_discover_tests(memalloc_tests PROPERTIES TIMEOUT 30)
