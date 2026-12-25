#include "memalloc/pool.hpp"

#include <algorithm>
#include <bit>
#include <cassert>
#include <cstddef>
#include <cstring>
#include <limits>
#include <new>

#include "align.hpp"
#include "asan.hpp"

namespace memalloc {

Pool::Pool(std::size_t block_size, std::size_t block_count, std::size_t alignment)
    : alignment_(std::max(alignment, alignof(std::byte*))), block_count_(block_count) {
    assert(std::has_single_bit(alignment));

    constexpr auto max = std::numeric_limits<std::size_t>::max();
    block_size = std::max(block_size, sizeof(std::byte*));
    if (block_size > max - alignment_) {
        throw std::bad_array_new_length();
    }
    block_size_ = detail::round_up(block_size, alignment_);
    if (block_count > max / block_size_) {
        throw std::bad_array_new_length();
    }

    buffer_ = static_cast<std::byte*>(
        ::operator new(block_size_ * block_count_, std::align_val_t{alignment_}));
    // back to front, so blocks are first handed out in address order
    for (std::size_t i = block_count_; i > 0; --i) {
        push(buffer_ + (i - 1) * block_size_);
    }
}

Pool::~Pool() {
    detail::unpoison(buffer_, block_size_ * block_count_);
    ::operator delete(buffer_, std::align_val_t{alignment_});
}

void Pool::push(std::byte* block) noexcept {
    detail::unpoison(block, sizeof(free_head_));
    std::memcpy(block, &free_head_, sizeof(free_head_));
    detail::poison(block, block_size_);
    free_head_ = block;
    ++available_;
}

void* Pool::pop(std::size_t size) noexcept {
    std::byte* block = free_head_;
    if (!block) {
        return nullptr;
    }
    detail::unpoison(block, sizeof(free_head_));
    std::memcpy(&free_head_, block, sizeof(free_head_));
    detail::poison(block, sizeof(free_head_));
    detail::unpoison(block, size);
    --available_;
    return block;
}

void* Pool::allocate() noexcept {
    return pop(block_size_);
}

void* Pool::allocate(std::size_t size, std::size_t alignment) noexcept {
    if (size > block_size_ || alignment > alignment_) {
        return nullptr;
    }
    return pop(size);
}

void Pool::deallocate(void* ptr) noexcept {
    if (!ptr) {
        return;
    }
    auto* block = static_cast<std::byte*>(ptr);
    assert(block >= buffer_ && block < buffer_ + block_size_ * block_count_);
    assert((block - buffer_) % static_cast<std::ptrdiff_t>(block_size_) == 0);
    push(block);
}

}  // namespace memalloc
