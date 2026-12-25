#include <benchmark/benchmark.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <list>
#include <memory>
#include <numeric>
#include <random>
#include <utility>
#include <vector>

#include "memalloc/arena.hpp"
#include "memalloc/free_list.hpp"
#include "memalloc/pool.hpp"
#include "memalloc/stl_allocator.hpp"

namespace {

constexpr std::size_t block_count = 1000;
constexpr std::size_t block_size = 64;

// Gives std::allocator the same shape as the resources under test.
struct StdHeap {
    void* allocate(std::size_t size) { return std::allocator<std::byte>{}.allocate(size); }
    void deallocate(void* p, std::size_t size) {
        std::allocator<std::byte>{}.deallocate(static_cast<std::byte*>(p), size);
    }
};

struct ArenaHeap {
    memalloc::Arena arena;
    void* allocate(std::size_t size) { return arena.allocate(size); }
    void deallocate(void*, std::size_t) {}
    void end_round() { arena.reset(); }
};

struct PoolHeap {
    memalloc::Pool pool{block_size, block_count};
    void* allocate(std::size_t) { return pool.allocate(); }
    void deallocate(void* p, std::size_t) { pool.deallocate(p); }
};

struct FreeListHeap {
    memalloc::FreeList list{4 * 1024 * 1024};
    void* allocate(std::size_t size) { return list.allocate(size); }
    void deallocate(void* p, std::size_t) { list.deallocate(p); }
};

// Allocate a batch of equally sized blocks, then free them in shuffled order.
template <class Heap>
void fixed_size(benchmark::State& state) {
    Heap heap;
    std::vector<void*> blocks(block_count);
    std::vector<std::size_t> order(block_count);
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::shuffle(order.begin(), order.end(), std::mt19937(1));

    for (auto _ : state) {
        for (void*& p : blocks) {
            p = heap.allocate(block_size);
            *static_cast<char*>(p) = 1;
        }
        benchmark::DoNotOptimize(blocks.data());
        benchmark::ClobberMemory();
        for (std::size_t i : order) {
            heap.deallocate(blocks[i], block_size);
        }
        if constexpr (requires { heap.end_round(); }) {
            heap.end_round();
        }
    }
    state.SetItemsProcessed(state.iterations() * static_cast<std::int64_t>(block_count));
}

// Random slot each step: free it if occupied, otherwise fill it.
template <class Heap>
void mixed_sizes(benchmark::State& state) {
    struct Step {
        std::size_t slot;
        std::size_t size;
    };
    constexpr std::size_t slot_count = 512;
    std::mt19937 rng(2);
    std::uniform_int_distribution<std::size_t> slot(0, slot_count - 1);
    std::uniform_int_distribution<std::size_t> size(8, 1024);
    std::vector<Step> steps(10'000);
    for (Step& step : steps) {
        step = {slot(rng), size(rng)};
    }

    Heap heap;
    std::vector<std::pair<void*, std::size_t>> slots(slot_count);
    for (auto _ : state) {
        for (const Step& step : steps) {
            auto& [ptr, held] = slots[step.slot];
            if (ptr) {
                heap.deallocate(ptr, held);
                ptr = nullptr;
            } else {
                ptr = heap.allocate(step.size);
                held = step.size;
                *static_cast<char*>(ptr) = 1;
                benchmark::DoNotOptimize(ptr);
            }
        }
        // start the next iteration from an empty heap again
        for (auto& [ptr, held] : slots) {
            if (ptr) {
                heap.deallocate(ptr, held);
                ptr = nullptr;
            }
        }
    }
    state.SetItemsProcessed(state.iterations() * static_cast<std::int64_t>(steps.size()));
}

template <class List>
void churn(List& list) {
    for (std::uint64_t i = 0; i < block_count; ++i) {
        list.push_back(i);
    }
    for (auto it = list.begin(); it != list.end();) {
        it = *it % 2 == 0 ? list.erase(it) : std::next(it);
    }
    for (std::uint64_t i = 0; i < block_count / 2; ++i) {
        list.push_back(i);
    }
    benchmark::DoNotOptimize(std::accumulate(list.begin(), list.end(), std::uint64_t{0}));
    list.clear();
}

void list_std(benchmark::State& state) {
    std::list<std::uint64_t> list;
    for (auto _ : state) {
        churn(list);
    }
}

template <class Resource>
using ResourceList =
    std::list<std::uint64_t, memalloc::StlAllocator<std::uint64_t, Resource>>;

void list_pool(benchmark::State& state) {
    // MSVC's list also allocates a sentinel node, hence the spare blocks
    memalloc::Pool pool(32, block_count + 8);
    ResourceList<memalloc::Pool> list(pool);
    for (auto _ : state) {
        churn(list);
    }
}

void list_free_list(benchmark::State& state) {
    memalloc::FreeList heap(1024 * 1024);
    ResourceList<memalloc::FreeList> list(heap);
    for (auto _ : state) {
        churn(list);
    }
}

void list_arena(benchmark::State& state) {
    memalloc::Arena arena;
    for (auto _ : state) {
        {
            ResourceList<memalloc::Arena> list(arena);
            churn(list);
        }
        arena.reset();
    }
}

BENCHMARK(fixed_size<StdHeap>);
BENCHMARK(fixed_size<PoolHeap>);
BENCHMARK(fixed_size<FreeListHeap>);
BENCHMARK(fixed_size<ArenaHeap>);

BENCHMARK(mixed_sizes<StdHeap>);
BENCHMARK(mixed_sizes<FreeListHeap>);

BENCHMARK(list_std);
BENCHMARK(list_pool);
BENCHMARK(list_free_list);
BENCHMARK(list_arena);

}  // namespace
