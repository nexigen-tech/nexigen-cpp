// nexigen::tools::probe — cache-line-separated SPSC ring control block.
#pragma once

#include <atomic>
#include <cstdint>

namespace nexigen::tools::probe {

/// @brief Four atomics each on its own cache line (256 bytes total).
struct alignas(64) SampleRingControl {
    alignas(64) std::atomic<std::uint64_t> head{0};     ///< Consumer-published read index.
    alignas(64) std::atomic<std::uint64_t> tail{0};     ///< Producer-owned write index.
    alignas(64) std::atomic<std::uint64_t> dropped{0};  ///< Relaxed dropped-sample count.
    alignas(64) std::atomic<std::uint64_t> produced{0}; ///< Relaxed produced-sample count.
};

static_assert(sizeof(SampleRingControl) == 256, "SampleRingControl must stay 4 x 64 bytes");
static_assert(alignof(SampleRingControl) == 64, "SampleRingControl must be cache-line aligned");

} // namespace nexigen::tools::probe
