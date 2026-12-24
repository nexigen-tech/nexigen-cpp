// nexigen::metrics — cold-path JSON serialization for MetricDaemonConfig
// (spec metrics/metrics-daemon; change refactor-complexity-hotspots).
//
// Strictly non-throwing under `JSON_NOEXCEPTION=1`: the object is parsed into a
// local and assigned only on success. Retired HTTP keys are ignored as unknown
// fields.
// nlohmann/json headers trigger -Wnull-dereference under -O3 (pre-existing
// upstream issue). Suppress for this TU only — the JSON code is cold-path.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnull-dereference"
#include <nlohmann/json.hpp>
#pragma GCC diagnostic pop

#include <string>
#include <utility>

#include <nexigen/core/json_field.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/runtime/thread_management_json.hpp>
#include <nexigen/metrics/metric_daemon_config.hpp>

namespace nexigen::metrics {

void to_json(nlohmann::json& j, const MetricDaemonConfig& config) {
    j = nlohmann::json{
        {"service_name", config.service_name},
        {"storage_directory", config.storage_directory},
        {"max_storage_mb", config.max_storage_mb},
        {"batch_flush_interval_ms", config.batch_flush_interval_ms},
        {"max_metrics", config.max_metrics},
        {"bg_cpu_affinity", config.bg_cpu_affinity},
    };
}

void from_json(const nlohmann::json& j, MetricDaemonConfig& out) noexcept {
    if (!j.is_object()) {
        return;
    }
    MetricDaemonConfig parsed{};
    core::detail::read_string(j, "service_name", parsed.service_name);
    core::detail::read_string(j, "storage_directory", parsed.storage_directory);
    core::detail::read_unsigned(j, "max_storage_mb", parsed.max_storage_mb);
    core::detail::read_unsigned(j, "batch_flush_interval_ms", parsed.batch_flush_interval_ms);
    core::detail::read_unsigned(j, "max_metrics", parsed.max_metrics);
    core::detail::read_object(j, "bg_cpu_affinity",
                              [&parsed](const nlohmann::json& affinity) noexcept {
                                  from_json(affinity, parsed.bg_cpu_affinity);
                              });
    out = std::move(parsed);
}

} // namespace nexigen::metrics
