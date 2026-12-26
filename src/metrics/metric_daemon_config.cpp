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

#include "generated/json_schema_validation.hpp"
#include "metric_config_validation.hpp"

namespace nexigen::metrics {

core::Status MetricDaemonConfig::validate() const noexcept {
    return config_validation::metric_daemon_config_status(*this);
}

core::Result<ValidatedMetricDaemonConfig>
make_validated_metric_daemon_config(const MetricDaemonConfig& config,
                                    std::string_view* failure_field) noexcept {
    if (const core::Status valid =
            config_validation::metric_daemon_config_status(config, failure_field);
        !valid) {
        return std::unexpected(valid.error());
    }
    ValidatedMetricDaemonConfig out;
    out.service_name_ = config.service_name;
    out.storage_directory_ = config.storage_directory;
    out.max_storage_mb_ = config.max_storage_mb;
    out.batch_flush_interval_ms_ = config.batch_flush_interval_ms;
    out.max_metrics_ = config.max_metrics;
    out.bg_cpu_affinity_ = config.bg_cpu_affinity;
    return out;
}

std::string ValidatedMetricDaemonConfig::to_string() const {
    std::string out = "MetricDaemonConfig(service=" + service_name_;
    out += ", storage=" + storage_directory_;
    out += ", max_storage_mb=" + std::to_string(max_storage_mb_);
    out += ", flush_interval_ms=" + std::to_string(batch_flush_interval_ms_);
    out += ", max_metrics=" + std::to_string(max_metrics_);
    out += ", bg_affinity=" + bg_cpu_affinity_.to_string() + ")";
    return out;
}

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
    generated_json_schema::ValidationFailure failure{};
    const bool schema_ok = generated_json_schema::validate_metric_daemon_config_partial(j, failure);
    if (!schema_ok) {
        static_cast<void>(failure.path);
        static_cast<void>(failure.keyword);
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
