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
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include <nexigen/core/log_level.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/logging/file_logger.hpp>
#include <nexigen/logging/logger_cold_path.hpp>
#include <nexigen/logging/rotation_config.hpp>
#include <nexigen/logging/rotation_schedule.hpp>
#include <nexigen/logging/settings.hpp>
#include <nexigen/logging/throttle_config.hpp>
#include <nexigen/runtime/thread_management.hpp>

#include "generated/json_schema_validation.hpp"
#include "logger_config_validation.hpp"

namespace nexigen::logging {

namespace {
std::string_view stable_failure_path(const char* path) noexcept {
    static thread_local std::string storage;
    storage.assign(path != nullptr ? path : "");
    return storage;
}

struct FileLoggerConfigFields {
    std::string app_name{"nexigen"};
    std::string base_dir{};
    std::string file_name{"app.jsonl"};
    core::LogLevel initial_level{core::LogLevel::Info};
    std::uint32_t poll{nexigen::runtime::WorkerTuning::default_poll_interval_us};
    SpamProtectionConfig spam{};
    ThrottleConfig throttle{};
    RotationConfig rotation{};
    nexigen::runtime::ThreadSpec worker{};
    runtime::CpuSet legacy_background{};
    std::uint64_t max_file_size_bytes{104857600ULL};
    std::uint32_t max_files{0U};
    std::uint64_t max_total_bytes{0ULL};
};

[[nodiscard]] bool read_file_logger_fields(const nlohmann::json& j,
                                           FileLoggerConfigFields& fields) noexcept {
    return core::json_field::read_optional_string(j, "app_name", fields.app_name) &&
           core::json_field::read_optional_string(j, "base_dir", fields.base_dir) &&
           core::json_field::read_optional_string(j, "file_name", fields.file_name) &&
           detail::read_optional_level(j, "initial_level", fields.initial_level) &&
           detail::read_optional_worker(j, "worker_thread", fields.worker) &&
           core::json_field::read_optional_unsigned(j, "max_file_size_bytes",
                                                    fields.max_file_size_bytes) &&
           core::json_field::read_optional_unsigned(j, "max_files", fields.max_files) &&
           core::json_field::read_optional_unsigned(j, "max_total_bytes", fields.max_total_bytes) &&
           detail::read_optional_poll(j, "worker_poll_interval_us", fields.poll) &&
           detail::read_optional_cpu_set(j, "background_cpus", fields.legacy_background);
}

[[nodiscard]] bool read_file_logger_nested(const nlohmann::json& j, FileLoggerConfigFields& fields,
                                           std::string_view* failure_field) noexcept {
    if (const auto it = j.find("throttle"); it != j.end()) {
        auto parsed = ThrottleConfig::from_json(*it, failure_field);
        if (!parsed) {
            return false;
        }
        fields.throttle = std::move(*parsed);
    }
    if (const auto it = j.find("spam_protection"); it != j.end()) {
        auto parsed = SpamProtectionConfig::from_json(*it, failure_field);
        if (!parsed) {
            return false;
        }
        fields.spam = std::move(*parsed);
    }
    if (const auto it = j.find("rotation"); it != j.end()) {
        auto parsed = RotationConfig::from_json(*it, failure_field);
        if (!parsed) {
            return false;
        }
        fields.rotation = std::move(*parsed);
    }
    if (fields.worker.cpus().empty() && !fields.legacy_background.empty()) {
        fields.worker.set_cpus(fields.legacy_background);
    }
    return true;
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
    throttle_ = std::move(value);
    return *this;
}
ValidatedFileLoggerConfig::Builder&
ValidatedFileLoggerConfig::Builder::set_file(FileLogPolicy value) noexcept {
    file_ = std::move(value);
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
    out += ", level=" + std::string(core::to_string(policy_.initial_level()));
    out += ", max_file_size_bytes=" + std::to_string(file_.max_file_size_bytes());
    out += ", max_files=" + std::to_string(file_.max_files());
    out += ", max_total_bytes=" + std::to_string(file_.max_total_bytes());
    out += ", throttle=" + throttle_.to_string();
    out += ", spam_protection=" + policy_.spam_protection().to_string();
    out += ", rotation=" + file_.rotation().to_string();
    out += ", worker_thread=" + worker_thread_.to_string();
    out += ", worker_poll_interval_us=" + std::to_string(policy_.worker_poll_interval_us()) + ")";
    return out;
}

void to_json(nlohmann::json& j, const ValidatedFileLoggerConfig& cfg) {
    j = nlohmann::json{
        {"app_name", cfg.app_name()},
        {"base_dir", cfg.base_dir()},
        {"file_name", cfg.file_name()},
        {"initial_level", std::string(core::to_string(cfg.policy().initial_level()))},
        {"spam_protection", cfg.policy().spam_protection()},
        {"worker_thread", cfg.worker_thread()},
        {"max_file_size_bytes", cfg.file().max_file_size_bytes()},
        {"max_files", cfg.file().max_files()},
        {"max_total_bytes", cfg.file().max_total_bytes()},
        {"worker_poll_interval_us", cfg.policy().worker_poll_interval_us()},
    };
    detail::write_throttle_json(j["throttle"], cfg.throttle());
    detail::write_rotation_json(j["rotation"], cfg.file().rotation());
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
    FileLoggerConfigFields fields{};
    if (!read_file_logger_fields(j, fields)) {
        if (failure_field != nullptr) {
            *failure_field = "document";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    if (!read_file_logger_nested(j, fields, failure_field)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    auto policy_builder = LoggerPolicyConfig::Builder{};
    policy_builder.set_initial_level(fields.initial_level)
        .set_worker_poll_interval_us(fields.poll)
        .set_spam_protection(std::move(fields.spam));
    auto policy = policy_builder.build(failure_field);
    if (!policy) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    auto file_builder = FileLogPolicy::Builder{};
    file_builder.set_rotation(std::move(fields.rotation))
        .set_max_file_size_bytes(fields.max_file_size_bytes)
        .set_max_files(fields.max_files)
        .set_max_total_bytes(fields.max_total_bytes);
    auto file_policy = file_builder.build(failure_field);
    if (!file_policy) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    Builder builder;
    builder.set_app_name(std::move(fields.app_name));
    builder.set_base_dir(std::move(fields.base_dir));
    builder.set_file_name(std::move(fields.file_name));
    builder.set_policy(std::move(*policy));
    builder.set_throttle(std::move(fields.throttle));
    builder.set_file(std::move(*file_policy));
    builder.set_worker_thread(std::move(fields.worker));
    return builder.build(failure_field);
}

core::Result<ValidatedFileLoggerConfig>
make_validated_file_logger_config(const Settings& settings,
                                  std::string_view* failure_field) noexcept {
    if (!settings.sinks().file().has_value()) {
        if (failure_field != nullptr) {
            *failure_field = "file";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    const FileSinkSettings& file = *settings.sinks().file();
    if (!config_validation::valid_required_text(file.log_root_directory,
                                                config_validation::kMaxDirectoryBytes)) {
        if (failure_field != nullptr) {
            *failure_field = "base_dir";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    LoggerPolicyConfig policy = detail::make_common_policy(settings);
    auto file_builder = FileLogPolicy::Builder{};
    file_builder.set_max_file_size_bytes(file.max_file_size_bytes);
    auto file_policy = file_builder.build(failure_field);
    if (!file_policy) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    ValidatedFileLoggerConfig::Builder builder;
    builder.set_base_dir(file.log_root_directory);
    builder.set_policy(std::move(policy));
    builder.set_file(std::move(*file_policy));
    return builder.build(failure_field);
}

} // namespace nexigen::logging
