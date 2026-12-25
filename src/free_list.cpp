#include "memalloc/free_list.hpp"

#include <algorithm>
#include <bit>
#include <cassert>
#include <cstddef>
#include <cstring>
#include <limits>
#include <new>

#include "align.hpp"
#include "asan.hpp"

// The buffer is a contiguous run of blocks. Each starts with a Header, and the
// payload of a free block holds the Links of the free list. Block sizes are
// multiples of the granule, which leaves the low bit of the size for a flag.
//
// Both structs are only ever copied in and out with memcpy, so there are no
// lifetime or aliasing questions when a block changes hands. Under ASan they
// stay poisoned in between, which catches under- and overruns into them.

namespace memalloc {
namespace {

constexpr std::size_t granule = 16;
constexpr std::size_t header_size = granule;
constexpr std::size_t min_block = header_size + granule;

struct Header {
    std::size_t size_and_used;
    std::size_t prev_size;  // 0 for the first block

    std::size_t size() const { return size_and_used & ~std::size_t{1}; }
    bool used() const { return (size_and_used & 1) != 0; }
};

struct Links {
    std::byte* prev;
    std::byte* next;
};

static_assert(sizeof(Header) <= header_size && sizeof(Links) <= min_block - header_size);
static_assert(alignof(std::max_align_t) <= granule);

template <class T>
T load(const std::byte* at) noexcept {
    T value;
    detail::unpoison(at, sizeof(T));
    std::memcpy(&value, at, sizeof(T));
    detail::poison(at, sizeof(T));
    return value;
}

template <class T>
void store(std::byte* at, const T& value) noexcept {
    detail::unpoison(at, sizeof(T));
    std::memcpy(at, &value, sizeof(T));
    detail::poison(at, sizeof(T));
}

Links links_of(const std::byte* block) noexcept {
    return load<Links>(block + header_size);
}

void set_links(std::byte* block, Links links) noexcept {
    store(block + header_size, links);
}

}  // namespace

FreeList::FreeList(std::size_t capacity) {
    if (capacity > std::numeric_limits<std::size_t>::max() - granule) {
        throw std::bad_array_new_length();
    }
    capacity_ = std::max(detail::round_up(capacity, granule), min_block);
    buffer_ = static_cast<std::byte*>(::operator new(capacity_, std::align_val_t{granule}));
    detail::poison(buffer_, capacity_);
    store(buffer_, Header{capacity_, 0});
    insert_free(buffer_);
}

FreeList::~FreeList() {
    detail::unpoison(buffer_, capacity_);
    ::operator delete(buffer_, std::align_val_t{granule});
}

void FreeList::insert_free(std::byte* block) noexcept {
    set_links(block, {nullptr, free_head_});
    if (free_head_) {
        set_links(free_head_, {block, links_of(free_head_).next});
    }
    free_head_ = block;
}

void FreeList::unlink(std::byte* block) noexcept {
    const Links links = links_of(block);
    if (links.prev) {
        set_links(links.prev, {links_of(links.prev).prev, links.next});
    } else {
        free_head_ = links.next;
    }
    if (links.next) {
        set_links(links.next, {links.prev, links_of(links.next).next});
    }
}

// Fixes up the back reference of whatever follows a resized block.
void FreeList::set_prev_size(std::byte* block, std::size_t prev_size) noexcept {
    if (block == buffer_ + capacity_) {
        return;
    }
    Header header = load<Header>(block);
    header.prev_size = prev_size;
    store(block, header);
}

void* FreeList::allocate(std::size_t size, std::size_t alignment) noexcept {
    assert(std::has_single_bit(alignment));
    // rejecting these up front also keeps the arithmetic below from wrapping
    if (size > capacity_ || alignment > capacity_) {
        return nullptr;
    }
    alignment = std::max(alignment, granule);
    const std::size_t needed =
        header_size + std::max(detail::round_up(size, granule), min_block - header_size);

    for (std::byte* block = free_head_; block; block = links_of(block).next) {
        const Header header = load<Header>(block);

        // For over-aligned requests the space in front of the payload becomes a
        // free block of its own, so it has to be large enough to be one.
        std::size_t gap = detail::padding_for(block + header_size, alignment);
        if (gap != 0 && gap < min_block) {
            gap += alignment;
        }
        if (gap > header.size() || header.size() - gap < needed) {
            continue;
        }

        unlink(block);
        std::size_t block_size = header.size() - gap;
        std::size_t prev_size = header.prev_size;
        if (gap != 0) {
            store(block, Header{gap, prev_size});
            insert_free(block);
            block += gap;
            prev_size = gap;
        }

        // A tail too small to be a block stays with this allocation and comes
        // back when it's freed.
        if (block_size - needed >= min_block) {
            std::byte* tail = block + needed;
            const std::size_t tail_size = block_size - needed;
            store(tail, Header{tail_size, needed});
            insert_free(tail);
            set_prev_size(tail + tail_size, tail_size);
            block_size = needed;
        } else {
            set_prev_size(block + block_size, block_size);
        }

        store(block, Header{block_size | 1, prev_size});
        detail::unpoison(block + header_size, size);
        return block + header_size;
    }
    return nullptr;
}

void FreeList::deallocate(void* ptr) noexcept {
    if (!ptr) {
        return;
    }
    std::byte* block = static_cast<std::byte*>(ptr) - header_size;
    assert(block >= buffer_ && block < buffer_ + capacity_);

    const Header header = load<Header>(block);
    assert(header.used() && "double free or bad pointer");

    std::size_t size = header.size();
    std::size_t prev_size = header.prev_size;
    detail::poison(ptr, size - header_size);
    // Clear the flag even if this header is about to be absorbed by the left
    // neighbour, so that a second free of ptr still trips the assert.
    store(block, Header{size, prev_size});

    std::byte* next = block + size;
    if (next != buffer_ + capacity_) {
        const Header next_header = load<Header>(next);
        if (!next_header.used()) {
            unlink(next);
            size += next_header.size();
        }
    }
    if (prev_size != 0) {
        std::byte* prev = block - prev_size;
        const Header prev_header = load<Header>(prev);
        if (!prev_header.used()) {
            unlink(prev);
            block = prev;
            size += prev_header.size();
            prev_size = prev_header.prev_size;
        }
    }

    store(block, Header{size, prev_size});
    set_prev_size(block + size, size);
    insert_free(block);
}

FreeList::Stats FreeList::stats() const noexcept {
    Stats stats;
    for (std::byte* block = free_head_; block; block = links_of(block).next) {
        const std::size_t size = load<Header>(block).size();
        ++stats.free_blocks;
        stats.free_bytes += size;
        stats.largest_free_block = std::max(stats.largest_free_block, size);
    }
    return stats;
}

}  // namespace memalloc
