#pragma once

#include <cstddef>

namespace memalloc {

// Fixed number of equally sized blocks. The free list is stored inside the
// unused blocks, so there is no per-block overhead.
class Pool {
public:
    // block_size is rounded up to a multiple of the alignment.
    // Throws std::bad_alloc if the buffer can't be allocated.
    Pool(std::size_t block_size, std::size_t block_count,
         std::size_t alignment = alignof(std::max_align_t));
    ~Pool();

    Pool(const Pool&) = delete;
    Pool& operator=(const Pool&) = delete;

    // nullptr when all blocks are in use.
    [[nodiscard]] void* allocate() noexcept;

    // Same, but also nullptr if the request doesn't fit in a block.
    [[nodiscard]] void* allocate(std::size_t size, std::size_t alignment) noexcept;

    void deallocate(void* ptr) noexcept;

    std::size_t block_size() const noexcept { return block_size_; }
    std::size_t capacity() const noexcept { return block_count_; }
    std::size_t available() const noexcept { return available_; }

private:
    void* pop(std::size_t size) noexcept;
    void push(std::byte* block) noexcept;

    std::size_t alignment_;
    std::size_t block_size_ = 0;
    std::size_t block_count_;
    std::size_t available_ = 0;
    std::byte* buffer_ = nullptr;
    std::byte* free_head_ = nullptr;
};

}  // namespace memalloc
