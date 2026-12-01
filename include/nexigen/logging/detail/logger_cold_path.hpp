// nexigen::logging — shared cold-path helpers for the async loggers' settings
// mapping, validation and diagnostics (change dedupe-logging-cold-path, design
// D1-D3).
//
// ConsoleLogger, FileLogger and Iceoryx2Logger each carried the same
// settings→config prefix, the same canonical worker-thread rule, the same
// throttle validation and the same capacity-check-plus-apply sequence. This
// header holds those helpers once so a cross-cutting fix lands in one place.
//
// Everything here is internal (`detail`) and cold path only: initialization,
// validation and `to_string()`. Nothing here touches a producer hot path or the
// worker drain loop.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

#include <nexigen/core/log_level.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/core/thread_management.hpp>
#include <nexigen/logging/settings.hpp>
#include <nexigen/logging/spam_protection_config.hpp>
#include <nexigen/logging/throttle_config.hpp>

namespace nexigen::logging::detail {

/// @brief Copy the settings fields shared by every logger config.
///
/// Writes `initial_log_level`, `worker_poll_interval_us` and `spam_protection`
/// from the merged settings into the destination config's scalar fields. The
/// canonical worker-thread rule is intentionally separate
/// (`apply_canonical_worker_thread`) because `FileLoggerConfig` copies its
/// `worker_thread` directly instead.
///
/// @param settings Merged settings produced by `load_logging_settings`.
/// @param level Destination initial threshold.
/// @param poll_interval_us Destination worker idle-poll ceiling.
/// @param spam_protection Destination anti-spam policy.
/// @note Cold path only; three plain field copies.
inline void apply_common_settings(const Settings& settings, core::LogLevel& level,
                                  std::uint32_t& poll_interval_us,
                                  SpamProtectionConfig& spam_protection) noexcept {
    level = settings.options.initial_log_level;
    poll_interval_us = settings.options.worker_poll_interval_us;
    spam_protection = settings.options.spam_protection;
}

/// @brief Apply the canonical worker-thread rule shared by console and iceoryx2.
///
/// Inherits the merged `worker_thread` only when the settings carried an
/// explicit canonical spec (`worker_thread_set`); without an explicit CPU set
/// (`worker_cpus_set`) the inherited affinity is cleared so the OS places the
/// worker thread. A missing spec leaves `worker_thread` untouched (its default).
///
/// @param settings Merged settings produced by `load_logging_settings`.
/// @param worker_thread Destination worker thread spec.
/// @note Cold path only. `FileLoggerConfig` does not use this rule.
inline void apply_canonical_worker_thread(const Settings& settings,
                                          core::ThreadSpec& worker_thread) noexcept {
    if (settings.worker_thread_set) {
        worker_thread = settings.options.worker_thread;
        if (!settings.worker_cpus_set) {
            worker_thread.set_cpus(core::CpuSet{});
        }
    }
}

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
    if (cfg.enabled &&
        (cfg.max_records_per_window == 0ULL || cfg.window_ns == 0ULL)) {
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
