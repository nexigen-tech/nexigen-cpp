// nexigen::logging — cold-path diagnostics, JSON serialization and settings
// mapping for ConsoleLoggerConfig (spec logging/console-logger,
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

#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/logging/console_logger.hpp>
#include <nexigen/core/log_level.hpp>

#include "generated/json_schema_validation.hpp"
#include "logger_config_validation.hpp"

namespace nexigen::logging {

core::Result<ValidatedConsoleLoggerConfig>
make_validated_console_logger_config(const ConsoleLoggerConfig& cfg,
                                     std::string_view* failure_field) noexcept {
    if (const std::string_view reason = config_validation::console_logger_config_error(cfg);
        !reason.empty()) {
        if (failure_field != nullptr) {
            *failure_field = reason;
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    ValidatedConsoleLoggerConfig out;
    out.policy_ = cfg.policy;
    out.worker_thread_ = cfg.worker_thread;
    return out;
}

std::string ValidatedConsoleLoggerConfig::to_string() const {
    return "ConsoleLogger::Config(level=" + std::string(core::to_string(policy_.initial_level)) +
           ", worker_thread=" + worker_thread_.to_string() +
           ", worker_poll_interval_us=" + std::to_string(policy_.worker_poll_interval_us) +
           ", spam_protection=" + policy_.spam_protection.to_string() + ")";
}

void to_json(nlohmann::json& j, const ConsoleLoggerConfig& cfg) {
    j = nlohmann::json{
        {"initial_level", std::string(core::to_string(cfg.policy.initial_level))},
        {"worker_thread", cfg.worker_thread},
        {"worker_poll_interval_us", cfg.policy.worker_poll_interval_us},
        {"spam_protection", cfg.policy.spam_protection},
    };
}

void from_json(const nlohmann::json& j, ConsoleLoggerConfig& out) noexcept {
    if (!j.is_object()) {
        return;
    }
    generated_json_schema::ValidationFailure failure{};
    const bool schema_ok =
        generated_json_schema::validate_console_logger_config_partial(j, failure);
    if (!schema_ok) {
        static_cast<void>(failure.path);
        static_cast<void>(failure.keyword);
        return;
    }
    ConsoleLoggerConfig parsed = out;
    runtime::CpuSet legacy_background{};
    if (!detail::read_optional_level(j, "initial_level", parsed.policy.initial_level) ||
        !detail::read_optional_cpu_set(j, "background_cpus", legacy_background) ||
        !detail::read_optional_worker(j, "worker_thread", parsed.worker_thread) ||
        !detail::read_optional_poll(j, "worker_poll_interval_us",
                                    parsed.policy.worker_poll_interval_us) ||
        !detail::read_optional_spam(j, "spam_protection", parsed.policy.spam_protection)) {
        return;
    }
    if (parsed.worker_thread.cpus().empty() && !legacy_background.empty()) {
        parsed.worker_thread.set_cpus(legacy_background);
    }
    out = parsed;
}

std::string ConsoleLoggerConfig::to_string() const {
    return "ConsoleLogger::Config(level=" + std::string(core::to_string(policy.initial_level)) +
           ", worker_thread=" + worker_thread.to_string() +
           ", worker_poll_interval_us=" + std::to_string(policy.worker_poll_interval_us) +
           ", spam_protection=" + policy.spam_protection.to_string() + ")";
}

core::Status apply_to(const Settings& settings, ConsoleLoggerConfig& out) noexcept {
    detail::apply_common_settings(settings, out.policy);
    return {};
}

} // namespace nexigen::logging
