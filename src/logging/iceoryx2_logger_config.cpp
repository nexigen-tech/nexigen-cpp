// nexigen::logging — builder, diagnostics, validated JSON and settings mapping
// for the iceoryx2 logger config.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnull-dereference"
#include <nlohmann/json.hpp>
#pragma GCC diagnostic pop

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

#include <nexigen/core/json_field.hpp>
#include <nexigen/core/log_level.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/logging/detail/config_json.hpp>
#include <nexigen/logging/iceoryx2_logger.hpp>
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

struct Iceoryx2ConfigFields {
    std::string service_name{com::run_scoped_service("Log", "Nexigen/Log/nexigen")};
    core::AppId app_id{core::AppId::from_literal("NEXG")};
    std::uint32_t max_subscribers{static_cast<std::uint32_t>(kLogServiceMaxSubscribers)};
    std::uint32_t history_size{static_cast<std::uint32_t>(kLogServiceHistoryDepth)};
    core::LogLevel initial_level{core::LogLevel::Info};
    std::uint32_t poll{nexigen::runtime::WorkerTuning::default_poll_interval_us};
    nexigen::runtime::ThreadSpec worker{};
    runtime::CpuSet legacy_background{};
    ThrottleConfig throttle{};
    SpamProtectionConfig spam{};
};

[[nodiscard]] bool read_iceoryx2_fields(const nlohmann::json& j,
                                        Iceoryx2ConfigFields& fields) noexcept {
    return core::json_field::read_optional_string(j, "service_name", fields.service_name) &&
           detail::read_optional_app_id(j, "app_id", fields.app_id) &&
           core::json_field::read_optional_unsigned(j, "max_subscribers", fields.max_subscribers) &&
           core::json_field::read_optional_unsigned(j, "history_size", fields.history_size) &&
           detail::read_optional_level(j, "initial_level", fields.initial_level) &&
           detail::read_optional_cpu_set(j, "background_cpus", fields.legacy_background) &&
           detail::read_optional_worker(j, "worker_thread", fields.worker) &&
           detail::read_optional_poll(j, "worker_poll_interval_us", fields.poll);
}

[[nodiscard]] bool read_iceoryx2_nested(const nlohmann::json& j, Iceoryx2ConfigFields& fields,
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
    if (fields.worker.cpus().empty() && !fields.legacy_background.empty()) {
        fields.worker.set_cpus(fields.legacy_background);
    }
    return true;
}
} // namespace

ValidatedIceoryx2LoggerConfig::Builder&
ValidatedIceoryx2LoggerConfig::Builder::set_service_name(std::string value) noexcept {
    service_name_ = std::move(value);
    return *this;
}
ValidatedIceoryx2LoggerConfig::Builder&
ValidatedIceoryx2LoggerConfig::Builder::set_app_id(core::AppId value) noexcept {
    app_id_ = value;
    return *this;
}
ValidatedIceoryx2LoggerConfig::Builder&
ValidatedIceoryx2LoggerConfig::Builder::set_max_subscribers(std::uint32_t value) noexcept {
    max_subscribers_ = value;
    return *this;
}
ValidatedIceoryx2LoggerConfig::Builder&
ValidatedIceoryx2LoggerConfig::Builder::set_history_size(std::uint32_t value) noexcept {
    history_size_ = value;
    return *this;
}
ValidatedIceoryx2LoggerConfig::Builder&
ValidatedIceoryx2LoggerConfig::Builder::set_policy(LoggerPolicyConfig value) noexcept {
    policy_ = std::move(value);
    return *this;
}
ValidatedIceoryx2LoggerConfig::Builder&
ValidatedIceoryx2LoggerConfig::Builder::set_throttle(ThrottleConfig value) noexcept {
    throttle_ = std::move(value);
    return *this;
}
ValidatedIceoryx2LoggerConfig::Builder& ValidatedIceoryx2LoggerConfig::Builder::set_worker_thread(
    nexigen::runtime::ThreadSpec value) noexcept {
    worker_thread_ = std::move(value);
    return *this;
}

