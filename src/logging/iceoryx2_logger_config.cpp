// nexigen::logging — cold-path validation, diagnostics, JSON serialization and
// settings mapping for Iceoryx2LoggerConfig (spec logging/iceoryx2-logger,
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
#pragma GCC diagnostic pop

#include <cstdint>
#include <string>
#include <utility>

#include <nexigen/core/json_field.hpp>
#include <nexigen/core/log_level.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/logging/detail/config_json.hpp>
#include <nexigen/logging/iceoryx2_logger.hpp>

#include "generated/json_schema_validation.hpp"
#include "logger_config_validation.hpp"

namespace nexigen::logging {

core::Result<ValidatedIceoryx2LoggerConfig>
make_validated_iceoryx2_logger_config(const Iceoryx2LoggerConfig& cfg,
                                      std::string_view* failure_field) noexcept {
    if (const std::string_view reason = config_validation::iceoryx2_logger_config_error(cfg);
        !reason.empty()) {
        if (failure_field != nullptr) {
            *failure_field = reason;
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    ValidatedIceoryx2LoggerConfig out;
    out.service_name_ = cfg.service_name;
    out.app_id_ = cfg.app_id;
    out.max_subscribers_ = cfg.max_subscribers;
    out.history_size_ = cfg.history_size;
    out.policy_ = cfg.policy;
    out.throttle_ = cfg.throttle;
    out.worker_thread_ = cfg.worker_thread;
    return out;
}

std::string ValidatedIceoryx2LoggerConfig::to_string() const {
    std::string out = "Iceoryx2LoggerConfig(service=" + service_name_;
    out += ", app=" + app_id_.to_string();
    out += ", subscribers=" + std::to_string(max_subscribers_);
    out += ", history=" + std::to_string(history_size_);
    out += ", level=" + std::string(core::to_string(policy_.initial_level));
    out += ", throttle=" + throttle_.to_string();
    out += ", spam_protection=" + policy_.spam_protection.to_string();
    out += ", worker_thread=" + worker_thread_.to_string();
    out += ", worker_poll_interval_us=" + std::to_string(policy_.worker_poll_interval_us) + ")";
    return out;
}

core::Status Iceoryx2LoggerConfig::validate() const noexcept {
    if (!config_validation::iceoryx2_config_valid(*this)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return {};
}

std::string Iceoryx2LoggerConfig::to_string() const {
    std::string out = "Iceoryx2LoggerConfig(service=" + service_name;
    out += ", app=" + app_id.to_string();
    out += ", subscribers=" + std::to_string(max_subscribers);
    out += ", history=" + std::to_string(history_size);
    out += ", level=" + std::string(core::to_string(policy.initial_level));
    out += ", throttle=" + throttle.to_string();
    out += ", spam_protection=" + policy.spam_protection.to_string();
    out += ", worker_thread=" + worker_thread.to_string();
    out += ", worker_poll_interval_us=" + std::to_string(policy.worker_poll_interval_us) + ")";
    return out;
}

void to_json(nlohmann::json& j, const Iceoryx2LoggerConfig& cfg) {
    j = nlohmann::json{
        {"service_name", cfg.service_name},
        {"app_id", cfg.app_id},
        {"max_subscribers", cfg.max_subscribers},
        {"history_size", cfg.history_size},
        {"initial_level", std::string(core::to_string(cfg.policy.initial_level))},
        {"spam_protection", cfg.policy.spam_protection},
        {"worker_thread", cfg.worker_thread},
        {"worker_poll_interval_us", cfg.policy.worker_poll_interval_us},
    };
    detail::write_throttle_json(j["throttle"], cfg.throttle);
}

namespace {

[[nodiscard]] bool read_iceoryx2_logger_fields(const nlohmann::json& j,
                                               Iceoryx2LoggerConfig& parsed) noexcept {
    runtime::CpuSet legacy_background{};
    if (!core::detail::read_optional_string(j, "service_name", parsed.service_name) ||
        !detail::read_optional_app_id(j, "app_id", parsed.app_id) ||
        !core::detail::read_optional_unsigned(j, "max_subscribers", parsed.max_subscribers) ||
        !core::detail::read_optional_unsigned(j, "history_size", parsed.history_size) ||
        !detail::read_optional_level(j, "initial_level", parsed.policy.initial_level) ||
        !detail::read_optional_throttle(j, "throttle", parsed.throttle) ||
        !detail::read_optional_spam(j, "spam_protection", parsed.policy.spam_protection) ||
        !detail::read_optional_cpu_set(j, "background_cpus", legacy_background) ||
        !detail::read_optional_worker(j, "worker_thread", parsed.worker_thread) ||
        !detail::read_optional_poll(j, "worker_poll_interval_us",
                                    parsed.policy.worker_poll_interval_us)) {
        return false;
    }
    if (parsed.worker_thread.cpus().empty() && !legacy_background.empty()) {
        parsed.worker_thread.set_cpus(legacy_background);
    }
    return true;
}

} // namespace

void from_json(const nlohmann::json& j, Iceoryx2LoggerConfig& out) noexcept {
    if (!j.is_object()) {
        return;
    }
    generated_json_schema::ValidationFailure failure{};
    const bool schema_ok =
        generated_json_schema::validate_iceoryx2_logger_config_partial(j, failure);
    if (!schema_ok) {
        static_cast<void>(failure.path);
        static_cast<void>(failure.keyword);
        return;
    }
    Iceoryx2LoggerConfig parsed = out;
    if (!read_iceoryx2_logger_fields(j, parsed)) {
        return;
    }
    if (!parsed.validate().has_value()) {
        return;
    }
    out = std::move(parsed);
}

core::Status apply_to(const Settings& settings, Iceoryx2LoggerConfig& out) noexcept {
    detail::apply_common_settings(settings, out.policy);
    if (!settings.sinks.iceoryx2.service_name.empty()) {
        out.service_name = settings.sinks.iceoryx2.service_name;
    }
    out.throttle = settings.sinks.iceoryx2.throttle;
    return {};
}

} // namespace nexigen::logging
