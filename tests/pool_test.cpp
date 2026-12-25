#include "memalloc/pool.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <limits>
#include <new>
#include <set>
#include <vector>

namespace {

TEST(Pool, BlocksAreAlignedAndDistinct) {
    for (std::size_t alignment : {1u, 8u, 64u, 256u}) {
        memalloc::Pool pool(40, 16, alignment);
        std::set<std::uintptr_t> addresses;
        while (void* p = pool.allocate()) {
            const auto address = reinterpret_cast<std::uintptr_t>(p);
            EXPECT_EQ(address % alignment, 0u);
            std::memset(p, 0xff, pool.block_size());
            addresses.insert(address);
        }
        ASSERT_EQ(addresses.size(), 16u);
        auto previous = addresses.begin();
        for (auto it = std::next(previous); it != addresses.end(); ++it, ++previous) {
            EXPECT_GE(*it - *previous, pool.block_size());
        }
    }
}

TEST(Pool, ExhaustionAndReuse) {
    memalloc::Pool pool(16, 3);
    std::vector<void*> blocks{pool.allocate(), pool.allocate(), pool.allocate()};
    EXPECT_EQ(pool.allocate(), nullptr);
    EXPECT_EQ(pool.available(), 0u);

    pool.deallocate(blocks[1]);
    EXPECT_EQ(pool.allocate(), blocks[1]);
    EXPECT_EQ(pool.allocate(), nullptr);

    for (void* p : blocks) {
        pool.deallocate(p);
    }
    EXPECT_EQ(pool.available(), 3u);
}

TEST(Pool, TinyBlocksStillHoldTheFreeList) {
    memalloc::Pool pool(1, 8, 1);
    EXPECT_GE(pool.block_size(), sizeof(void*));
}

TEST(Pool, RejectsRequestsThatDontFit) {
    memalloc::Pool pool(32, 4, 16);
    EXPECT_EQ(pool.allocate(33, 8), nullptr);
    EXPECT_EQ(pool.allocate(8, 32), nullptr);
    EXPECT_EQ(pool.available(), 4u);
    EXPECT_NE(pool.allocate(32, 16), nullptr);
}

TEST(Pool, SizeOverflowThrows) {
    constexpr auto max = std::numeric_limits<std::size_t>::max();
    EXPECT_THROW(memalloc::Pool(max / 2, 4), std::bad_alloc);
    EXPECT_THROW(memalloc::Pool(max - 2, 1), std::bad_alloc);
    EXPECT_THROW(memalloc::Pool(64, max / 32), std::bad_alloc);
}

}  // namespace
