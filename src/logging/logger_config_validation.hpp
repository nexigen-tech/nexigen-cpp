// nexigen::logging — single private logger-config invariant unit (ADR 0113).
//
// Private to src/logging translation units; never installed or included from
// a public header. All string/path bounds, throttle, rotation, poll, placement
// and transport-capacity rules for the four logger configs live here once and
// are shared by the make_validated_*_config factories and legacy compatibility
// wrappers. Field names and precedence preserve the pre-validation behavior.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

#include <nexigen/com/pubsub/run_scope.hpp>
#include <nexigen/core/log_level.hpp>
#include <nexigen/logging/console_logger.hpp>
#include <nexigen/logging/file_logger.hpp>
#include <nexigen/logging/iceoryx2_logger.hpp>
#include <nexigen/logging/log_daemon_config.hpp>
#include <nexigen/runtime/thread_management.hpp>

namespace nexigen::logging::config_validation {

inline constexpr std::size_t kMaxAppNameBytes = 63U;
inline constexpr std::size_t kMaxFileNameBytes = 63U;
inline constexpr std::size_t kMaxDirectoryBytes = 511U;
inline constexpr std::size_t kMaxServiceNameBytes = 511U;

/// @brief Required non-empty bounded text without embedded NUL.
[[nodiscard]] inline bool valid_required_text(std::string_view value, std::size_t max) noexcept {
    return !value.empty() && value.size() <= max && value.find('\0') == std::string_view::npos;
}

/// @brief Optional bounded text without embedded NUL (emptiness allowed).
[[nodiscard]] inline bool valid_optional_text(std::string_view value, std::size_t max) noexcept {
    return value.size() <= max && value.find('\0') == std::string_view::npos;
}

/// @brief Name the first invalid throttle policy, or return an empty view.
[[nodiscard]] inline std::string_view throttle_error(const ThrottleConfig& cfg) noexcept {
    if (cfg.enabled && (cfg.max_records_per_window == 0ULL || cfg.window_ns == 0ULL)) {
        return "throttle";
    }
    return {};
}

/// @brief Whether a canonical `ThreadSpec` passes full attribute validation.
[[nodiscard]] inline bool valid_thread_spec(const nexigen::runtime::ThreadSpec& spec) noexcept {
    return spec.validate().has_value();
}

/// @brief First invalid file logger config field, or empty when valid.
[[nodiscard]] inline std::string_view
file_logger_config_error(const FileLoggerConfig& cfg) noexcept {
    if (!valid_required_text(cfg.base_dir, kMaxDirectoryBytes)) {
        return "base_dir";
    }
    if (!valid_required_text(cfg.file_name, kMaxFileNameBytes)) {
        return "file_name";
    }
    if (!valid_optional_text(cfg.app_name, kMaxAppNameBytes)) {
        return "app_name";
    }
    if (const std::string_view throttle = throttle_error(cfg.throttle); !throttle.empty()) {
        return throttle;
    }
    if (cfg.file.rotation.kind == RotationSchedule::Custom && cfg.file.rotation.custom_ns == 0ULL) {
        return "rotation";
    }
    if (!valid_thread_spec(cfg.worker_thread)) {
        return "worker_thread";
    }
    return {};
}

/// @brief First invalid console logger config field, or empty when valid.
[[nodiscard]] inline std::string_view
console_logger_config_error(const ConsoleLoggerConfig& cfg) noexcept {
    if (!valid_thread_spec(cfg.worker_thread)) {
        return "worker_thread";
    }
    return {};
}

/// @brief First invalid iceoryx2 transport field (excluding throttle/worker).
[[nodiscard]] inline std::string_view
iceoryx2_transport_error(const Iceoryx2LoggerConfig& cfg) noexcept {
    if (!valid_required_text(cfg.service_name, kMaxServiceNameBytes)) {
        return "service_name";
    }
    if (!com::run_scope_detail::env_scope_accepts_service(cfg.service_name)) {
        return "service_name";
    }
    if (cfg.app_id.empty()) {
        return "app_id";
    }
    if (cfg.max_subscribers != kLogServiceMaxSubscribers) {
        return "max_subscribers";
    }
    if (cfg.history_size != kLogServiceHistoryDepth) {
        return "history_size";
    }
    return {};
}

/// @brief First invalid iceoryx2 logger config field, or empty when valid.
[[nodiscard]] inline std::string_view
iceoryx2_logger_config_error(const Iceoryx2LoggerConfig& cfg) noexcept {
    if (const std::string_view transport = iceoryx2_transport_error(cfg); !transport.empty()) {
        return transport;
    }
    if (!valid_thread_spec(cfg.worker_thread)) {
        return "worker_thread";
    }
    if (const std::string_view throttle = throttle_error(cfg.throttle); !throttle.empty()) {
        return throttle;
    }
    return {};
}

/// @brief Whether an iceoryx2 config passes the historical `validate()` rules.
///
/// Keeps the compatibility member `Iceoryx2LoggerConfig::validate()`
/// behavior: transport identity/capacities and worker spec, without the
/// throttle rule that applies only at logger startup.
[[nodiscard]] inline bool iceoryx2_config_valid(const Iceoryx2LoggerConfig& cfg) noexcept {
    return iceoryx2_transport_error(cfg).empty() && valid_thread_spec(cfg.worker_thread);
}

/// @brief Whether a storage level enumerator is in the canonical range.
[[nodiscard]] inline bool valid_log_level(core::LogLevel level) noexcept {
    return static_cast<std::uint8_t>(level) <= static_cast<std::uint8_t>(core::LogLevel::Off);
}

/// @brief First invalid daemon config field, or empty when valid.
[[nodiscard]] inline std::string_view log_daemon_config_error(const LogDaemonConfig& cfg) noexcept {
    if (!valid_required_text(cfg.service_name, kMaxServiceNameBytes)) {
        return "service_name";
    }
    if (!valid_required_text(cfg.log_directory, kMaxDirectoryBytes) ||
        cfg.log_directory.front() != '/') {
        return "log_directory";
    }
    if (!valid_log_level(cfg.min_log_level_storage)) {
        return "min_log_level_storage";
    }
    if (!valid_thread_spec(cfg.main_thread)) {
        return "main_thread";
    }
    return {};
}

} // namespace nexigen::logging::config_validation
