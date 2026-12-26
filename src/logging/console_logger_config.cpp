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

namespace nexigen::logging {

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
