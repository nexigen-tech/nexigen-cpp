// nexigen::logging — cold-path diagnostics and JSON serialization for
// LogDaemonConfig (spec logging/log-daemon, logging/config-json; change
// strict-log-daemon-config; ADR 0112).
//
// Strictly non-throwing under `JSON_NOEXCEPTION=1`: the object is parsed into a
// local and assigned only when every known field validates.
// nlohmann/json headers trigger -Wnull-dereference under -O3 (pre-existing
// upstream issue). Suppress for this TU only — the JSON code is cold-path.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnull-dereference"
#include <nlohmann/json.hpp>
#include <nexigen/logging/detail/config_json.hpp>
#pragma GCC diagnostic pop

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

#include <nexigen/runtime/affinity.hpp>
#include <nexigen/core/json_field.hpp>
#include <nexigen/core/log_level.hpp>
#include <nexigen/core/settings_diagnostic.hpp>
#include <nexigen/logging/log_daemon_config.hpp>
#include <nexigen/runtime/thread_management_json.hpp>

#include "generated/json_schema_validation.hpp"
#include "logger_config_validation.hpp"

namespace nexigen::logging {

core::Result<ValidatedLogDaemonConfig>
make_validated_log_daemon_config(const LogDaemonConfig& cfg,
                                 std::string_view* failure_field) noexcept {
    if (const std::string_view reason = config_validation::log_daemon_config_error(cfg);
        !reason.empty()) {
        if (failure_field != nullptr) {
            *failure_field = reason;
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    ValidatedLogDaemonConfig out;
    out.service_name_ = cfg.service_name;
    out.log_directory_ = cfg.log_directory;
    out.max_file_size_mb_ = cfg.max_file_size_mb;
    out.max_archive_files_ = cfg.max_archive_files;
    out.min_log_level_storage_ = cfg.min_log_level_storage;
    out.batch_flush_interval_ms_ = cfg.batch_flush_interval_ms;
    out.main_thread_ = cfg.main_thread;
    return out;
}

std::string ValidatedLogDaemonConfig::to_string() const {
    std::string out = "LogDaemonConfig(service=" + service_name_;
    out += ", log_dir=" + log_directory_;
    out += ", max_file_mb=" + std::to_string(max_file_size_mb_);
    out += ", max_archives=" + std::to_string(max_archive_files_);
    out += ", min_level=" + std::string(core::to_string(min_log_level_storage_));
    out += ", flush_interval_ms=" + std::to_string(batch_flush_interval_ms_);
    out += ", main_thread=" + main_thread_.to_string() + ")";
    return out;
}

namespace {

/// @brief Record one rejected field and return the parser's failure status.
///
/// @param why Optional diagnostic sink; untouched when null.
/// @param field Offending JSON field name.
/// @param message Human-readable reason.
/// @return `ErrorCode::InvalidArgument`.
[[nodiscard]] core::Status reject_config(core::SettingsDiagnostic* why, const char* field,
                                         const char* message) noexcept {
    if (why != nullptr) {
        why->source = core::SettingsSource::Local;
        why->field = field;
        why->message = message;
    }
    return std::unexpected(core::ErrorCode::InvalidArgument);
}

} // namespace

std::string LogDaemonConfig::to_string() const {
    std::string out = "LogDaemonConfig(service=" + service_name;
    out += ", log_dir=" + log_directory;
    out += ", max_file_mb=" + std::to_string(max_file_size_mb);
    out += ", max_archives=" + std::to_string(max_archive_files);
    out += ", min_level=" + std::string(core::to_string(min_log_level_storage));
    out += ", flush_interval_ms=" + std::to_string(batch_flush_interval_ms);
    out += ", main_thread=" + main_thread.to_string() + ")";
    return out;
}

void to_json(nlohmann::json& j, const LogDaemonConfig& cfg) {
    j = nlohmann::json{
        {"service_name", cfg.service_name},
        {"log_directory", cfg.log_directory},
        {"max_file_size_mb", cfg.max_file_size_mb},
        {"max_archive_files", cfg.max_archive_files},
        {"min_log_level_storage", cfg.min_log_level_storage},
        {"main_thread", cfg.main_thread},
        {"batch_flush_interval_ms", cfg.batch_flush_interval_ms},
    };
}

core::Status parse_log_daemon_config(const nlohmann::json& j, LogDaemonConfig& out,
                                     core::SettingsDiagnostic* why) noexcept {
    if (!j.is_object()) {
        return {}; // nlohmann convention: a non-object document is ignored
    }
    generated_json_schema::ValidationFailure failure{};
    const bool schema_ok = generated_json_schema::validate_log_daemon_config_partial(j, failure);
    LogDaemonConfig parsed = out;
    runtime::CpuSet legacy_bg_affinity{};
    if (!core::detail::read_optional_string(j, "service_name", parsed.service_name)) {
        return reject_config(why, "service_name", "expected a string");
    }
    if (!core::detail::read_optional_string(j, "log_directory", parsed.log_directory)) {
        return reject_config(why, "log_directory", "expected a string");
    }
    if (!core::detail::read_optional_unsigned(j, "max_file_size_mb", parsed.max_file_size_mb)) {
        return reject_config(why, "max_file_size_mb", "expected an unsigned integer");
    }
    if (!core::detail::read_optional_unsigned(j, "max_archive_files", parsed.max_archive_files)) {
        return reject_config(why, "max_archive_files", "expected a 32-bit unsigned integer");
    }
    if (!detail::read_optional_level(j, "min_log_level_storage", parsed.min_log_level_storage)) {
        return reject_config(why, "min_log_level_storage",
                             "expected one of verbose/debug/info/warning/error/fatal/off");
    }
    if (const auto affinity = j.find("bg_cpu_affinity"); affinity != j.end()) {
        if (!nexigen::runtime::parse_cpu_set_json(*affinity, legacy_bg_affinity)) {
            return reject_config(why, "bg_cpu_affinity",
                                 "expected an array of unique CPU ids between 0 and 1023");
        }
    }
    if (!detail::read_optional_worker(j, "main_thread", parsed.main_thread)) {
        return reject_config(why, "main_thread", "expected a valid thread specification");
    }
    if (parsed.main_thread.cpus().empty() && !legacy_bg_affinity.empty()) {
        parsed.main_thread.set_cpus(legacy_bg_affinity);
    }
    if (!core::detail::read_optional_unsigned(j, "batch_flush_interval_ms",
                                              parsed.batch_flush_interval_ms)) {
        return reject_config(why, "batch_flush_interval_ms", "expected a 32-bit unsigned integer");
    }
    if (!schema_ok) {
        if (why != nullptr) {
            why->source = core::SettingsSource::Local;
            why->field = failure.path;
            why->message = std::string("schema: ") + failure.keyword;
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    out = std::move(parsed);
    return {};
}

void from_json(const nlohmann::json& j, LogDaemonConfig& out) noexcept {
    static_cast<void>(parse_log_daemon_config(j, out, nullptr));
}

} // namespace nexigen::logging
