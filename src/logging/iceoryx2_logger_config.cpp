// nexigen::logging — cold-path JSON serialization for Iceoryx2LoggerConfig
// (spec logging/iceoryx2-logger, logging/config-json; change
// harden-logging-config-and-console).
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
#include <nexigen/logging/iceoryx2_logger_config.hpp>

namespace nexigen::logging {

void to_json(nlohmann::json& j, const Iceoryx2LoggerConfig& cfg) {
    j = nlohmann::json{
        {"service_name", cfg.service_name},
        {"app_id", cfg.app_id},
        {"max_subscribers", cfg.max_subscribers},
        {"history_size", cfg.history_size},
        {"initial_level", std::string(to_string(cfg.initial_level))},
        {"spam_protection", cfg.spam_protection},
        {"background_cpus", cfg.background_cpus},
        {"worker_thread", cfg.worker_thread},
        {"worker_poll_interval_us", cfg.worker_poll_interval_us},
    };
    detail::write_throttle_json(j["throttle"], cfg.throttle);
}

void from_json(const nlohmann::json& j, Iceoryx2LoggerConfig& out) noexcept {
    if (!j.is_object()) {
        return;
    }
    Iceoryx2LoggerConfig parsed = out;
    if (!core::detail::read_optional_string(j, "service_name", parsed.service_name) ||
        !detail::read_optional_app_id(j, "app_id", parsed.app_id) ||
        !core::detail::read_optional_unsigned(j, "max_subscribers", parsed.max_subscribers) ||
        !core::detail::read_optional_unsigned(j, "history_size", parsed.history_size) ||
        !detail::read_optional_level(j, "initial_level", parsed.initial_level) ||
        !detail::read_optional_throttle(j, "throttle", parsed.throttle) ||
        !detail::read_optional_spam(j, "spam_protection", parsed.spam_protection) ||
        !detail::read_optional_cpu_set(j, "background_cpus", parsed.background_cpus) ||
        !detail::read_optional_worker(j, "worker_thread", parsed.worker_thread) ||
        !detail::read_optional_poll(j, "worker_poll_interval_us", parsed.worker_poll_interval_us)) {
        return;
    }
    if (!parsed.validate().has_value()) {
        return;
    }
    out = std::move(parsed);
}

} // namespace nexigen::logging
