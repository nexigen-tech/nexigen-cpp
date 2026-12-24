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

#include <nexigen/core/json_field.hpp>
#include <nexigen/runtime/thread_management_json.hpp>
#include <nexigen/metrics/detail/kind_registry.hpp>
#include <nexigen/metrics/detail/layout.hpp>

namespace nexigen::metrics {

std::string MetricProviderConfig::to_string() const {
    return std::format("MetricProviderConfig(collect_interval_ns={}, background_cpus={}, "
                       "max_meters={}, max_counters={}, max_gauges={}, max_states={}, "
                       "max_statistics={}, max_explicit_histograms={}, "
                       "max_exponential_histograms={}, max_observable_counters={}, "
                       "publish_unchanged={})",
                       collect_interval.count(), background_cpus.to_string(), max_meters,
                       max_counters, max_gauges, max_states, max_statistics,
                       max_explicit_histograms, max_exponential_histograms, max_observable_counters,
                       publish_unchanged);
}

core::Status MetricProviderConfig::validate() const noexcept {
    const std::uint32_t capacities[metric_kind_count] = {max_counters,
                                                         max_gauges,
                                                         max_statistics,
                                                         max_explicit_histograms,
                                                         max_exponential_histograms,
                                                         max_states,
                                                         max_observable_counters};
    std::uint64_t total = 0U;
    for (const std::uint32_t capacity : capacities) {
        if (capacity > max_instruments_per_kind) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        total += capacity;
    }
    if (total > std::numeric_limits<std::uint32_t>::max()) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    if (detail::registry_block_bytes(*this) > detail::max_registry_block_bytes) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return {};
}

std::string to_string(const MetricProviderConfig& config) {
    return config.to_string();
}

void to_json(nlohmann::json& j, const MetricProviderConfig& config) {
    j = nlohmann::json{
        {"collect_interval_ns", config.collect_interval.count()},
        {"background_cpus", config.background_cpus},
        {"max_meters", config.max_meters},
        {"max_counters", config.max_counters},
        {"max_gauges", config.max_gauges},
        {"max_states", config.max_states},
        {"max_statistics", config.max_statistics},
        {"max_explicit_histograms", config.max_explicit_histograms},
        {"max_exponential_histograms", config.max_exponential_histograms},
        {"max_observable_counters", config.max_observable_counters},
        {"publish_unchanged", config.publish_unchanged},
    };
}

void from_json(const nlohmann::json& j, MetricProviderConfig& out) noexcept {
    if (!j.is_object()) {
        return;
    }
    std::int64_t interval = out.collect_interval.count();
    core::detail::read_signed(j, "collect_interval_ns", interval);
    out.collect_interval = std::chrono::nanoseconds{interval};
    // Background placement is app-level; legacy `core_mask`/`worker_thread`
    // keys are ignored.
    nexigen::runtime::CpuSet cpus = out.background_cpus;
    if (const auto it = j.find("background_cpus"); it != j.end()) {
        static_cast<void>(nexigen::runtime::parse_cpu_set_json(*it, cpus));
    }
    out.background_cpus = cpus;
    core::detail::read_unsigned(j, "max_meters", out.max_meters);
    core::detail::read_unsigned(j, "max_counters", out.max_counters);
    core::detail::read_unsigned(j, "max_gauges", out.max_gauges);
    core::detail::read_unsigned(j, "max_states", out.max_states);
    core::detail::read_unsigned(j, "max_statistics", out.max_statistics);
    core::detail::read_unsigned(j, "max_explicit_histograms", out.max_explicit_histograms);
    core::detail::read_unsigned(j, "max_exponential_histograms", out.max_exponential_histograms);
    core::detail::read_unsigned(j, "max_observable_counters", out.max_observable_counters);
    static_cast<void>(core::detail::read_bool(j, "publish_unchanged", out.publish_unchanged));
}

} // namespace nexigen::metrics
