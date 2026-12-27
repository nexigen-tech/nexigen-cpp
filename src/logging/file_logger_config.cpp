// nexigen::logging — builder, diagnostics, validated JSON and settings mapping
// for the file logger config.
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

namespace {
std::string_view stable_failure_path(const char* path) noexcept {
    static thread_local std::string storage;
    storage.assign(path != nullptr ? path : "");
    return storage;
}
struct FileLoggerFields {
    std::string app_name{"nexigen"};
    std::string base_dir{};
    std::string file_name{"app.jsonl"};
    LoggerPolicyConfig policy{};
    ThrottleConfig throttle{};
    RotationConfig rotation{};
    nexigen::runtime::ThreadSpec worker{};
    runtime::CpuSet legacy_background{};
    FileLogPolicy file_fields{};

    [[nodiscard]] FileLogPolicy file() const {
        FileLogPolicy out = file_fields;
        out.rotation = rotation;
        return out;
    }
};

[[nodiscard]] bool read_file_logger_fields(const nlohmann::json& j,
                                           FileLoggerFields& fields) noexcept {
    return core::detail::read_optional_string(j, "app_name", fields.app_name) &&
           core::detail::read_optional_string(j, "base_dir", fields.base_dir) &&
           core::detail::read_optional_string(j, "file_name", fields.file_name) &&
           detail::read_optional_level(j, "initial_level", fields.policy.initial_level) &&
           detail::read_optional_throttle(j, "throttle", fields.throttle) &&
           detail::read_optional_spam(j, "spam_protection", fields.policy.spam_protection) &&
           detail::read_optional_rotation(j, "rotation", fields.rotation) &&
           detail::read_optional_worker(j, "worker_thread", fields.worker) &&
           core::detail::read_optional_unsigned(j, "max_file_size_bytes",
                                                fields.file_fields.max_file_size_bytes) &&
           core::detail::read_optional_unsigned(j, "max_files", fields.file_fields.max_files) &&
           core::detail::read_optional_unsigned(j, "max_total_bytes",
                                                fields.file_fields.max_total_bytes) &&
           detail::read_optional_poll(j, "worker_poll_interval_us",
                                      fields.policy.worker_poll_interval_us) &&
           detail::read_optional_cpu_set(j, "background_cpus", fields.legacy_background);
}
} // namespace

ValidatedFileLoggerConfig::Builder&
ValidatedFileLoggerConfig::Builder::set_app_name(std::string value) noexcept {
    app_name_ = std::move(value);
    return *this;
}
ValidatedFileLoggerConfig::Builder&
ValidatedFileLoggerConfig::Builder::set_base_dir(std::string value) noexcept {
    base_dir_ = std::move(value);
    return *this;
}
ValidatedFileLoggerConfig::Builder&
ValidatedFileLoggerConfig::Builder::set_file_name(std::string value) noexcept {
    file_name_ = std::move(value);
    return *this;
}
ValidatedFileLoggerConfig::Builder&
ValidatedFileLoggerConfig::Builder::set_policy(LoggerPolicyConfig value) noexcept {
    policy_ = std::move(value);
    return *this;
}
ValidatedFileLoggerConfig::Builder&
ValidatedFileLoggerConfig::Builder::set_throttle(ThrottleConfig value) noexcept {
    throttle_ = value;
    return *this;
}
ValidatedFileLoggerConfig::Builder&
ValidatedFileLoggerConfig::Builder::set_file(FileLogPolicy value) noexcept {
    file_ = value;
    return *this;
}
ValidatedFileLoggerConfig::Builder&
ValidatedFileLoggerConfig::Builder::set_worker_thread(nexigen::runtime::ThreadSpec value) noexcept {
    worker_thread_ = std::move(value);
    return *this;
}

core::Result<ValidatedFileLoggerConfig>
ValidatedFileLoggerConfig::Builder::build(std::string_view* failure_field) const noexcept {
    ValidatedFileLoggerConfig out;
    out.app_name_ = app_name_;
    out.base_dir_ = base_dir_;
    out.file_name_ = file_name_;
    out.policy_ = policy_;
    out.throttle_ = throttle_;
    out.file_ = file_;
    out.worker_thread_ = worker_thread_;
    if (const std::string_view reason = config_validation::file_logger_config_error(out);
        !reason.empty()) {
        if (failure_field != nullptr) {
            *failure_field = reason;
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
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

void to_json(nlohmann::json& j, const ValidatedFileLoggerConfig& cfg) {
    j = nlohmann::json{
        {"app_name", cfg.app_name()},
        {"base_dir", cfg.base_dir()},
        {"file_name", cfg.file_name()},
        {"initial_level", std::string(core::to_string(cfg.policy().initial_level))},
        {"spam_protection", cfg.policy().spam_protection},
        {"worker_thread", cfg.worker_thread()},
        {"max_file_size_bytes", cfg.file().max_file_size_bytes},
        {"max_files", cfg.file().max_files},
        {"max_total_bytes", cfg.file().max_total_bytes},
        {"worker_poll_interval_us", cfg.policy().worker_poll_interval_us},
    };
    detail::write_throttle_json(j["throttle"], cfg.throttle());
    detail::write_rotation_json(j["rotation"], cfg.file().rotation);
}

core::Result<ValidatedFileLoggerConfig>
ValidatedFileLoggerConfig::from_json(const nlohmann::json& j,
                                     std::string_view* failure_field) noexcept {
    if (!j.is_object()) {
        if (failure_field != nullptr) {
            *failure_field = "document";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    generated_json_schema::ValidationFailure failure{};
    if (!generated_json_schema::validate_file_logger_config_partial(j, failure)) {
        if (failure_field != nullptr) {
            static_cast<void>(failure.keyword);
            *failure_field = stable_failure_path(failure.path);
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    FileLoggerFields fields{};
    if (!read_file_logger_fields(j, fields)) {
        if (failure_field != nullptr) {
            *failure_field = "document";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    if (fields.worker.cpus().empty() && !fields.legacy_background.empty()) {
        fields.worker.set_cpus(fields.legacy_background);
    }
    Builder builder;
    builder.set_app_name(std::move(fields.app_name));
    builder.set_base_dir(std::move(fields.base_dir));
    builder.set_file_name(std::move(fields.file_name));
    builder.set_policy(std::move(fields.policy));
    builder.set_throttle(fields.throttle);
    builder.set_file(fields.file());
    builder.set_worker_thread(std::move(fields.worker));
    return builder.build(failure_field);
}

core::Result<ValidatedFileLoggerConfig>
make_validated_file_logger_config(const Settings& settings,
                                  std::string_view* failure_field) noexcept {
    if (!settings.sinks.file.has_value()) {
        if (failure_field != nullptr) {
            *failure_field = "file";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    const FileSinkSettings& file = *settings.sinks.file;
    if (!config_validation::valid_required_text(file.log_root_directory,
                                                config_validation::kMaxDirectoryBytes)) {
        if (failure_field != nullptr) {
            *failure_field = "base_dir";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    LoggerPolicyConfig policy{};
    detail::apply_common_settings(settings, policy);
    FileLogPolicy file_policy{};
    file_policy.max_file_size_bytes = file.max_file_size_bytes;
    ValidatedFileLoggerConfig::Builder builder;
    builder.set_base_dir(file.log_root_directory);
    builder.set_policy(policy);
    builder.set_file(file_policy);
    return builder.build(failure_field);
}

} // namespace nexigen::logging
