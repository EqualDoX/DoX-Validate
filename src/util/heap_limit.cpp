#include "util/heap_limit.h"

#if defined(__APPLE__)

#include <malloc/malloc.h>   // malloc_size

#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <new>

#include <pugixml.hpp>

namespace {

// Bytes of the blocks the heap holds (as malloc_size reports them, rounding included) and the limit. Counting starts with
// the first allocation of the process, so that what is freed after the limit is set was counted when it was allocated.
std::atomic<std::uint64_t> g_used{0};
std::atomic<std::uint64_t> g_limit{UINT64_MAX};

// p was just allocated: counted, or freed and nullptr when the heap would then be above the limit.
void* admit(void* p) {
    if (!p) return nullptr;
    const std::uint64_t n = malloc_size(p);
    const std::uint64_t before = g_used.fetch_add(n, std::memory_order_relaxed);
    if (before + n > g_limit.load(std::memory_order_relaxed)) {
        g_used.fetch_sub(n, std::memory_order_relaxed);
        std::free(p);
        return nullptr;
    }
    return p;
}

void release(void* p) {
    if (!p) return;
    g_used.fetch_sub(malloc_size(p), std::memory_order_relaxed);
    std::free(p);
}

void* allocate(std::size_t n) { return admit(std::malloc(n ? n : 1)); }

void* allocate_aligned(std::size_t n, std::size_t align) {
    void* p = nullptr;
    if (align < sizeof(void*)) align = sizeof(void*);
    if (posix_memalign(&p, align, n ? n : 1) != 0) return nullptr;
    return admit(p);
}

void* allocate_or_throw(std::size_t n) {
    for (;;) {
        if (void* p = allocate(n)) return p;
        std::new_handler h = std::get_new_handler();
        if (!h) throw std::bad_alloc();
        h();
    }
}

void* allocate_aligned_or_throw(std::size_t n, std::size_t align) {
    for (;;) {
        if (void* p = allocate_aligned(n, align)) return p;
        std::new_handler h = std::get_new_handler();
        if (!h) throw std::bad_alloc();
        h();
    }
}

}  // namespace

namespace eqx {

void set_heap_limit(unsigned long long bytes) {
    pugi::set_memory_management_functions(dox_heap_malloc, dox_heap_free);
    g_limit.store(bytes ? bytes : UINT64_MAX, std::memory_order_relaxed);
}

bool reserve_heap(unsigned long long bytes) {
    const std::uint64_t before = g_used.fetch_add(bytes, std::memory_order_relaxed);
    if (before + bytes > g_limit.load(std::memory_order_relaxed)) {
        g_used.fetch_sub(bytes, std::memory_order_relaxed);
        return false;
    }
    return true;
}

void unreserve_heap(unsigned long long bytes) { g_used.fetch_sub(bytes, std::memory_order_relaxed); }

}  // namespace eqx

extern "C" {

void* dox_heap_malloc(std::size_t n) { return admit(std::malloc(n)); }

void* dox_heap_calloc(std::size_t count, std::size_t n) { return admit(std::calloc(count, n)); }

// A block that has to grow is allocated anew (counted, refused beyond the limit) and the bytes copied: on failure the old
// block is still valid and unchanged, as realloc promises.
void* dox_heap_realloc(void* p, std::size_t n) {
    if (!p) return dox_heap_malloc(n);
    const std::size_t old_size = malloc_size(p);
    if (n <= old_size) return p;
    void* q = dox_heap_malloc(n);
    if (!q) return nullptr;
    std::memcpy(q, p, old_size);
    release(p);
    return q;
}

void dox_heap_free(void* p) { release(p); }

}  // extern "C"

// The replaceable allocation functions of the C++ library: every operator new of the program and of libc++ comes here.
void* operator new(std::size_t n) { return allocate_or_throw(n); }
void* operator new[](std::size_t n) { return allocate_or_throw(n); }
void* operator new(std::size_t n, const std::nothrow_t&) noexcept { return allocate(n); }
void* operator new[](std::size_t n, const std::nothrow_t&) noexcept { return allocate(n); }
void* operator new(std::size_t n, std::align_val_t a) { return allocate_aligned_or_throw(n, static_cast<std::size_t>(a)); }
void* operator new[](std::size_t n, std::align_val_t a) { return allocate_aligned_or_throw(n, static_cast<std::size_t>(a)); }
void* operator new(std::size_t n, std::align_val_t a, const std::nothrow_t&) noexcept {
    return allocate_aligned(n, static_cast<std::size_t>(a));
}
void* operator new[](std::size_t n, std::align_val_t a, const std::nothrow_t&) noexcept {
    return allocate_aligned(n, static_cast<std::size_t>(a));
}
void operator delete(void* p) noexcept { release(p); }
void operator delete[](void* p) noexcept { release(p); }
void operator delete(void* p, std::size_t) noexcept { release(p); }
void operator delete[](void* p, std::size_t) noexcept { release(p); }
void operator delete(void* p, const std::nothrow_t&) noexcept { release(p); }
void operator delete[](void* p, const std::nothrow_t&) noexcept { release(p); }
void operator delete(void* p, std::align_val_t) noexcept { release(p); }
void operator delete[](void* p, std::align_val_t) noexcept { release(p); }
void operator delete(void* p, std::size_t, std::align_val_t) noexcept { release(p); }
void operator delete[](void* p, std::size_t, std::align_val_t) noexcept { release(p); }
void operator delete(void* p, std::align_val_t, const std::nothrow_t&) noexcept { release(p); }
void operator delete[](void* p, std::align_val_t, const std::nothrow_t&) noexcept { release(p); }

#else  // not macOS: the system enforces the limit (main.cpp), these are plain allocations

#include <cstdlib>

namespace eqx {
void set_heap_limit(unsigned long long) {}
bool reserve_heap(unsigned long long) { return true; }
void unreserve_heap(unsigned long long) {}
}  // namespace eqx

extern "C" {
void* dox_heap_malloc(std::size_t n) { return std::malloc(n); }
void* dox_heap_calloc(std::size_t count, std::size_t n) { return std::calloc(count, n); }
void* dox_heap_realloc(void* p, std::size_t n) { return std::realloc(p, n); }
void dox_heap_free(void* p) { std::free(p); }
}

#endif
