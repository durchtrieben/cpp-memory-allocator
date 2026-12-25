#pragma once

#include <cstddef>
#include <cstdint>

namespace memalloc::detail {

// Bytes to add to address to make it a multiple of alignment (a power of two).
inline std::size_t padding_for(const void* address, std::size_t alignment) noexcept {
    const auto value = reinterpret_cast<std::uintptr_t>(address);
    return static_cast<std::size_t>((std::uintptr_t{0} - value) & (alignment - 1));
}

constexpr std::size_t round_up(std::size_t n, std::size_t alignment) noexcept {
    return (n + alignment - 1) & ~(alignment - 1);
}

}  // namespace memalloc::detail
