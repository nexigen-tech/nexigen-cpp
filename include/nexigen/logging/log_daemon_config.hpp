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

/// @brief `LogDaemon` construction-time configuration.
///
/// Validated at startup: invalid values are rejected before the subscriber or the
/// worker thread is created, so a typo never leaves a half-initialized daemon.
/// After construction the daemon owns the values and no producer process ever
/// reads them.
///
/// @note Spec `logging/log-daemon`, requirement "LogDaemon configuration".
struct LogDaemonConfig {
    /// @brief Pub/sub service to subscribe to (at most 511 bytes).
    ///
    /// Run-scoped (`Nexigen/<run_id>/Log`) when `NEXIGEN_RUN_ID` is set, else the
    /// historical default below.
    std::string service_name{com::run_scoped_service("Log", "Nexigen/Log/nexigen")};
    /// @brief Absolute root of the output tree (at most 511 bytes).
    std::string log_directory{"/var/log/nexigen"};
    /// @brief Size-based rotation threshold in megabytes; `0` disables size rotation.
    std::uint64_t max_file_size_mb{20};
    /// @brief Number of rotated archive files kept after the active one.
    std::uint32_t max_archive_files{5};
    /// @brief Severity threshold for records persisted to disk.
    core::LogLevel min_log_level_storage{core::LogLevel::Warning};
    /// @brief Buffer flush timer interval in milliseconds.
    std::uint32_t batch_flush_interval_ms{500};
    /// @brief Canonical main-thread specification; empty inherits placement.
    nexigen::runtime::ThreadSpec main_thread{};

    /// @brief Cold-path diagnostic rendering of every configuration field.
    ///
    /// @return Text containing the service, directory, size/archive limits, storage
    ///         level, flush interval and main-thread spec.
    /// @note Project mandate 9 (`to_string` on every public value type); the
    ///       body lives in `log_daemon_config.cpp`.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free `to_string` entry point for the daemon config (mandate 9).
///
/// @param cfg Config to render.
/// @return Exactly `cfg.to_string()`.
/// @note Project mandate 9; ADL-friendly mirror of the member function.
[[nodiscard]] inline std::string to_string(const LogDaemonConfig& cfg) {
    return cfg.to_string();
}

/// @brief Immutable validated daemon configuration (ADR 0113).
///
/// Constructible only through `make_validated_log_daemon_config()`.
/// Validation runs before any node, subscriber or thread is created; fields
/// are private behind read-only accessors.
///
/// @note Spec `logging/validated-config`, requirement "Logger configurations
///       are created as immutable validated values".
class ValidatedLogDaemonConfig {
public:
    ValidatedLogDaemonConfig(const ValidatedLogDaemonConfig&) = default;
    ValidatedLogDaemonConfig& operator=(const ValidatedLogDaemonConfig&) = default;
    ValidatedLogDaemonConfig(ValidatedLogDaemonConfig&&) noexcept = default;
    ValidatedLogDaemonConfig& operator=(ValidatedLogDaemonConfig&&) noexcept = default;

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
    /// @return The same field order and spelling as `LogDaemonConfig::to_string()`.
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

    friend core::Result<ValidatedLogDaemonConfig>
    make_validated_log_daemon_config(const LogDaemonConfig&, std::string_view*) noexcept;
};

/// @brief Free `to_string` entry point for the validated daemon config.
///
/// @param cfg Validated config to render.
/// @return Exactly `cfg.to_string()`.
[[nodiscard]] inline std::string to_string(const ValidatedLogDaemonConfig& cfg) {
    return cfg.to_string();
}

/// @brief Validate a raw daemon config into an immutable value.
///
/// @param cfg Raw construction DTO to validate.
/// @param failure_field Optional sink receiving the offending field token on
///        failure (`service_name`, `log_directory`, `min_log_level_storage` or
///        `main_thread`).
/// @return The immutable validated config, or `ErrorCode::InvalidArgument`.
/// @note Cold path only.
[[nodiscard]] core::Result<ValidatedLogDaemonConfig>
make_validated_log_daemon_config(const LogDaemonConfig& cfg,
                                 std::string_view* failure_field = nullptr) noexcept;

/// @brief Cold-path JSON writer for the daemon configuration.
///
/// @param j Destination JSON object; overwritten with the config's field map.
/// @param cfg Config to serialize.
/// @note Project mandate 10; the body lives in `log_daemon_config.cpp`.
/// @note Spec `logging/log-daemon`, requirement "LogDaemon configuration".
void to_json(nlohmann::json& j, const LogDaemonConfig& cfg);

/// @brief Strict document-level parser that reports the offending field.
///
/// Builds into a local copy and assigns `out` only when every present known
/// field validates. A wrong-typed string, an out-of-range unsigned value, an
/// unknown `min_log_level_storage`, a malformed `bg_cpu_affinity` array, or a
/// malformed `main_thread` spec rejects the whole document and leaves `out`
/// unchanged. Unknown keys and non-object documents are ignored. The call never
/// throws under `JSON_NOEXCEPTION=1`.
///
/// @param j Source JSON document.
/// @param out Destination config, replaced only when the whole document is valid.
/// @param why Optional diagnostic sink; on rejection it receives
///        `{SettingsSource::Local, <field>, <message>}`. Left untouched on success.
/// @return Empty `core::Status` when the document parsed (or was ignored as a
///         non-object); `ErrorCode::InvalidArgument` otherwise.
/// @note Spec `logging/config-json`, requirement
///       "Log daemon configuration JSON is strict"; spec `logging/log-daemon`,
///       requirement "LogDaemon configuration".
[[nodiscard]] core::Status
parse_log_daemon_config(const nlohmann::json& j, LogDaemonConfig& out,
                        core::SettingsDiagnostic* why = nullptr) noexcept;

/// @brief ADL JSON reader: a thin strict wrapper over the parser.
///
/// A malformed known field leaves `out` unchanged; unknown keys and non-object
/// documents are ignored. The status channel is available through
/// `parse_log_daemon_config` for callers that must report the offending field.
///
/// @param j Source JSON object.
/// @param out Destination config, replaced only when the whole document is valid.
/// @note Project mandate 10; non-throwing under `JSON_NOEXCEPTION=1`.
/// @note Spec `logging/config-json`, requirement
///       "Log daemon configuration JSON is strict".
void from_json(const nlohmann::json& j, LogDaemonConfig& out) noexcept;

} // namespace nexigen::logging
