// nexigen::metrics — provider configuration validation, diagnostics and JSON
// (design D2; spec metrics/metric-provider).
//
// Everything here is cold path: `validate()` runs once before allocation and
// the rest is diagnostics-only. No recording or harvesting path calls into this
// unit.
#include <nexigen/metrics/metric_provider_config.hpp>

#include <chrono>
#include <format>
#include <limits>
#include <string_view>
#include <utility>

#include <nexigen/core/json_field.hpp>
#include <nexigen/runtime/thread_management_json.hpp>
#include <nexigen/metrics/detail/kind_registry.hpp>
#include <nexigen/metrics/detail/layout.hpp>

#include "generated/json_schema_validation.hpp"
#include "metric_config_validation.hpp"

namespace nexigen::metrics {

std::string MetricCapacityConfig::to_string() const {
    return std::format("MetricCapacityConfig(max_meters={}, max_counters={}, max_gauges={}, "
                       "max_states={}, max_statistics={}, max_explicit_histograms={}, "
                       "max_exponential_histograms={}, max_observable_counters={})",
                       max_meters, max_counters, max_gauges, max_states, max_statistics,
                       max_explicit_histograms, max_exponential_histograms,
                       max_observable_counters);
}

std::string MetricProviderConfig::to_string() const {
    return std::format("MetricProviderConfig(collect_interval_ns={}, background_cpus={}, "
                       "max_meters={}, max_counters={}, max_gauges={}, max_states={}, "
                       "max_statistics={}, max_explicit_histograms={}, "
                       "max_exponential_histograms={}, max_observable_counters={}, "
                       "publish_unchanged={})",
                       collect_interval.count(), background_cpus.to_string(), capacity.max_meters,
                       capacity.max_counters, capacity.max_gauges, capacity.max_states,
                       capacity.max_statistics, capacity.max_explicit_histograms,
                       capacity.max_exponential_histograms, capacity.max_observable_counters,
                       publish_unchanged);
}

std::string ValidatedMetricProviderConfig::to_string() const {
    return std::format("MetricProviderConfig(collect_interval_ns={}, background_cpus={}, "
                       "max_meters={}, max_counters={}, max_gauges={}, max_states={}, "
                       "max_statistics={}, max_explicit_histograms={}, "
                       "max_exponential_histograms={}, max_observable_counters={}, "
                       "publish_unchanged={})",
                       collect_interval_.count(), background_cpus_.to_string(),
                       capacity_.max_meters, capacity_.max_counters, capacity_.max_gauges,
                       capacity_.max_states, capacity_.max_statistics,
                       capacity_.max_explicit_histograms, capacity_.max_exponential_histograms,
                       capacity_.max_observable_counters, publish_unchanged_);
}

core::Status MetricProviderConfig::validate() const noexcept {
    return config_validation::metric_provider_config_status(*this);
}

core::Result<ValidatedMetricProviderConfig>
make_validated_metric_provider_config(const MetricProviderConfig& config,
                                      std::string_view* failure_field) noexcept {
    if (const core::Status valid =
            config_validation::metric_provider_config_status(config, failure_field);
        !valid) {
        return std::unexpected(valid.error());
    }
    ValidatedMetricProviderConfig out;
    out.collect_interval_ = config.collect_interval;
    out.background_cpus_ = config.background_cpus;
    out.capacity_ = config.capacity;
    out.publish_unchanged_ = config.publish_unchanged;
    return out;
}

std::string to_string(const MetricProviderConfig& config) {
    return config.to_string();
}

void to_json(nlohmann::json& j, const MetricProviderConfig& config) {
    j = nlohmann::json{
        {"collect_interval_ns", config.collect_interval.count()},
        {"background_cpus", config.background_cpus},
        {"max_meters", config.capacity.max_meters},
        {"max_counters", config.capacity.max_counters},
        {"max_gauges", config.capacity.max_gauges},
        {"max_states", config.capacity.max_states},
        {"max_statistics", config.capacity.max_statistics},
        {"max_explicit_histograms", config.capacity.max_explicit_histograms},
        {"max_exponential_histograms", config.capacity.max_exponential_histograms},
        {"max_observable_counters", config.capacity.max_observable_counters},
        {"publish_unchanged", config.publish_unchanged},
    };
}

void from_json(const nlohmann::json& j, MetricProviderConfig& out) noexcept {
    if (!j.is_object()) {
        return;
    }
    generated_json_schema::ValidationFailure failure{};
    const bool schema_ok =
        generated_json_schema::validate_metric_provider_config_partial(j, failure);
    if (!schema_ok) {
        static_cast<void>(failure.path);
        static_cast<void>(failure.keyword);
        return;
    }
    MetricProviderConfig parsed = out;
    std::int64_t interval = parsed.collect_interval.count();
    core::detail::read_signed(j, "collect_interval_ns", interval);
    parsed.collect_interval = std::chrono::nanoseconds{interval};
    // Background placement is app-level; legacy `core_mask`/`worker_thread`
    // keys are ignored.
    nexigen::runtime::CpuSet cpus = parsed.background_cpus;
    if (const auto it = j.find("background_cpus"); it != j.end()) {
        static_cast<void>(nexigen::runtime::parse_cpu_set_json(*it, cpus));
    }
    parsed.background_cpus = cpus;
    core::detail::read_unsigned(j, "max_meters", parsed.capacity.max_meters);
    core::detail::read_unsigned(j, "max_counters", parsed.capacity.max_counters);
    core::detail::read_unsigned(j, "max_gauges", parsed.capacity.max_gauges);
    core::detail::read_unsigned(j, "max_states", parsed.capacity.max_states);
    core::detail::read_unsigned(j, "max_statistics", parsed.capacity.max_statistics);
    core::detail::read_unsigned(j, "max_explicit_histograms",
                                parsed.capacity.max_explicit_histograms);
    core::detail::read_unsigned(j, "max_exponential_histograms",
                                parsed.capacity.max_exponential_histograms);
    core::detail::read_unsigned(j, "max_observable_counters",
                                parsed.capacity.max_observable_counters);
    static_cast<void>(core::detail::read_bool(j, "publish_unchanged", parsed.publish_unchanged));
    out = std::move(parsed);
}

} // namespace nexigen::metrics
