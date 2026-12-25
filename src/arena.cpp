#include "memalloc/arena.hpp"

#include <algorithm>
#include <bit>
#include <cassert>
#include <cstddef>
#include <limits>
#include <new>

#include "align.hpp"
#include "asan.hpp"

namespace memalloc {

struct Arena::Chunk {
    Chunk* next;
    std::size_t capacity;

    std::byte* data() noexcept { return reinterpret_cast<std::byte*>(this + 1); }
};

Arena::Arena(std::size_t chunk_size) noexcept : chunk_size_(chunk_size) {}

Arena::~Arena() {
    while (head_) {
        Chunk* next = head_->next;
        detail::unpoison(head_->data(), head_->capacity);
        ::operator delete(head_);
        head_ = next;
    }
}

void* Arena::take(Chunk* chunk, std::size_t offset, std::size_t size,
                  std::size_t alignment) noexcept {
    const std::size_t room = chunk->capacity - offset;
    const std::size_t padding = detail::padding_for(chunk->data() + offset, alignment);
    if (padding > room || size > room - padding) {
        return nullptr;
    }
    std::byte* result = chunk->data() + offset + padding;
    current_ = chunk;
    offset_ = offset + padding + size;
    detail::unpoison(result, size);
    return result;
}

void* Arena::allocate(std::size_t size, std::size_t alignment) noexcept {
    assert(std::has_single_bit(alignment));
    // zero-sized requests still get distinct addresses
    size = std::max<std::size_t>(size, 1);

    Chunk* last = nullptr;
    std::size_t offset = offset_;
    for (Chunk* chunk = current_; chunk; chunk = chunk->next) {
        if (void* p = take(chunk, offset, size, alignment)) {
            return p;
        }
        offset = 0;
        last = chunk;
    }

    constexpr auto max = std::numeric_limits<std::size_t>::max();
    if (alignment > max - sizeof(Chunk) || size > max - sizeof(Chunk) - alignment) {
        return nullptr;
    }
    const std::size_t capacity = std::max(chunk_size_, size + alignment - 1);
    if (capacity > max - sizeof(Chunk)) {
        return nullptr;
    }
    void* memory = ::operator new(sizeof(Chunk) + capacity, std::nothrow);
    if (!memory) {
        return nullptr;
    }

    Chunk* chunk = ::new (memory) Chunk{nullptr, capacity};
    detail::poison(chunk->data(), capacity);
    if (last) {
        last->next = chunk;
    } else {
        head_ = chunk;
    }
    return take(chunk, 0, size, alignment);
}

void Arena::reset() noexcept {
    for (Chunk* chunk = head_; chunk; chunk = chunk->next) {
        detail::poison(chunk->data(), chunk->capacity);
    }
    current_ = head_;
    offset_ = 0;
}

std::size_t Arena::chunk_count() const noexcept {
    std::size_t count = 0;
    for (Chunk* chunk = head_; chunk; chunk = chunk->next) {
        ++count;
    }
    return count;
}

std::size_t Arena::bytes_reserved() const noexcept {
    std::size_t total = 0;
    for (Chunk* chunk = head_; chunk; chunk = chunk->next) {
        total += chunk->capacity;
    }
    return total;
}

}  // namespace memalloc
