# memalloc

A small C++20 library with three allocators and an adapter that lets the
standard containers use them.

| Type | Allocation sizes | Individual free | Cost | When full |
|------|------------------|-----------------|------|-----------|
| `Arena` | any | no, only `reset()` | pointer bump | adds a chunk |
| `Pool` | one fixed block size | yes | O(1) | returns `nullptr` |
| `FreeList` | any | yes | O(number of free blocks) | returns `nullptr` |

None of them is thread-safe. Use one instance per thread or lock around it.

## Usage

```cpp
#include "memalloc/free_list.hpp"
#include "memalloc/stl_allocator.hpp"

memalloc::FreeList heap(64 * 1024);
std::vector<int, memalloc::StlAllocator<int, memalloc::FreeList>> values(heap);
values.push_back(42);
```

`allocate(size, alignment)` on the three resources is `noexcept` and reports
failure with `nullptr`; `StlAllocator` turns that into `std::bad_alloc`.
Alignment has to be a power of two. See `examples/demo.cpp` for all three.

## Design

### Arena

A linked list of chunks and an offset into the current one. When a request
doesn't fit, the arena moves on to the next chunk or allocates a new one, sized
up for large requests. A fixed buffer would be simpler, but then the caller has
to know the peak usage in advance. The price is that whatever is left in a chunk
that was skipped stays unused until the next `reset()`, which keeps all chunks.

Nothing is destroyed on `reset()`. Objects with non-trivial destructors have to
be destroyed by the owner first.

### Pool

One buffer cut into equal blocks. A free block stores the pointer to the next
free one, so there is no per-block overhead. Blocks are at least pointer sized
and rounded up to the alignment given to the constructor.

### FreeList

One buffer of contiguous blocks, each with a 16 byte header holding its own size
and the size of the block before it. That is enough to find both neighbours in
constant time, so `deallocate` always merges adjacent free blocks. Free blocks
are kept in a doubly linked list stored in their payload.

- Search is first fit, newest free block first. Segregated size classes would
  bound the search but add a fair amount of code.
- Sizes are multiples of 16 and the smallest block is 32 bytes. A tail smaller
  than that is left attached to the allocation and returns with it.
- For alignments above 16 the space in front of the payload is split off as a
  free block of its own, so a header always sits directly before the pointer
  handed out.

### StlAllocator

`StlAllocator<T, Resource>` stores a pointer to the resource, which must outlive
the containers. Two allocators are equal if they use the same resource. Move
assignment and swap propagate the allocator, so both are cheap and never copy
elements between resources. Copy assignment does not, so a container stays in
the resource it was created with.

This is a classic allocator rather than a `std::pmr::memory_resource`: no
virtual call per allocation, at the cost of the resource type showing up in the
container type.

`Pool` only suits node-based containers such as `std::list` or `std::map`, with a
block size at least as large as the node. `std::vector` and the bucket array of
`std::unordered_map` need variable sizes.

### AddressSanitizer

With ASan enabled the library poisons everything it hasn't handed out: unused
arena space, free pool blocks, free blocks and headers in the free list. Use
after `reset()`, use after free and overruns into a header are reported as
`use-after-poison`. Limits: ASan works on 8 byte granules, and there are no red
zones between neighbouring arena or pool allocations that fill their space
completely.

## Building

Needs CMake 3.20 or newer and a C++20 compiler. GoogleTest and Google Benchmark
are downloaded at configure time.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release
```

AddressSanitizer build (also enables UBSan with GCC and Clang):

```sh
cmake -S . -B build-asan -DCMAKE_BUILD_TYPE=Debug -DMEMALLOC_ENABLE_ASAN=ON
cmake --build build-asan --config Debug
ctest --test-dir build-asan -C Debug
```

Options: `MEMALLOC_BUILD_TESTS`, `MEMALLOC_BUILD_BENCHMARKS`,
`MEMALLOC_BUILD_EXAMPLES` (all on for a top-level build) and
`MEMALLOC_ENABLE_ASAN` (off).

## Benchmarks

`build/bench/memalloc_bench` compares against `std::allocator` with batches of
64 byte blocks freed in random order, random mixed sizes (8 to 1024 bytes) with
random frees, and churn on a `std::list`. Run it from a Release build. The
results depend heavily on the platform's `malloc`.

The arena does no work on free, so its numbers are only meaningful for code
where releasing everything at once is acceptable.

## Limitations

- Not thread-safe.
- `Pool` and `FreeList` never grow.
- Freeing a pointer twice or freeing a foreign pointer is undefined behaviour.
  Debug builds assert on some of these cases, not all.
- Every `FreeList` allocation costs at least 32 bytes.
