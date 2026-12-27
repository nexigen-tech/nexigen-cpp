// nexigen::logging — single private logger-config invariant unit (ADR 0113/0120).
//
// Private to src/logging translation units; never installed or included from
// a public header. All string/path bounds, throttle, rotation, poll, placement
// and transport-capacity rules for the four logger configs live here once and
// are shared by nested builders and validated JSON/settings factories.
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

[[nodiscard]] inline bool valid_required_text(std::string_view value, std::size_t max) noexcept {
    return !value.empty() && value.size() <= max && value.find('\0') == std::string_view::npos;
}

[[nodiscard]] inline bool valid_optional_text(std::string_view value, std::size_t max) noexcept {
    return value.size() <= max && value.find('\0') == std::string_view::npos;
}

[[nodiscard]] inline std::string_view throttle_error(const ThrottleConfig& cfg) noexcept {
    if (cfg.enabled() && (cfg.max_records_per_window() == 0ULL || cfg.window_ns() == 0ULL)) {
        return "throttle";
    }
    return {};
}

[[nodiscard]] inline bool valid_thread_spec(const nexigen::runtime::ThreadSpec& spec) noexcept {
    return spec.validate().has_value();
}

[[nodiscard]] inline std::string_view
file_logger_config_error(const ValidatedFileLoggerConfig& cfg) noexcept {
    if (!valid_required_text(cfg.base_dir(), kMaxDirectoryBytes)) {
        return "base_dir";
    }
    if (!valid_required_text(cfg.file_name(), kMaxFileNameBytes)) {
        return "file_name";
    }
    if (!valid_optional_text(cfg.app_name(), kMaxAppNameBytes)) {
        return "app_name";
    }
    if (const std::string_view throttle = throttle_error(cfg.throttle()); !throttle.empty()) {
        return throttle;
    }
    if (cfg.file().rotation().kind() == RotationSchedule::Custom &&
        cfg.file().rotation().custom_ns() == 0ULL) {
        return "rotation";
    }
    if (!valid_thread_spec(cfg.worker_thread())) {
        return "worker_thread";
    }
    return {};
}

[[nodiscard]] inline std::string_view
console_logger_config_error(const ValidatedConsoleLoggerConfig& cfg) noexcept {
    if (!valid_thread_spec(cfg.worker_thread())) {
        return "worker_thread";
    }
    return {};
}

[[nodiscard]] inline std::string_view
iceoryx2_transport_error(const ValidatedIceoryx2LoggerConfig& cfg) noexcept {
    if (!valid_required_text(cfg.service_name(), kMaxServiceNameBytes)) {
        return "service_name";
    }
    if (!com::run_scope_detail::env_scope_accepts_service(cfg.service_name())) {
        return "service_name";
    }
    if (cfg.app_id().empty()) {
        return "app_id";
    }
    if (cfg.max_subscribers() != kLogServiceMaxSubscribers) {
        return "max_subscribers";
    }
    if (cfg.history_size() != kLogServiceHistoryDepth) {
        return "history_size";
    }
    return {};
}

[[nodiscard]] inline std::string_view
iceoryx2_logger_config_error(const ValidatedIceoryx2LoggerConfig& cfg) noexcept {
    if (const std::string_view transport = iceoryx2_transport_error(cfg); !transport.empty()) {
        return transport;
    }
    if (!valid_thread_spec(cfg.worker_thread())) {
        return "worker_thread";
    }
    if (const std::string_view throttle = throttle_error(cfg.throttle()); !throttle.empty()) {
        return throttle;
    }
    return {};
}

[[nodiscard]] inline bool valid_log_level(core::LogLevel level) noexcept {
    return static_cast<std::uint8_t>(level) <= static_cast<std::uint8_t>(core::LogLevel::Off);
}

[[nodiscard]] inline std::string_view
log_daemon_config_error(const ValidatedLogDaemonConfig& cfg) noexcept {
    if (!valid_required_text(cfg.service_name(), kMaxServiceNameBytes)) {
        return "service_name";
    }
    if (!valid_required_text(cfg.log_directory(), kMaxDirectoryBytes) ||
        cfg.log_directory().front() != '/') {
        return "log_directory";
    }
    if (!valid_log_level(cfg.min_log_level_storage())) {
        return "min_log_level_storage";
    }
    if (!valid_thread_spec(cfg.main_thread())) {
        return "main_thread";
    }
    return {};
}

} // namespace nexigen::logging::config_validation
