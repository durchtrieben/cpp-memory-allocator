#pragma once

#include <cstddef>

#if defined(__SANITIZE_ADDRESS__)
#define MEMALLOC_ASAN 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define MEMALLOC_ASAN 1
#endif
#endif

#ifdef MEMALLOC_ASAN
#include <sanitizer/asan_interface.h>
#endif

namespace memalloc::detail {

inline void poison([[maybe_unused]] const void* p, [[maybe_unused]] std::size_t n) noexcept {
#ifdef MEMALLOC_ASAN
    __asan_poison_memory_region(p, n);
#endif
}

inline void unpoison([[maybe_unused]] const void* p, [[maybe_unused]] std::size_t n) noexcept {
#ifdef MEMALLOC_ASAN
    __asan_unpoison_memory_region(p, n);
#endif
}

}  // namespace memalloc::detail
