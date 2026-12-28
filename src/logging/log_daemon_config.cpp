// nexigen::logging — validated LogDaemon configuration builder and JSON.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnull-dereference"
#include <nlohmann/json.hpp>
#include <nexigen/logging/detail/config_json.hpp>
#pragma GCC diagnostic pop

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/core/json_field.hpp>
#include <nexigen/core/log_level.hpp>
#include <nexigen/core/settings_diagnostic.hpp>
#include <nexigen/logging/log_daemon_config.hpp>
#include <nexigen/runtime/thread_management_json.hpp>

#include "generated/json_schema_validation.hpp"
#include "logger_config_validation.hpp"

namespace nexigen::logging {

ValidatedLogDaemonConfig::Builder&
ValidatedLogDaemonConfig::Builder::set_service_name(std::string value) noexcept {
    service_name_ = std::move(value);
    return *this;
}
ValidatedLogDaemonConfig::Builder&
ValidatedLogDaemonConfig::Builder::set_log_directory(std::string value) noexcept {
    log_directory_ = std::move(value);
    return *this;
}
ValidatedLogDaemonConfig::Builder&
ValidatedLogDaemonConfig::Builder::set_max_file_size_mb(std::uint64_t value) noexcept {
    max_file_size_mb_ = value;
    return *this;
}
ValidatedLogDaemonConfig::Builder&
ValidatedLogDaemonConfig::Builder::set_max_archive_files(std::uint32_t value) noexcept {
    max_archive_files_ = value;
    return *this;
}
ValidatedLogDaemonConfig::Builder&
ValidatedLogDaemonConfig::Builder::set_min_log_level_storage(core::LogLevel value) noexcept {
    min_log_level_storage_ = value;
    return *this;
}
ValidatedLogDaemonConfig::Builder&
ValidatedLogDaemonConfig::Builder::set_batch_flush_interval_ms(std::uint32_t value) noexcept {
    batch_flush_interval_ms_ = value;
    return *this;
}
ValidatedLogDaemonConfig::Builder&
ValidatedLogDaemonConfig::Builder::set_main_thread(nexigen::runtime::ThreadSpec value) noexcept {
    main_thread_ = std::move(value);
    return *this;
}

core::Result<ValidatedLogDaemonConfig>
ValidatedLogDaemonConfig::Builder::build(std::string_view* failure_field) const noexcept {
    ValidatedLogDaemonConfig out;
    out.service_name_ = service_name_;
    out.log_directory_ = log_directory_;
    out.max_file_size_mb_ = max_file_size_mb_;
    out.max_archive_files_ = max_archive_files_;
    out.min_log_level_storage_ = min_log_level_storage_;
    out.batch_flush_interval_ms_ = batch_flush_interval_ms_;
    out.main_thread_ = main_thread_;
    if (const std::string_view reason = config_validation::log_daemon_config_error(out);
        !reason.empty()) {
        if (failure_field != nullptr) {
            *failure_field = reason;
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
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

void to_json(nlohmann::json& j, const ValidatedLogDaemonConfig& cfg) {
    j = nlohmann::json{
        {"service_name", cfg.service_name()},
        {"log_directory", cfg.log_directory()},
        {"max_file_size_mb", cfg.max_file_size_mb()},
        {"max_archive_files", cfg.max_archive_files()},
        {"min_log_level_storage", cfg.min_log_level_storage()},
        {"main_thread", cfg.main_thread()},
        {"batch_flush_interval_ms", cfg.batch_flush_interval_ms()},
    };
}

namespace {

std::string_view stable_failure_path(const char* path) noexcept {
    static thread_local std::string storage;
    storage.assign(path != nullptr ? path : "");
    return storage;
}

[[nodiscard]] core::Result<ValidatedLogDaemonConfig>
reject_config(core::SettingsDiagnostic* why, std::string_view field,
              std::string_view message) noexcept {
    if (why != nullptr) {
        why->source = core::SettingsSource::Local;
        why->field = std::string(field);
        why->message = std::string(message);
    }
    return std::unexpected(core::ErrorCode::InvalidArgument);
}

struct DaemonFields {
    std::string service_name{com::run_scoped_service("Log", "Nexigen/Log/nexigen")};
    std::string log_directory{"/var/log/nexigen"};
    std::uint64_t max_file_size_mb{20};
    std::uint32_t max_archive_files{5};
    core::LogLevel min_level{core::LogLevel::Warning};
    nexigen::runtime::ThreadSpec main_thread{};
    runtime::CpuSet legacy_bg_affinity{};
    std::uint32_t flush{500};
};

void set_daemon_diagnostic(core::SettingsDiagnostic* why, std::string_view field,
                           std::string_view message) noexcept {
    if (why != nullptr) {
        why->source = core::SettingsSource::Local;
        why->field = std::string(field);
        why->message = std::string(message);
    }
}

[[nodiscard]] bool read_daemon_fields(const nlohmann::json& j, DaemonFields& fields,
                                      core::SettingsDiagnostic* why) noexcept {
    if (!core::json_field::read_optional_string(j, "service_name", fields.service_name)) {
        set_daemon_diagnostic(why, "service_name", "expected a string");
        return false;
    }
    if (!core::json_field::read_optional_string(j, "log_directory", fields.log_directory)) {
        set_daemon_diagnostic(why, "log_directory", "expected a string");
        return false;
    }
    if (!core::json_field::read_optional_unsigned(j, "max_file_size_mb", fields.max_file_size_mb)) {
        set_daemon_diagnostic(why, "max_file_size_mb", "expected an unsigned integer");
        return false;
    }
    if (!core::json_field::read_optional_unsigned(j, "max_archive_files",
                                                  fields.max_archive_files)) {
        set_daemon_diagnostic(why, "max_archive_files", "expected a 32-bit unsigned integer");
        return false;
    }
    if (!detail::read_optional_level(j, "min_log_level_storage", fields.min_level)) {
        set_daemon_diagnostic(why, "min_log_level_storage",
                              "expected one of verbose/debug/info/warning/error/fatal/off");
        return false;
    }
    if (const auto affinity = j.find("bg_cpu_affinity"); affinity != j.end()) {
        if (!nexigen::runtime::parse_cpu_set_json(*affinity, fields.legacy_bg_affinity)) {
            set_daemon_diagnostic(why, "bg_cpu_affinity",
                                  "expected an array of unique CPU ids between 0 and 1023");
            return false;
        }
    }
    if (!detail::read_optional_worker(j, "main_thread", fields.main_thread)) {
        set_daemon_diagnostic(why, "main_thread", "expected a valid thread specification");
        return false;
    }
    if (fields.main_thread.cpus().empty() && !fields.legacy_bg_affinity.empty()) {
        fields.main_thread.set_cpus(fields.legacy_bg_affinity);
    }
    if (!core::json_field::read_optional_unsigned(j, "batch_flush_interval_ms", fields.flush)) {
        set_daemon_diagnostic(why, "batch_flush_interval_ms", "expected a 32-bit unsigned integer");
        return false;
    }
    return true;
}

} // namespace

core::Result<ValidatedLogDaemonConfig>
parse_log_daemon_config(const nlohmann::json& j, core::SettingsDiagnostic* why) noexcept {
    if (!j.is_object()) {
        return reject_config(why, "document", "expected a JSON object");
    }
    generated_json_schema::ValidationFailure failure{};
    const bool schema_ok = generated_json_schema::validate_log_daemon_config_partial(j, failure);
    DaemonFields fields{};
    if (!read_daemon_fields(j, fields, why)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    if (!schema_ok) {
        return reject_config(why, failure.path, std::string("schema: ") + failure.keyword);
    }
    ValidatedLogDaemonConfig::Builder builder;
    builder.set_service_name(std::move(fields.service_name));
    builder.set_log_directory(std::move(fields.log_directory));
    builder.set_max_file_size_mb(fields.max_file_size_mb);
    builder.set_max_archive_files(fields.max_archive_files);
    builder.set_min_log_level_storage(fields.min_level);
    builder.set_batch_flush_interval_ms(fields.flush);
    builder.set_main_thread(std::move(fields.main_thread));
    std::string_view field{};
    auto validated = builder.build(&field);
    if (!validated) {
        return reject_config(why, field.empty() ? std::string_view{"document"} : field,
                             "invalid configuration value");
    }
    return validated;
}

core::Result<ValidatedLogDaemonConfig>
ValidatedLogDaemonConfig::from_json(const nlohmann::json& j,
                                    std::string_view* failure_field) noexcept {
    core::SettingsDiagnostic why{};
    auto result = parse_log_daemon_config(j, &why);
    if (!result && failure_field != nullptr) {
        *failure_field = stable_failure_path(why.field.c_str());
    }
    return result;
}

} // namespace nexigen::logging
