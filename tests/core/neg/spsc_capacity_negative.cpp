// Negative-compile probe: SpscRingBuffer rejects a non-power-of-two capacity
// at compile time (spec core/spsc-ring-buffer "Rejecting a non-power-of-two
// capacity").
//
// DELIBERATELY NOT part of any build target: tests/CMakeLists.txt registers
// it through tests/core/negative_compile.sh, which runs the compiler and
// requires the build to FAIL with the buffer's static_assert diagnostic.
#include <cstdint>

#include <nexigen/runtime/spsc_ring_buffer.hpp>

// @scenario core/spsc-ring-buffer#Rejecting a non-power-of-two capacity
int main() {
    nexigen::runtime::SpscRingBuffer<std::uint64_t, 1000> queue{};
    static_cast<void>(queue);
    return 0;
}
