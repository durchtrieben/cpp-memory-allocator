#pragma once

#include <cstddef>
#include <limits>
#include <new>
#include <type_traits>

namespace memalloc {

// Adapts Arena, Pool or FreeList to the standard allocator interface. Holds a
// pointer to the resource, which has to outlive every container using it.
template <class T, class Resource>
class StlAllocator {
public:
    using value_type = T;

    // Moving and swapping containers hands the memory over along with the
    // elements. Copy assignment keeps the destination in its own resource.
    using propagate_on_container_copy_assignment = std::false_type;
    using propagate_on_container_move_assignment = std::true_type;
    using propagate_on_container_swap = std::true_type;

    StlAllocator(Resource& resource) noexcept : resource_(&resource) {}

    template <class U>
    StlAllocator(const StlAllocator<U, Resource>& other) noexcept : resource_(other.resource()) {}

    [[nodiscard]] T* allocate(std::size_t n) {
        if (n > std::numeric_limits<std::size_t>::max() / sizeof(T)) {
            throw std::bad_array_new_length();
        }
        void* p = resource_->allocate(n * sizeof(T), alignof(T));
        if (!p) {
            throw std::bad_alloc();
        }
        return static_cast<T*>(p);
    }

    void deallocate(T* p, std::size_t) noexcept { resource_->deallocate(p); }

    Resource* resource() const noexcept { return resource_; }

    template <class U>
    bool operator==(const StlAllocator<U, Resource>& other) const noexcept {
        return resource_ == other.resource();
    }

private:
    Resource* resource_;
};

}  // namespace memalloc
