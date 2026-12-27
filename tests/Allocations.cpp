// Counts every allocation and release of the program, to prove that the audio thread makes none.
#include "TestTools.h"
#include <cstdlib>
#include <new>
#if defined(_MSC_VER)
#include <malloc.h>
#endif
namespace {
thread_local bool counting = false;
thread_local cyasmtest::Allocations counted;
void* taken(void* p) {
    if (!p)
        throw std::bad_alloc();
    if (counting)
        ++counted.made;
    return p;
}
bool given(void* p) noexcept {
    if (p && counting)
        ++counted.freed;
    return p != nullptr;
}
void* allocate(std::size_t size) {
    return taken(std::malloc(size ? size : 1));
}
void release(void* p) noexcept {
    if (given(p))
        std::free(p);
}
void* allocate(std::size_t size, std::align_val_t alignment) {
#if defined(_MSC_VER)
    return taken(_aligned_malloc(size ? size : 1, std::size_t(alignment)));
#else
    void* p = nullptr;
    return taken(posix_memalign(&p, std::size_t(alignment), size ? size : 1) ? nullptr : p);
#endif
}
void releaseAligned(void* p) noexcept {
    if (!given(p))
        return;
#if defined(_MSC_VER)
    _aligned_free(p);
#else
    std::free(p);
#endif
}
} // namespace
void* operator new(std::size_t n) {
    return allocate(n);
}
void* operator new[](std::size_t n) {
    return allocate(n);
}
void* operator new(std::size_t n, std::align_val_t a) {
    return allocate(n, a);
}
void* operator new[](std::size_t n, std::align_val_t a) {
    return allocate(n, a);
}
void operator delete(void* p) noexcept {
    release(p);
}
void operator delete[](void* p) noexcept {
    release(p);
}
void operator delete(void* p, std::size_t) noexcept {
    release(p);
}
void operator delete[](void* p, std::size_t) noexcept {
    release(p);
}
void operator delete(void* p, std::align_val_t) noexcept {
    releaseAligned(p);
}
void operator delete[](void* p, std::align_val_t) noexcept {
    releaseAligned(p);
}
void operator delete(void* p, std::size_t, std::align_val_t) noexcept {
    releaseAligned(p);
}
void operator delete[](void* p, std::size_t, std::align_val_t) noexcept {
    releaseAligned(p);
}
cyasmtest::Allocations cyasmtest::allocationsOf(const std::function<void()>& call) {
    counted = {};
    counting = true;
    try {
        call();
    } catch (...) {
        counting = false;
        throw;
    }
    counting = false;
    return counted;
}
