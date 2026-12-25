// Only part of the build with MEMALLOC_ENABLE_ASAN.
#include <gtest/gtest.h>
#include <sanitizer/asan_interface.h>

#include "memalloc/arena.hpp"
#include "memalloc/free_list.hpp"
#include "memalloc/pool.hpp"

namespace {

bool poisoned(const void* p) {
    return __asan_address_is_poisoned(p) != 0;
}

TEST(Asan, ArenaPoisonsOnReset) {
    memalloc::Arena arena;
    auto* p = static_cast<char*>(arena.allocate(32));
    EXPECT_FALSE(poisoned(p + 31));
    EXPECT_TRUE(poisoned(p + 32));
    arena.reset();
    EXPECT_TRUE(poisoned(p));
}

TEST(Asan, PoolPoisonsFreeBlocks) {
    memalloc::Pool pool(64, 2);
    auto* p = static_cast<char*>(pool.allocate(20, 8));
    EXPECT_FALSE(poisoned(p + 19));
    EXPECT_TRUE(poisoned(p + 20));
    pool.deallocate(p);
    EXPECT_TRUE(poisoned(p));
    EXPECT_TRUE(poisoned(p + 63));
}

TEST(Asan, FreeListPoisonsHeadersSlackAndFreedBlocks) {
    memalloc::FreeList list(1024);
    auto* a = static_cast<char*>(list.allocate(20));
    auto* b = static_cast<char*>(list.allocate(20));
    EXPECT_TRUE(poisoned(a - 1));
    EXPECT_FALSE(poisoned(a + 19));
    EXPECT_TRUE(poisoned(a + 20));

    list.deallocate(a);
    EXPECT_TRUE(poisoned(a));
    EXPECT_FALSE(poisoned(b));
    list.deallocate(b);
    EXPECT_TRUE(poisoned(b));
}

TEST(AsanDeathTest, UseAfterFreeIsReported) {
    memalloc::FreeList list(1024);
    auto* p = static_cast<volatile char*>(list.allocate(16));
    list.deallocate(const_cast<char*>(p));
    EXPECT_DEATH((void)p[0], "use-after-poison");
}

}  // namespace
