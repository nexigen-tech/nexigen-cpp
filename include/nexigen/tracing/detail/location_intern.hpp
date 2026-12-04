// nexigen::tracing — cold-path loss accounting for location interning.
#pragma once

#include <atomic>
#include <cstdint>

namespace nexigen::tracing::detail {

/// @brief Process-wide count of locations dropped by the interning table.
///
/// `LocationIntern` restores deserialized `file`/`function` strings into a
/// fixed 64-slot table; a name that arrives when the table is full is dropped.
/// This counter makes that overflow observable. Relaxed only: it is a
/// diagnostic lifetime total, read by tests and tooling, never on a hot path.
inline std::atomic<std::uint64_t> location_drop_count{0};

/// @brief Current intern-table overflow drop count.
///
/// @return The process-wide total, read with relaxed ordering.
[[nodiscard]] inline std::uint64_t location_drops() noexcept {
    return location_drop_count.load(std::memory_order_relaxed);
}

} // namespace nexigen::tracing::detail
