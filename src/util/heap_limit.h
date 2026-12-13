// --max-memory-mb on macOS, where the system accepts RLIMIT_AS but does not enforce it.
//
// Linux limits the address space (setrlimit RLIMIT_AS), Windows the committed memory (a job object). On macOS the heap
// is counted instead: every allocation of the program goes through the counter (operator new and delete, pugixml's
// allocation functions, and the C allocations of the bundled zlib and libjpeg, whose malloc, calloc, realloc and free
// are the dox_heap_* functions below; CMakeLists.txt compiles them so). An allocation that would take the heap beyond the
// limit fails as it fails under RLIMIT_AS: operator new throws std::bad_alloc, malloc returns null. Elsewhere the
// functions are not used and set_heap_limit does nothing.
#pragma once

#include <cstddef>

namespace eqx {

// Bytes the heap and the validation stacks may hold from now on (0: no limit).
void set_heap_limit(unsigned long long bytes);

// A thread stack of `bytes` counts as RLIMIT_AS counts a mapped stack on Linux: false (nothing counted) when it does not
// fit under the limit, as the stack's mmap fails there. unreserve_heap gives it back when the thread has ended.
bool reserve_heap(unsigned long long bytes);
void unreserve_heap(unsigned long long bytes);

}  // namespace eqx

extern "C" {
void* dox_heap_malloc(std::size_t n);
void* dox_heap_calloc(std::size_t count, std::size_t n);
void* dox_heap_realloc(void* p, std::size_t n);
void dox_heap_free(void* p);
}
