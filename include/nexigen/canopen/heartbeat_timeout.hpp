// nexigen::canopen — heartbeat timeout derived from the EDS producer time.
#pragma once

#include <cstdint>

#include <nexigen/canopen/eds_dictionary.hpp>

namespace nexigen::canopen {

/// @brief Heartbeat timeout for one dictionary.
///
/// Uses the `0x1017` producer-heartbeat default (`milliseconds * 3`) and falls
/// back to three seconds when the object is absent or carries no positive
/// default.
///
/// @param dictionary Bound dictionary.
/// @return Timeout in nanoseconds.
[[nodiscard]] std::uint64_t heartbeat_timeout_ns(const EdsDictionary& dictionary) noexcept;

} // namespace nexigen::canopen
