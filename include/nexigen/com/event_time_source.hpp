// nexigen::com — event-system host clock and epoch helpers.
#pragma once

#include <cstdint>

#include <nexigen/com/pubsub/error.hpp>

namespace nexigen::com::detail {

/// @brief Read host `CLOCK_MONOTONIC_RAW` nanoseconds.
/// @return Current nanoseconds, or `Error::Unknown` when the clock read fails.
/// @note Defined in `src/com/event_time_source.cpp`.
[[nodiscard]] Result<std::uint64_t> event_now_ns() noexcept;

/// @brief Generate a nonzero process-unique producer epoch.
/// @return Epoch value suitable for `EventHeader::producer_epoch`.
/// @note Defined in `src/com/event_time_source.cpp`.
[[nodiscard]] std::uint64_t make_event_epoch() noexcept;

/// @brief Allocate a process-unique event-consumer-set identifier.
/// @return Monotonic identifier used in the private wake service name.
/// @note Defined in `src/com/event_time_source.cpp`.
[[nodiscard]] std::uint64_t next_event_set_id() noexcept;

} // namespace nexigen::com::detail
