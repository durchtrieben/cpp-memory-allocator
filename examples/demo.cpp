#include <cstdio>
#include <functional>
#include <list>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "memalloc/arena.hpp"
#include "memalloc/free_list.hpp"
#include "memalloc/pool.hpp"
#include "memalloc/stl_allocator.hpp"

int main() {
    memalloc::Arena arena;
    {
        std::vector<int, memalloc::StlAllocator<int, memalloc::Arena>> squares(arena);
        for (int i = 0; i < 1000; ++i) {
            squares.push_back(i * i);
        }
        std::printf("arena: %zu ints, %zu bytes reserved\n", squares.size(),
                    arena.bytes_reserved());
    }
    arena.reset();

    memalloc::Pool pool(32, 128);
    {
        std::list<int, memalloc::StlAllocator<int, memalloc::Pool>> queue(pool);
        for (int i = 0; i < 100; ++i) {
            queue.push_back(i);
        }
        std::printf("pool: %zu of %zu blocks free\n", pool.available(), pool.capacity());
    }

    memalloc::FreeList heap(64 * 1024);
    {
        using Entry = std::pair<const int, std::string>;
        using Alloc = memalloc::StlAllocator<Entry, memalloc::FreeList>;
        std::unordered_map<int, std::string, std::hash<int>, std::equal_to<int>, Alloc> names(
            Alloc{heap});
        for (int i = 0; i < 200; ++i) {
            names.emplace(i, "item " + std::to_string(i));
        }
        for (int i = 0; i < 200; i += 2) {
            names.erase(i);
        }
        std::printf("free list: %zu free blocks with %zu entries alive\n",
                    heap.stats().free_blocks, names.size());
    }
    std::printf("free list: %zu free block after teardown\n", heap.stats().free_blocks);
}
