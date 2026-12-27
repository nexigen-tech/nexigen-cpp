// nexigen::logging — builder, diagnostics, validated JSON and settings mapping
// for the console logger config.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnull-dereference"
#include <nlohmann/json.hpp>
#include <nexigen/core/enum_traits.hpp>
#include <nexigen/core/json_field.hpp>
#include <nexigen/logging/detail/config_json.hpp>
#pragma GCC diagnostic pop

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

#include <nexigen/core/log_level.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/logging/console_logger.hpp>
#include <nexigen/logging/settings.hpp>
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
} // namespace

ValidatedConsoleLoggerConfig::Builder&
ValidatedConsoleLoggerConfig::Builder::set_policy(LoggerPolicyConfig value) noexcept {
    policy_ = std::move(value);
    return *this;
}

ValidatedConsoleLoggerConfig::Builder& ValidatedConsoleLoggerConfig::Builder::set_worker_thread(
    nexigen::runtime::ThreadSpec value) noexcept {
    worker_thread_ = std::move(value);
    return *this;
}

core::Result<ValidatedConsoleLoggerConfig>
ValidatedConsoleLoggerConfig::Builder::build(std::string_view* failure_field) const noexcept {
    ValidatedConsoleLoggerConfig out;
    out.policy_ = policy_;
    out.worker_thread_ = worker_thread_;
    if (const std::string_view reason = config_validation::console_logger_config_error(out);
        !reason.empty()) {
        if (failure_field != nullptr) {
            *failure_field = reason;
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return out;
}

std::string ValidatedConsoleLoggerConfig::to_string() const {
    return "ConsoleLogger::Config(level=" + std::string(core::to_string(policy_.initial_level())) +
           ", worker_thread=" + worker_thread_.to_string() +
           ", worker_poll_interval_us=" + std::to_string(policy_.worker_poll_interval_us()) +
           ", spam_protection=" + policy_.spam_protection().to_string() + ")";
}

void to_json(nlohmann::json& j, const ValidatedConsoleLoggerConfig& cfg) {
    j = nlohmann::json{
        {"initial_level", std::string(core::to_string(cfg.policy().initial_level()))},
        {"worker_thread", cfg.worker_thread()},
        {"worker_poll_interval_us", cfg.policy().worker_poll_interval_us()},
        {"spam_protection", cfg.policy().spam_protection()},
    };
}

core::Result<ValidatedConsoleLoggerConfig>
ValidatedConsoleLoggerConfig::from_json(const nlohmann::json& j,
                                        std::string_view* failure_field) noexcept {
    if (!j.is_object()) {
        if (failure_field != nullptr) {
            *failure_field = "document";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    generated_json_schema::ValidationFailure failure{};
    if (!generated_json_schema::validate_console_logger_config_partial(j, failure)) {
        if (failure_field != nullptr) {
            static_cast<void>(failure.keyword);
            *failure_field = stable_failure_path(failure.path);
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    core::LogLevel initial_level = core::LogLevel::Info;
    std::uint32_t poll = nexigen::runtime::WorkerTuning::default_poll_interval_us;
    nexigen::runtime::ThreadSpec worker{};
    runtime::CpuSet legacy_background{};
    SpamProtectionConfig spam{};
    if (!detail::read_optional_level(j, "initial_level", initial_level) ||
        !detail::read_optional_cpu_set(j, "background_cpus", legacy_background) ||
        !detail::read_optional_worker(j, "worker_thread", worker) ||
        !detail::read_optional_poll(j, "worker_poll_interval_us", poll)) {
        if (failure_field != nullptr) {
            *failure_field = "document";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    if (const auto it = j.find("spam_protection"); it != j.end()) {
        auto parsed = SpamProtectionConfig::from_json(*it, failure_field);
        if (!parsed) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        spam = std::move(*parsed);
    }
    if (worker.cpus().empty() && !legacy_background.empty()) {
        worker.set_cpus(legacy_background);
    }
    LoggerPolicyConfig::Builder policy_builder;
    policy_builder.set_initial_level(initial_level)
        .set_worker_poll_interval_us(poll)
        .set_spam_protection(std::move(spam));
    auto policy = policy_builder.build(failure_field);
    if (!policy) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    ValidatedConsoleLoggerConfig::Builder builder;
    builder.set_policy(std::move(*policy));
    builder.set_worker_thread(std::move(worker));
    return builder.build(failure_field);
}

core::Result<ValidatedConsoleLoggerConfig>
make_validated_console_logger_config(const Settings& settings,
                                     std::string_view* failure_field) noexcept {
    LoggerPolicyConfig policy = detail::make_common_policy(settings);
    ValidatedConsoleLoggerConfig::Builder builder;
    builder.set_policy(std::move(policy));
    return builder.build(failure_field);
}

core::Result<ValidatedConsoleLoggerConfig>
make_validated_console_logger_config(const Settings& settings,
                                     const nexigen::runtime::CpuSet& background_cpus,
                                     std::string_view* failure_field) noexcept {
    LoggerPolicyConfig policy = detail::make_common_policy(settings);
    nexigen::runtime::ThreadSpec worker{};
    worker.set_cpus(background_cpus);
    ValidatedConsoleLoggerConfig::Builder builder;
    builder.set_policy(std::move(policy));
    builder.set_worker_thread(std::move(worker));
    return builder.build(failure_field);
}

} // namespace nexigen::logging
