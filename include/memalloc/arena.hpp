#pragma once

#include <cstddef>

namespace memalloc {

// Bump allocator. Grows by adding chunks; memory is only returned to the
// system when the arena is destroyed.
class Arena {
public:
    static constexpr std::size_t default_chunk_size = 64 * 1024;

    explicit Arena(std::size_t chunk_size = default_chunk_size) noexcept;
    ~Arena();

    Arena(const Arena&) = delete;
    Arena& operator=(const Arena&) = delete;

    // alignment must be a power of two. Returns nullptr if a new chunk is
    // needed and can't be allocated.
    [[nodiscard]] void* allocate(std::size_t size,
                                 std::size_t alignment = alignof(std::max_align_t)) noexcept;

    // Individual frees are ignored, use reset().
    void deallocate(void*) noexcept {}

    // Invalidates every pointer handed out so far. Chunks are kept for reuse.
    void reset() noexcept;

    std::size_t chunk_count() const noexcept;
    std::size_t bytes_reserved() const noexcept;

private:
    struct Chunk;

    void* take(Chunk* chunk, std::size_t offset, std::size_t size, std::size_t alignment) noexcept;

    std::size_t chunk_size_;
    Chunk* head_ = nullptr;
    Chunk* current_ = nullptr;
    std::size_t offset_ = 0;
};

}  // namespace memalloc
