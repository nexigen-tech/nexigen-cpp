// nexigen::logging — cold-path JSON serialization for ConsoleLoggerConfig
// (spec logging/console-logger, logging/config-json).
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

#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/logging/console_logger_config.hpp>
#include <nexigen/core/log_level.hpp>

namespace nexigen::logging {

void to_json(nlohmann::json& j, const ConsoleLoggerConfig& cfg) {
    j = nlohmann::json{
        {"initial_level", std::string(to_string(cfg.initial_level))},
        {"background_cpus", cfg.background_cpus},
        {"worker_thread", cfg.worker_thread},
        {"worker_poll_interval_us", cfg.worker_poll_interval_us},
        {"spam_protection", cfg.spam_protection},
    };
}

void from_json(const nlohmann::json& j, ConsoleLoggerConfig& out) noexcept {
    if (!j.is_object()) {
        return;
    }
    ConsoleLoggerConfig parsed = out;
    if (!detail::read_optional_level(j, "initial_level", parsed.initial_level) ||
        !detail::read_optional_cpu_set(j, "background_cpus", parsed.background_cpus) ||
        !detail::read_optional_worker(j, "worker_thread", parsed.worker_thread) ||
        !detail::read_optional_poll(j, "worker_poll_interval_us", parsed.worker_poll_interval_us) ||
        !detail::read_optional_spam(j, "spam_protection", parsed.spam_protection)) {
        return;
    }
    out = parsed;
}

} // namespace nexigen::logging
