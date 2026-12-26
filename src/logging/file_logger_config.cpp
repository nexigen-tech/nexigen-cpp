// nexigen::logging — cold-path diagnostics, JSON serialization and settings
// mapping for FileLoggerConfig (spec logging/file-logger,
// logging/logging-settings, logging/config-json; ADR 0112).
//
// Strictly non-throwing under `JSON_NOEXCEPTION=1`: any malformed known field
// aborts the whole object and leaves the caller's `out` untouched; unknown keys
// are ignored and a non-object document is ignored.
// nlohmann/json headers trigger -Wnull-dereference under -O3 (pre-existing
// upstream issue). Suppress for this TU only — the JSON code is cold-path.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnull-dereference"
#include <nlohmann/json.hpp>
#include <nexigen/core/json_field.hpp>
#include <nexigen/core/enum_traits.hpp>
#include <nexigen/logging/detail/config_json.hpp>
#pragma GCC diagnostic pop

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

#include <nexigen/core/result.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/logging/file_logger.hpp>
#include <nexigen/core/log_level.hpp>
#include <nexigen/logging/logger_cold_path.hpp>
#include <nexigen/logging/rotation_schedule.hpp>
#include <nexigen/logging/settings.hpp>

#include "generated/json_schema_validation.hpp"
#include "logger_config_validation.hpp"

namespace nexigen::logging {

core::Result<ValidatedFileLoggerConfig>
make_validated_file_logger_config(const FileLoggerConfig& cfg,
                                  std::string_view* failure_field) noexcept {
    if (const std::string_view reason = config_validation::file_logger_config_error(cfg);
        !reason.empty()) {
        if (failure_field != nullptr) {
            *failure_field = reason;
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    ValidatedFileLoggerConfig out;
    out.app_name_ = cfg.app_name;
    out.base_dir_ = cfg.base_dir;
    out.file_name_ = cfg.file_name;
    out.policy_ = cfg.policy;
    out.throttle_ = cfg.throttle;
    out.file_ = cfg.file;
    out.worker_thread_ = cfg.worker_thread;
    return out;
}

std::string ValidatedFileLoggerConfig::to_string() const {
    std::string out = "FileLoggerConfig(app=";
    out += app_name_;
    out += ", base_dir=" + base_dir_;
    out += ", file_name=" + file_name_;
    out += ", level=" + std::string(core::to_string(policy_.initial_level));
    out += ", max_file_size_bytes=" + std::to_string(file_.max_file_size_bytes);
    out += ", max_files=" + std::to_string(file_.max_files);
    out += ", max_total_bytes=" + std::to_string(file_.max_total_bytes);
    out += ", throttle=" + throttle_.to_string();
    out += ", spam_protection=" + policy_.spam_protection.to_string();
    out += ", rotation=" + file_.rotation.to_string();
    out += ", worker_thread=" + worker_thread_.to_string();
    out += ", worker_poll_interval_us=" + std::to_string(policy_.worker_poll_interval_us) + ")";
    return out;
}

void to_json(nlohmann::json& j, const FileLoggerConfig& cfg) {
    j = nlohmann::json{
        {"app_name", cfg.app_name},
        {"base_dir", cfg.base_dir},
        {"file_name", cfg.file_name},
        {"initial_level", std::string(core::to_string(cfg.policy.initial_level))},
        {"spam_protection", cfg.policy.spam_protection},
        {"worker_thread", cfg.worker_thread},
        {"max_file_size_bytes", cfg.file.max_file_size_bytes},
        {"max_files", cfg.file.max_files},
        {"max_total_bytes", cfg.file.max_total_bytes},
        {"worker_poll_interval_us", cfg.policy.worker_poll_interval_us},
    };
    detail::write_throttle_json(j["throttle"], cfg.throttle);
    detail::write_rotation_json(j["rotation"], cfg.file.rotation);
}

namespace {

[[nodiscard]] bool read_file_logger_fields(const nlohmann::json& j,
                                           FileLoggerConfig& parsed) noexcept {
    return core::detail::read_optional_string(j, "app_name", parsed.app_name) &&
           core::detail::read_optional_string(j, "base_dir", parsed.base_dir) &&
           core::detail::read_optional_string(j, "file_name", parsed.file_name) &&
           detail::read_optional_level(j, "initial_level", parsed.policy.initial_level) &&
           detail::read_optional_throttle(j, "throttle", parsed.throttle) &&
           detail::read_optional_spam(j, "spam_protection", parsed.policy.spam_protection) &&
           detail::read_optional_rotation(j, "rotation", parsed.file.rotation) &&
           detail::read_optional_worker(j, "worker_thread", parsed.worker_thread) &&
           core::detail::read_optional_unsigned(j, "max_file_size_bytes",
                                                parsed.file.max_file_size_bytes) &&
           core::detail::read_optional_unsigned(j, "max_files", parsed.file.max_files) &&
           core::detail::read_optional_unsigned(j, "max_total_bytes",
                                                parsed.file.max_total_bytes) &&
           detail::read_optional_poll(j, "worker_poll_interval_us",
                                      parsed.policy.worker_poll_interval_us);
}

[[nodiscard]] bool read_file_logger_legacy(const nlohmann::json& j,
                                           runtime::CpuSet& legacy_background) noexcept {
    return detail::read_optional_cpu_set(j, "background_cpus", legacy_background);
}

} // namespace

void from_json(const nlohmann::json& j, FileLoggerConfig& out) noexcept {
    if (!j.is_object()) {
        return;
    }
    generated_json_schema::ValidationFailure failure{};
    const bool schema_ok = generated_json_schema::validate_file_logger_config_partial(j, failure);
    if (!schema_ok) {
        static_cast<void>(failure.path);
        static_cast<void>(failure.keyword);
        return;
    }
    FileLoggerConfig parsed = out;
    runtime::CpuSet legacy_background{};
    if (!read_file_logger_fields(j, parsed) || !read_file_logger_legacy(j, legacy_background)) {
        return;
    }
    if (parsed.worker_thread.cpus().empty() && !legacy_background.empty()) {
        parsed.worker_thread.set_cpus(legacy_background);
    }
    out = std::move(parsed);
}

std::string FileLoggerConfig::to_string() const {
    std::string out = "FileLoggerConfig(app=";
    out += app_name;
    out += ", base_dir=" + base_dir;
    out += ", file_name=" + file_name;
    out += ", level=" + std::string(core::to_string(policy.initial_level));
    out += ", max_file_size_bytes=" + std::to_string(file.max_file_size_bytes);
    out += ", max_files=" + std::to_string(file.max_files);
    out += ", max_total_bytes=" + std::to_string(file.max_total_bytes);
    out += ", throttle=" + throttle.to_string();
    out += ", spam_protection=" + policy.spam_protection.to_string();
    out += ", rotation=" + file.rotation.to_string();
    out += ", worker_thread=" + worker_thread.to_string();
    out += ", worker_poll_interval_us=" + std::to_string(policy.worker_poll_interval_us) + ")";
    return out;
}

core::Status apply_to(const Settings& settings, FileLoggerConfig& out) noexcept {
    if (!settings.sinks.file.has_value()) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    const FileSinkSettings& file = *settings.sinks.file;
    if (file.log_root_directory.empty() || file.log_root_directory.size() > 511 ||
        file.log_root_directory.find('\0') != std::string::npos) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }

    out.base_dir = file.log_root_directory;
    out.file.max_file_size_bytes = file.max_file_size_bytes;
    detail::apply_common_settings(settings, out.policy);
    return {};
}

} // namespace nexigen::logging
