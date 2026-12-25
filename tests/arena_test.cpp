#include "memalloc/arena.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>

namespace {

bool is_aligned(const void* p, std::size_t alignment) {
    return reinterpret_cast<std::uintptr_t>(p) % alignment == 0;
}

TEST(Arena, HonoursAlignment) {
    memalloc::Arena arena(256);
    for (std::size_t alignment = 1; alignment <= 4096; alignment *= 2) {
        for (std::size_t size : {1u, 3u, 17u, 100u}) {
            void* p = arena.allocate(size, alignment);
            ASSERT_NE(p, nullptr);
            EXPECT_TRUE(is_aligned(p, alignment)) << size << " / " << alignment;
            std::memset(p, 0xab, size);
        }
    }
}

TEST(Arena, AllocationsDoNotOverlapAcrossChunks) {
    memalloc::Arena arena(64);
    unsigned char* blocks[32];
    for (int i = 0; i < 32; ++i) {
        blocks[i] = static_cast<unsigned char*>(arena.allocate(24, 8));
        ASSERT_NE(blocks[i], nullptr);
        std::memset(blocks[i], i, 24);
    }
    for (int i = 0; i < 32; ++i) {
        for (int j = 0; j < 24; ++j) {
            ASSERT_EQ(blocks[i][j], i);
        }
    }
    EXPECT_GT(arena.chunk_count(), 1u);
}

TEST(Arena, RequestLargerThanChunkSize) {
    memalloc::Arena arena(64);
    void* p = arena.allocate(10'000);
    ASSERT_NE(p, nullptr);
    std::memset(p, 0, 10'000);
    EXPECT_GE(arena.bytes_reserved(), 10'000u);
}

TEST(Arena, ResetReusesChunks) {
    memalloc::Arena arena(128);
    void* first = arena.allocate(100);
    ASSERT_NE(arena.allocate(100), nullptr);
    ASSERT_NE(arena.allocate(500), nullptr);
    const std::size_t reserved = arena.bytes_reserved();

    for (int round = 0; round < 3; ++round) {
        arena.reset();
        EXPECT_EQ(arena.allocate(100), first);
        ASSERT_NE(arena.allocate(100), nullptr);
        ASSERT_NE(arena.allocate(500), nullptr);
        EXPECT_EQ(arena.bytes_reserved(), reserved);
    }
}

TEST(Arena, ImpossibleSizesFailWithoutWrapping) {
    memalloc::Arena arena;
    constexpr auto max = std::numeric_limits<std::size_t>::max();
    void* before = arena.allocate(8, 8);
    EXPECT_EQ(arena.allocate(max), nullptr);
    EXPECT_EQ(arena.allocate(max - 8, 64), nullptr);
    // a failed request must not move the bump pointer
    EXPECT_EQ(arena.allocate(8, 8), static_cast<std::byte*>(before) + 8);
}

}  // namespace
