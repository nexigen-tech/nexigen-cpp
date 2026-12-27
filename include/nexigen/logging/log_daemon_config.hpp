// nexigen::logging — construction-time configuration for LogDaemon
// (change add-log-daemon; spec logging/log-daemon; design D8).
#pragma once

#include <cstdint>
#include <format>
#include <string>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/com/pubsub/service_naming.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/core/settings_diagnostic.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/core/log_level.hpp>

namespace nexigen::logging {

/// @brief Immutable validated daemon configuration (ADR 0113).
///
/// Constructible through the nested `Builder`, static validated `from_json` or
/// `parse_log_daemon_config()` (the former raw `LogDaemonConfig` DTO is removed,
/// ADR 0120). Validation runs before any node, subscriber or thread is created;
/// fields are private behind read-only accessors.
///
/// @note Spec `logging/validated-config`, requirement "Logger configurations
///       are created as immutable validated values".
class ValidatedLogDaemonConfig {
public:
    /// @brief Fluent staged construction of an immutable daemon configuration.
    class Builder {
    public:
        Builder() = default;

        Builder& set_service_name(std::string value) noexcept;
        Builder& set_log_directory(std::string value) noexcept;
        Builder& set_max_file_size_mb(std::uint64_t value) noexcept;
        Builder& set_max_archive_files(std::uint32_t value) noexcept;
        Builder& set_min_log_level_storage(core::LogLevel value) noexcept;
        Builder& set_batch_flush_interval_ms(std::uint32_t value) noexcept;
        Builder& set_main_thread(nexigen::runtime::ThreadSpec value) noexcept;
        [[nodiscard]] core::Result<ValidatedLogDaemonConfig>
        build(std::string_view* failure_field = nullptr) const noexcept;

    private:
        std::string service_name_{com::run_scoped_service("Log", "Nexigen/Log/nexigen")};
        std::string log_directory_{"/var/log/nexigen"};
        std::uint64_t max_file_size_mb_{20};
        std::uint32_t max_archive_files_{5};
        core::LogLevel min_log_level_storage_{core::LogLevel::Warning};
        std::uint32_t batch_flush_interval_ms_{500};
        nexigen::runtime::ThreadSpec main_thread_{};

        friend class ValidatedLogDaemonConfig;
    };

    ValidatedLogDaemonConfig(const ValidatedLogDaemonConfig&) = default;
    ValidatedLogDaemonConfig& operator=(const ValidatedLogDaemonConfig&) = default;
    ValidatedLogDaemonConfig(ValidatedLogDaemonConfig&&) noexcept = default;
    ValidatedLogDaemonConfig& operator=(ValidatedLogDaemonConfig&&) noexcept = default;

    /// @brief Parse and validate a daemon configuration from JSON (cold path).
    [[nodiscard]] static core::Result<ValidatedLogDaemonConfig>
    from_json(const nlohmann::json& j, std::string_view* failure_field = nullptr) noexcept;

    /// @brief Validated pub/sub service name (1..511 bytes, no NUL).
    [[nodiscard]] std::string_view service_name() const noexcept { return service_name_; }
    /// @brief Validated absolute output directory root (1..511 bytes, no NUL).
    [[nodiscard]] std::string_view log_directory() const noexcept { return log_directory_; }
    /// @brief Validated size-rotation threshold in megabytes; `0` disables.
    [[nodiscard]] std::uint64_t max_file_size_mb() const noexcept { return max_file_size_mb_; }
    /// @brief Validated retained archive count; `0` means unlimited.
    [[nodiscard]] std::uint32_t max_archive_files() const noexcept { return max_archive_files_; }
    /// @brief Validated persistence severity threshold.
    [[nodiscard]] core::LogLevel min_log_level_storage() const noexcept {
        return min_log_level_storage_;
    }
    /// @brief Validated batch flush interval in milliseconds.
    [[nodiscard]] std::uint32_t batch_flush_interval_ms() const noexcept {
        return batch_flush_interval_ms_;
    }
    /// @brief Validated main-thread specification.
    [[nodiscard]] const nexigen::runtime::ThreadSpec& main_thread() const noexcept {
        return main_thread_;
    }

    /// @brief Cold-path diagnostic rendering of every validated field.
    ///
    /// @return The same field order and spelling as the historical daemon config.
    /// @note Project mandate 9; the body lives in `log_daemon_config.cpp`.
    [[nodiscard]] std::string to_string() const;

private:
    ValidatedLogDaemonConfig() noexcept = default;

    std::string service_name_;
    std::string log_directory_;
    std::uint64_t max_file_size_mb_{0};
    std::uint32_t max_archive_files_{0};
    core::LogLevel min_log_level_storage_{core::LogLevel::Warning};
    std::uint32_t batch_flush_interval_ms_{0};
    nexigen::runtime::ThreadSpec main_thread_;

    friend class Builder;
};

/// @brief Free `to_string` entry point for the validated daemon config.
///
/// @param cfg Validated config to render.
/// @return Exactly `cfg.to_string()`.
[[nodiscard]] inline std::string to_string(const ValidatedLogDaemonConfig& cfg) {
    return cfg.to_string();
}

/// @brief Strict parsed daemon configuration with field diagnostic.
[[nodiscard]] core::Result<ValidatedLogDaemonConfig>
parse_log_daemon_config(const nlohmann::json& j, core::SettingsDiagnostic* why = nullptr) noexcept;

/// @brief Write the validated daemon configuration as JSON (cold path).
void to_json(nlohmann::json& j, const ValidatedLogDaemonConfig& cfg);

} // namespace nexigen::logging
