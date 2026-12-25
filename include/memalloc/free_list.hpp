#pragma once

#include <cstddef>

namespace memalloc {

// Variable-size allocations from a fixed buffer. First fit, splits blocks on
// allocate and merges free neighbours on deallocate.
class FreeList {
public:
    struct Stats {
        std::size_t free_blocks = 0;
        std::size_t free_bytes = 0;  // includes block headers
        std::size_t largest_free_block = 0;
    };

    // Throws std::bad_alloc if the buffer can't be allocated.
    explicit FreeList(std::size_t capacity);
    ~FreeList();

    FreeList(const FreeList&) = delete;
    FreeList& operator=(const FreeList&) = delete;

    // alignment must be a power of two. nullptr if no free block is big enough.
    [[nodiscard]] void* allocate(std::size_t size,
                                 std::size_t alignment = alignof(std::max_align_t)) noexcept;
    void deallocate(void* ptr) noexcept;

    std::size_t capacity() const noexcept { return capacity_; }
    Stats stats() const noexcept;

private:
    void insert_free(std::byte* block) noexcept;
    void unlink(std::byte* block) noexcept;
    void set_prev_size(std::byte* block, std::size_t prev_size) noexcept;

    std::size_t capacity_ = 0;
    std::byte* buffer_ = nullptr;
    std::byte* free_head_ = nullptr;
};

}  // namespace memalloc
