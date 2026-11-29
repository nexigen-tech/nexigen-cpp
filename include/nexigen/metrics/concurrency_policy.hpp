// nexigen::metrics — compatibility surface for the concurrency policy.
//
// The enum moved to `nexigen::core` so logging can request a MultiThreaded
// instrument without including a metrics header. Existing
// `metrics::ConcurrencyPolicy` spellings remain valid through this alias.
#pragma once

#include <nexigen/core/concurrency_policy.hpp>

namespace nexigen::metrics {

/// @brief Metrics-facing alias for `core::ConcurrencyPolicy`.
using core::ConcurrencyPolicy;

/// @brief Advertise the core vocabulary helpers in the metrics namespace.
using core::from_json;
using core::from_string;
using core::to_json;
using core::to_string;

} // namespace nexigen::metrics
