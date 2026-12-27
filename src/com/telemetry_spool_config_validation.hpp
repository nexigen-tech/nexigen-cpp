// nexigen::com — single private spool-config invariant unit (ADR 0118).
//
// Private to src/com translation units; never installed or included from a
// public header. Path, byte-budget and worker-thread rules live here once and
// are shared by make_validated_telemetry_spool_config() and legacy
// TelemetrySpoolConfig::validate(). Field tokens and precedence preserve
// pre-change validation behavior.
#pragma once

#include <cstdint>
#include <string_view>

#include <nexigen/com/telemetry_spool_config.hpp>
#include <nexigen/core/result.hpp>

namespace nexigen::com::spool_config_validation {

/// @brief Minimum possible spool size: the file header plus one record header.
inline constexpr std::uint64_t kMinimumSpoolBytes = 128U;

/// @brief First spool config rule failure, or empty when valid.
///
/// Order follows `TelemetrySpoolConfig` member order: non-empty path, budget at
/// least `kMinimumSpoolBytes`, then valid worker `ThreadSpec`.
[[nodiscard]] inline std::string_view spool_config_error(const TelemetrySpoolConfig& cfg) noexcept {
    if (cfg.path.empty()) {
        return "path";
    }
    if (cfg.max_bytes < kMinimumSpoolBytes) {
        return "max_bytes";
    }
    if (!cfg.worker_thread.validate().has_value()) {
        return "worker_thread";
    }
    return {};
}

namespace detail {

[[nodiscard]] inline core::Status status_of(std::string_view reason,
                                            std::string_view* failure_field) noexcept {
    if (reason.empty()) {
        return {};
    }
    if (failure_field != nullptr) {
        *failure_field = reason;
    }
    return std::unexpected(core::ErrorCode::InvalidArgument);
}

} // namespace detail

/// @brief Spool config status using the shared invariant unit.
[[nodiscard]] inline core::Status
spool_config_status(const TelemetrySpoolConfig& cfg,
                    std::string_view* failure_field = nullptr) noexcept {
    return detail::status_of(spool_config_error(cfg), failure_field);
}

} // namespace nexigen::com::spool_config_validation
