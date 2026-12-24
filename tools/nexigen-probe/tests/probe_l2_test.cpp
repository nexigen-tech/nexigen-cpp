// L2 test executable entry with allocation-trap operator new.
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <new>

#include "probe_test_support.hpp"

namespace probe_test {
std::atomic<bool> g_alloc_trap{false};
std::atomic<int> g_alloc_count{0};
} // namespace probe_test

using probe_test::g_alloc_count;
using probe_test::g_alloc_trap;

void* operator new(std::size_t size) {
    if (g_alloc_trap.load(std::memory_order_relaxed)) {
        g_alloc_count.fetch_add(1, std::memory_order_relaxed);
    }
    void* pointer = std::malloc(size == 0 ? 1 : size);
    if (pointer == nullptr) std::abort();
    return pointer;
}
void* operator new[](std::size_t size) {
    if (g_alloc_trap.load(std::memory_order_relaxed)) {
        g_alloc_count.fetch_add(1, std::memory_order_relaxed);
    }
    void* pointer = std::malloc(size == 0 ? 1 : size);
    if (pointer == nullptr) std::abort();
    return pointer;
}
void operator delete(void* pointer) noexcept {
    std::free(pointer);
}
void operator delete[](void* pointer) noexcept {
    std::free(pointer);
}
void operator delete(void* pointer, std::size_t) noexcept {
    std::free(pointer);
}
void operator delete[](void* pointer, std::size_t) noexcept {
    std::free(pointer);
}
void* operator new(std::size_t size, std::align_val_t alignment) {
    if (g_alloc_trap.load(std::memory_order_relaxed)) {
        g_alloc_count.fetch_add(1, std::memory_order_relaxed);
    }
    const std::size_t align = static_cast<std::size_t>(alignment);
    const std::size_t actual = size == 0 ? 1 : size;
    void* pointer = nullptr;
    if (::posix_memalign(&pointer, align < sizeof(void*) ? sizeof(void*) : align, actual) != 0) {
        std::abort();
    }
    return pointer;
}
void* operator new[](std::size_t size, std::align_val_t alignment) {
    return ::operator new(size, alignment);
}
void operator delete(void* pointer, std::align_val_t) noexcept {
    std::free(pointer);
}
void operator delete[](void* pointer, std::align_val_t) noexcept {
    std::free(pointer);
}
void operator delete(void* pointer, std::size_t, std::align_val_t) noexcept {
    std::free(pointer);
}
void operator delete[](void* pointer, std::size_t, std::align_val_t) noexcept {
    std::free(pointer);
}

namespace probe_test {
void run_l2_runtime_tests();
void run_l2_collector_tests();
} // namespace probe_test

int main() {
    probe_test::run_l2_runtime_tests();
    probe_test::run_l2_collector_tests();
    if (probe_test::failures != 0) {
        std::fprintf(stderr, "%d checks failed\n", probe_test::failures);
        return 1;
    }
    std::printf("nexigen_probe_l2_tests: all checks passed\n");
    return 0;
}
