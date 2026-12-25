#include "memalloc/free_list.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <limits>
#include <map>
#include <new>
#include <random>
#include <vector>

namespace {

void expect_fully_free(const memalloc::FreeList& list) {
    const auto stats = list.stats();
    EXPECT_EQ(stats.free_blocks, 1u);
    EXPECT_EQ(stats.free_bytes, list.capacity());
}

TEST(FreeList, SplitsAndRecombines) {
    memalloc::FreeList list(1024);
    void* p = list.allocate(100);
    ASSERT_NE(p, nullptr);
    EXPECT_EQ(list.stats().free_blocks, 1u);
    EXPECT_LT(list.stats().free_bytes, 1024u - 100);

    list.deallocate(p);
    expect_fully_free(list);
}

// Three neighbours a, b, c followed by a block that stays allocated.
struct Neighbours {
    memalloc::FreeList list{1024};
    std::array<void*, 3> blocks{list.allocate(64), list.allocate(64), list.allocate(64)};
    void* guard = list.allocate(64);
};

TEST(FreeList, MergesWithLeftNeighbour) {
    Neighbours n;
    n.list.deallocate(n.blocks[0]);
    const auto before = n.list.stats();
    n.list.deallocate(n.blocks[1]);
    EXPECT_EQ(n.list.stats().free_blocks, before.free_blocks);
    EXPECT_EQ(n.list.allocate(128 + 16), n.blocks[0]);
}

TEST(FreeList, MergesWithRightNeighbour) {
    Neighbours n;
    n.list.deallocate(n.blocks[1]);
    const auto before = n.list.stats();
    n.list.deallocate(n.blocks[0]);
    EXPECT_EQ(n.list.stats().free_blocks, before.free_blocks);
    EXPECT_EQ(n.list.allocate(128 + 16), n.blocks[0]);
}

TEST(FreeList, MergesWithBothNeighbours) {
    Neighbours n;
    n.list.deallocate(n.blocks[0]);
    n.list.deallocate(n.blocks[2]);
    EXPECT_EQ(n.list.stats().free_blocks, 3u);  // two holes and the tail
    n.list.deallocate(n.blocks[1]);
    EXPECT_EQ(n.list.stats().free_blocks, 2u);
    EXPECT_EQ(n.list.allocate(192 + 32), n.blocks[0]);
}

TEST(FreeList, EveryFreeOrderEndsInOneBlock) {
    std::array<int, 4> order{0, 1, 2, 3};
    do {
        Neighbours n;
        const std::array<void*, 4> all{n.blocks[0], n.blocks[1], n.blocks[2], n.guard};
        for (int i : order) {
            n.list.deallocate(all[i]);
        }
        expect_fully_free(n.list);
    } while (std::next_permutation(order.begin(), order.end()));
}

TEST(FreeList, ExhaustionAndRecovery) {
    memalloc::FreeList list(4096);
    std::vector<void*> blocks;
    while (void* p = list.allocate(48)) {
        blocks.push_back(p);
    }
    EXPECT_EQ(blocks.size(), 4096u / 64);
    EXPECT_EQ(list.stats().free_blocks, 0u);

    list.deallocate(blocks[10]);
    EXPECT_EQ(list.allocate(48), blocks[10]);
    for (void* p : blocks) {
        list.deallocate(p);
    }
    expect_fully_free(list);
}

TEST(FreeList, RemainderTooSmallForABlockIsNotLost) {
    // 16 bytes would be left over, which is only enough for a header
    memalloc::FreeList list(128);
    void* p = list.allocate(96);
    ASSERT_NE(p, nullptr);
    EXPECT_EQ(list.stats().free_bytes, 0u);
    list.deallocate(p);
    expect_fully_free(list);
}

TEST(FreeList, OverAlignedRequests) {
    memalloc::FreeList list(64 * 1024);
    std::vector<void*> blocks;
    for (std::size_t alignment = 1; alignment <= 4096; alignment *= 2) {
        for (std::size_t size : {1u, 40u, 200u}) {
            void* p = list.allocate(size, alignment);
            ASSERT_NE(p, nullptr) << size << " / " << alignment;
            EXPECT_EQ(reinterpret_cast<std::uintptr_t>(p) % alignment, 0u);
            std::memset(p, 0x5a, size);
            blocks.push_back(p);
        }
    }
    for (void* p : blocks) {
        list.deallocate(p);
    }
    expect_fully_free(list);
}

TEST(FreeList, PaddingInFrontOfAlignedBlockStaysUsable) {
    memalloc::FreeList list(8192);
    void* small = list.allocate(16);
    void* aligned = list.allocate(64, 1024);
    ASSERT_NE(aligned, nullptr);
    const auto stats = list.stats();
    // header + payload for each of the two allocations, everything else is free
    EXPECT_EQ(stats.free_bytes, 8192u - 32 - 80);

    list.deallocate(aligned);
    list.deallocate(small);
    expect_fully_free(list);
}

TEST(FreeList, HugeSizeOrAlignmentFails) {
    memalloc::FreeList list(1024);
    constexpr auto max = std::numeric_limits<std::size_t>::max();
    EXPECT_EQ(list.allocate(max), nullptr);
    EXPECT_EQ(list.allocate(max - 15), nullptr);
    EXPECT_EQ(list.allocate(8, std::size_t{1} << (sizeof(std::size_t) * 8 - 1)), nullptr);
    EXPECT_EQ(list.allocate(1024), nullptr);  // no room for the header
    EXPECT_NE(list.allocate(1024 - 16), nullptr);
    EXPECT_THROW(memalloc::FreeList{max}, std::bad_alloc);
}

TEST(FreeList, RandomisedAllocAndFree) {
    struct Block {
        std::size_t size;
        unsigned char fill;
    };
    memalloc::FreeList list(64 * 1024);
    std::map<unsigned char*, Block> live;  // ordered by address for the overlap check
    std::mt19937 rng(1234);

    auto release = [&](auto it) {
        const auto [ptr, block] = *it;
        ASSERT_TRUE(std::all_of(ptr, ptr + block.size,
                                [f = block.fill](unsigned char c) { return c == f; }));
        list.deallocate(ptr);
        live.erase(it);
    };

    for (int step = 0; step < 5000; ++step) {
        if (live.empty() || rng() % 100 < 55) {
            const std::size_t size = rng() % 512;
            const std::size_t alignment = std::size_t{1} << (rng() % 8);
            auto* p = static_cast<unsigned char*>(list.allocate(size, alignment));
            if (!p) {
                ASSERT_NO_FATAL_FAILURE(release(std::next(live.begin(), rng() % live.size())));
                continue;
            }
            const auto fill = static_cast<unsigned char>(step);
            std::memset(p, fill, size);
            const auto [it, inserted] = live.emplace(p, Block{size, fill});
            ASSERT_TRUE(inserted);
            if (it != live.begin()) {
                const auto& [prev_ptr, prev] = *std::prev(it);
                ASSERT_LE(prev_ptr + prev.size, p);
            }
            if (std::next(it) != live.end()) {
                ASSERT_LE(p + size, std::next(it)->first);
            }
        } else {
            ASSERT_NO_FATAL_FAILURE(release(std::next(live.begin(), rng() % live.size())));
        }
    }
    while (!live.empty()) {
        ASSERT_NO_FATAL_FAILURE(release(live.begin()));
    }
    expect_fully_free(list);
}

}  // namespace