core::Result<ValidatedIceoryx2LoggerConfig>
ValidatedIceoryx2LoggerConfig::Builder::build(std::string_view* failure_field) const noexcept {
    ValidatedIceoryx2LoggerConfig out;
    out.service_name_ = service_name_;
    out.app_id_ = app_id_;
    out.max_subscribers_ = max_subscribers_;
    out.history_size_ = history_size_;
    out.policy_ = policy_;
    out.throttle_ = throttle_;
    out.worker_thread_ = worker_thread_;
    if (const std::string_view reason = config_validation::iceoryx2_logger_config_error(out);
        !reason.empty()) {
        if (failure_field != nullptr) {
            *failure_field = reason;
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return out;
}

std::string ValidatedIceoryx2LoggerConfig::to_string() const {
    std::string out = "Iceoryx2LoggerConfig(service=" + service_name_;
    out += ", app=" + app_id_.to_string();
    out += ", subscribers=" + std::to_string(max_subscribers_);
    out += ", history=" + std::to_string(history_size_);
    out += ", level=" + std::string(core::to_string(policy_.initial_level()));
    out += ", throttle=" + throttle_.to_string();
    out += ", spam_protection=" + policy_.spam_protection().to_string();
    out += ", worker_thread=" + worker_thread_.to_string();
    out += ", worker_poll_interval_us=" + std::to_string(policy_.worker_poll_interval_us()) + ")";
    return out;
}

void to_json(nlohmann::json& j, const ValidatedIceoryx2LoggerConfig& cfg) {
    j = nlohmann::json{
        {"service_name", cfg.service_name()},
        {"app_id", cfg.app_id()},
        {"max_subscribers", cfg.max_subscribers()},
        {"history_size", cfg.history_size()},
        {"initial_level", std::string(core::to_string(cfg.policy().initial_level()))},
        {"spam_protection", cfg.policy().spam_protection()},
        {"worker_thread", cfg.worker_thread()},
        {"worker_poll_interval_us", cfg.policy().worker_poll_interval_us()},
    };
    detail::write_throttle_json(j["throttle"], cfg.throttle());
}

core::Result<ValidatedIceoryx2LoggerConfig>
ValidatedIceoryx2LoggerConfig::from_json(const nlohmann::json& j,
                                         std::string_view* failure_field) noexcept {
    if (!j.is_object()) {
        if (failure_field != nullptr) {
            *failure_field = "document";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    generated_json_schema::ValidationFailure failure{};
    if (!generated_json_schema::validate_iceoryx2_logger_config_partial(j, failure)) {
        if (failure_field != nullptr) {
            static_cast<void>(failure.keyword);
            *failure_field = stable_failure_path(failure.path);
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    Iceoryx2ConfigFields fields{};
    if (!read_iceoryx2_fields(j, fields)) {
        if (failure_field != nullptr) {
            *failure_field = "document";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    if (!read_iceoryx2_nested(j, fields, failure_field)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    LoggerPolicyConfig::Builder policy_builder;
    policy_builder.set_initial_level(fields.initial_level)
        .set_worker_poll_interval_us(fields.poll)
        .set_spam_protection(std::move(fields.spam));
    auto policy = policy_builder.build(failure_field);
    if (!policy) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    ValidatedIceoryx2LoggerConfig::Builder builder;
    builder.set_service_name(std::move(fields.service_name));
    builder.set_app_id(fields.app_id);
    builder.set_max_subscribers(fields.max_subscribers);
    builder.set_history_size(fields.history_size);
    builder.set_policy(std::move(*policy));
    builder.set_throttle(std::move(fields.throttle));
    builder.set_worker_thread(std::move(fields.worker));
    return builder.build(failure_field);
}

core::Result<ValidatedIceoryx2LoggerConfig>
make_validated_iceoryx2_logger_config(const Settings& settings,
                                      std::string_view* failure_field) noexcept {
    LoggerPolicyConfig policy = detail::make_common_policy(settings);
    ValidatedIceoryx2LoggerConfig::Builder builder;
    if (!settings.sinks().iceoryx2().service_name.empty()) {
        builder.set_service_name(settings.sinks().iceoryx2().service_name);
    }
    builder.set_policy(std::move(policy));
    builder.set_throttle(settings.sinks().iceoryx2().throttle);
    return builder.build(failure_field);
}

} // namespace nexigen::logging
