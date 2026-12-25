#include "memalloc/stl_allocator.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <functional>
#include <limits>
#include <list>
#include <new>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "memalloc/arena.hpp"
#include "memalloc/free_list.hpp"
#include "memalloc/pool.hpp"

namespace {

template <class T>
using HeapAlloc = memalloc::StlAllocator<T, memalloc::FreeList>;
using HeapVector = std::vector<int, HeapAlloc<int>>;

TEST(StlAllocator, VectorAndUnorderedMapOnFreeList) {
    memalloc::FreeList heap(64 * 1024);
    {
        HeapVector values(heap);
        for (int i = 0; i < 2000; ++i) {
            values.push_back(i);
        }
        EXPECT_EQ(values[1999], 1999);

        using Alloc = HeapAlloc<std::pair<const int, std::string>>;
        std::unordered_map<int, std::string, std::hash<int>, std::equal_to<int>, Alloc> map(
            Alloc{heap});
        for (int i = 0; i < 300; ++i) {
            map.emplace(i, std::to_string(i));
        }
        for (int i = 0; i < 300; i += 3) {
            map.erase(i);
        }
        EXPECT_EQ(map.size(), 200u);
        EXPECT_EQ(map.at(299), "299");
    }
    EXPECT_EQ(heap.stats().free_blocks, 1u);
}

TEST(StlAllocator, ListOnPool) {
    memalloc::Pool pool(48, 64);
    {
        std::list<int, memalloc::StlAllocator<int, memalloc::Pool>> items(pool);
        for (int i = 0; i < 40; ++i) {
            items.push_back(i);
        }
        items.remove_if([](int i) { return i % 2 == 0; });
        EXPECT_EQ(items.size(), 20u);
        EXPECT_LE(pool.available(), 44u);
    }
    EXPECT_EQ(pool.available(), 64u);
}

TEST(StlAllocator, VectorOnArena) {
    memalloc::Arena arena(128);
    std::vector<double, memalloc::StlAllocator<double, memalloc::Arena>> values(arena);
    for (int i = 0; i < 500; ++i) {
        values.push_back(i * 0.5);
    }
    EXPECT_EQ(values.back(), 249.5);
}

TEST(StlAllocator, MoveAssignmentAndSwapTakeTheResourceAlong) {
    memalloc::FreeList a(4096);
    memalloc::FreeList b(4096);
    HeapVector in_a({1, 2, 3}, a);
    HeapVector in_b({4, 5}, b);

    in_a.swap(in_b);
    EXPECT_EQ(in_a.get_allocator().resource(), &b);
    EXPECT_EQ(in_b.get_allocator().resource(), &a);

    const int* storage = in_b.data();
    in_a = std::move(in_b);
    EXPECT_EQ(in_a.get_allocator().resource(), &a);
    EXPECT_EQ(in_a.data(), storage);
}

TEST(StlAllocator, CopyAssignmentKeepsTheDestinationResource) {
    memalloc::FreeList a(4096);
    memalloc::FreeList b(4096);
    HeapVector source({1, 2, 3}, a);
    HeapVector target(b);
    target = source;
    EXPECT_EQ(target.get_allocator().resource(), &b);
    EXPECT_EQ(target, source);
}

TEST(StlAllocator, ReportsFailureByThrowing) {
    memalloc::FreeList heap(256);
    HeapAlloc<int> alloc(heap);
    EXPECT_THROW((void)alloc.allocate(1000), std::bad_alloc);
    EXPECT_THROW((void)alloc.allocate(std::numeric_limits<std::size_t>::max() / 2),
                 std::bad_array_new_length);
}

}  // namespace
