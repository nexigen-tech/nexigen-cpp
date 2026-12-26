// nexigen::logging — shared cold-path helpers for the async loggers' settings
// mapping, validation and diagnostics (change dedupe-logging-cold-path, design
// D1-D3).
//
// ConsoleLogger, FileLogger and Iceoryx2Logger each carried the same
// settings→config prefix, the same background-pool rule, the same
// throttle validation and the same capacity-check-plus-apply sequence. This
// header holds those helpers once so a cross-cutting fix lands in one place.
//
// Everything here is internal (`detail`) and cold path only: initialization,
// validation and `to_string()`. Nothing here touches a producer hot path or the
// worker drain loop. Placement is resolved by callers into the canonical
// `worker_thread` `ThreadSpec`; no background-pool fallback lives here.
#pragma once

#include <cstddef>
#include <string_view>

#include <nexigen/core/result.hpp>
#include <nexigen/logging/settings.hpp>
#include <nexigen/logging/throttle_config.hpp>

namespace nexigen::logging::detail {

/// @brief Name the first invalid throttle field, or return an empty view.
///
/// A throttle enabled with a zero record budget or a zero window is incoherent
/// and rejected by the loggers' `config_error`. Shared by `FileLogger` and
/// `Iceoryx2Logger`.
///
/// @param cfg Throttle policy to check.
/// @return `"throttle"` when the policy is enabled but a quota is zero,
///         otherwise an empty view.
/// @note Cold path only.
[[nodiscard]] inline std::string_view throttle_error(const ThrottleConfig& cfg) noexcept {
    if (cfg.enabled && (cfg.max_records_per_window == 0ULL || cfg.window_ns == 0ULL)) {
        return "throttle";
    }
    return {};
}

/// @brief Run the shared settings→config sequence: capacity check then apply.
///
/// Folds `check_capacity<...>` and `apply_to(settings, out)` (found by ADL on
/// `Config`) so every logger's `initialize(const Settings&)` overload is a
/// three-step body. The compile-time capacities come from the logger's own
/// template parameters.
///
/// @tparam ShardCapacity Compile-time shard ring capacity of the target logger.
/// @tparam MaxThreads Compile-time producer slot count of the target logger.
/// @tparam MessageCapacity Compile-time inline message capacity of the target logger.
/// @tparam Config Concrete logger config type with an ADL `apply_to`.
/// @param settings Merged settings produced by `load_logging_settings`.
/// @param out Destination config, overwritten by `apply_to` on success.
/// @return `core::ErrorCode::InvalidArgument` from the capacity check or the
///         config's `apply_to`, otherwise an empty status.
/// @note Cold path only.
template <std::size_t ShardCapacity, std::size_t MaxThreads, std::size_t MessageCapacity,
          class Config>
[[nodiscard]] core::Status map_settings(const Settings& settings, Config& out) noexcept {
    const core::Status capacity =
        check_capacity<ShardCapacity, MaxThreads, MessageCapacity>(settings);
    if (!capacity) {
        return capacity;
    }
    return apply_to(settings, out);
}

} // namespace nexigen::logging::detail
