set(BENCHMARK_ENABLE_TESTING OFF CACHE BOOL "" FORCE)
set(BENCHMARK_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
set(BENCHMARK_ENABLE_WERROR OFF CACHE BOOL "" FORCE)
FetchContent_Declare(benchmark
    URL https://github.com/google/benchmark/archive/refs/tags/v1.10.0.tar.gz)
FetchContent_MakeAvailable(benchmark)

if(MSVC AND MEMALLOC_ENABLE_ASAN)
    target_compile_options(benchmark PRIVATE /fsanitize=address)
endif()

add_executable(memalloc_bench bench_allocators.cpp)
target_link_libraries(memalloc_bench PRIVATE memalloc memalloc_warnings benchmark::benchmark_main)
