#include "alloc_counter.hpp"

#include <atomic>
#include <cstdlib>
#include <new>

namespace {

std::atomic<bool> g_count_allocs{false};
std::atomic<std::size_t> g_alloc_count{0};
std::atomic<std::size_t> g_alloc_bytes{0};

void* allocateRaw(std::size_t size, std::size_t alignment) {
    if (g_count_allocs.load(std::memory_order_relaxed)) {
        g_alloc_count.fetch_add(1, std::memory_order_relaxed);
        g_alloc_bytes.fetch_add(size, std::memory_order_relaxed);
    }
    const std::size_t req = size == 0 ? 1 : size;
    void* ptr = nullptr;
    if (alignment == 0) {
        ptr = std::malloc(req);
    } else {
#if defined(_WIN32)
        ptr = _aligned_malloc(req, alignment);
#else
        const std::size_t valid_align = alignment < sizeof(void*) ? sizeof(void*) : alignment;
        if (posix_memalign(&ptr, valid_align, req) != 0) {
            ptr = nullptr;
        }
#endif
    }
    if (ptr == nullptr) {
        throw std::bad_alloc();
    }
    return ptr;
}

void deallocateRaw(void* ptr, [[maybe_unused]] std::size_t alignment) noexcept {
#if defined(_WIN32)
    if (alignment != 0) {
        _aligned_free(ptr);
        return;
    }
#endif
    std::free(ptr);
}

}  // namespace

namespace alpaca::bench {

void reset_alloc_counters() noexcept {
    g_alloc_count.store(0, std::memory_order_relaxed);
    g_alloc_bytes.store(0, std::memory_order_relaxed);
}

void set_alloc_counting(bool enabled) noexcept {
    g_count_allocs.store(enabled, std::memory_order_relaxed);
}

std::size_t alloc_count() noexcept {
    return g_alloc_count.load(std::memory_order_relaxed);
}

std::size_t alloc_bytes() noexcept {
    return g_alloc_bytes.load(std::memory_order_relaxed);
}

}  // namespace alpaca::bench

void* operator new(std::size_t size) {
    return allocateRaw(size, 0);
}

void* operator new[](std::size_t size) {
    return allocateRaw(size, 0);
}

void* operator new(std::size_t size, std::align_val_t alignment) {
    return allocateRaw(size, static_cast<std::size_t>(alignment));
}

void* operator new[](std::size_t size, std::align_val_t alignment) {
    return allocateRaw(size, static_cast<std::size_t>(alignment));
}

void operator delete(void* ptr) noexcept {
    deallocateRaw(ptr, 0);
}

void operator delete(void* ptr, std::size_t /*size*/) noexcept {
    deallocateRaw(ptr, 0);
}

void operator delete[](void* ptr) noexcept {
    deallocateRaw(ptr, 0);
}

void operator delete[](void* ptr, std::size_t /*size*/) noexcept {
    deallocateRaw(ptr, 0);
}

void operator delete(void* ptr, std::align_val_t alignment) noexcept {
    deallocateRaw(ptr, static_cast<std::size_t>(alignment));
}

void operator delete(void* ptr, std::size_t /*size*/, std::align_val_t alignment) noexcept {
    deallocateRaw(ptr, static_cast<std::size_t>(alignment));
}

void operator delete[](void* ptr, std::align_val_t alignment) noexcept {
    deallocateRaw(ptr, static_cast<std::size_t>(alignment));
}

void operator delete[](void* ptr, std::size_t /*size*/, std::align_val_t alignment) noexcept {
    deallocateRaw(ptr, static_cast<std::size_t>(alignment));
}
