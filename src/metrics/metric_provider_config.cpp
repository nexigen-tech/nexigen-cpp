// nexigen::metrics — provider config builder, diagnostics and validated JSON.
#include <string>
#include <nexigen/metrics/metric_provider_config.hpp>

#include <chrono>
#include <cstdint>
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

namespace {
std::string_view stable_failure_path(const char* path) noexcept {
    static thread_local std::string storage;
    storage.assign(path != nullptr ? path : "");
    return storage;
}
} // namespace

MetricCapacityConfig::Builder::Builder(const MetricCapacityConfig& seed) noexcept
    : max_meters_(seed.max_meters_), max_counters_(seed.max_counters_),
      max_gauges_(seed.max_gauges_), max_states_(seed.max_states_),
      max_statistics_(seed.max_statistics_),
      max_explicit_histograms_(seed.max_explicit_histograms_),
      max_exponential_histograms_(seed.max_exponential_histograms_),
      max_observable_counters_(seed.max_observable_counters_) {}

MetricCapacityConfig::Builder&
MetricCapacityConfig::Builder::set_max_meters(std::uint32_t value) noexcept {
    max_meters_ = value;
    return *this;
}
MetricCapacityConfig::Builder&
MetricCapacityConfig::Builder::set_max_counters(std::uint32_t value) noexcept {
    max_counters_ = value;
    return *this;
}
MetricCapacityConfig::Builder&
MetricCapacityConfig::Builder::set_max_gauges(std::uint32_t value) noexcept {
    max_gauges_ = value;
    return *this;
}
MetricCapacityConfig::Builder&
MetricCapacityConfig::Builder::set_max_states(std::uint32_t value) noexcept {
    max_states_ = value;
    return *this;
}
MetricCapacityConfig::Builder&
MetricCapacityConfig::Builder::set_max_statistics(std::uint32_t value) noexcept {
    max_statistics_ = value;
    return *this;
}
MetricCapacityConfig::Builder&
MetricCapacityConfig::Builder::set_max_explicit_histograms(std::uint32_t value) noexcept {
    max_explicit_histograms_ = value;
    return *this;
}
MetricCapacityConfig::Builder&
MetricCapacityConfig::Builder::set_max_exponential_histograms(std::uint32_t value) noexcept {
    max_exponential_histograms_ = value;
    return *this;
}
MetricCapacityConfig::Builder&
MetricCapacityConfig::Builder::set_max_observable_counters(std::uint32_t value) noexcept {
    max_observable_counters_ = value;
    return *this;
}

core::Result<MetricCapacityConfig>
MetricCapacityConfig::Builder::build(std::string_view* failure_field) const noexcept {
    MetricCapacityConfig out;
    out.max_meters_ = max_meters_;
    out.max_counters_ = max_counters_;
    out.max_gauges_ = max_gauges_;
    out.max_states_ = max_states_;
    out.max_statistics_ = max_statistics_;
    out.max_explicit_histograms_ = max_explicit_histograms_;
    out.max_exponential_histograms_ = max_exponential_histograms_;
    out.max_observable_counters_ = max_observable_counters_;
    if (const std::string_view reason = config_validation::metric_capacity_config_error(out);
        !reason.empty()) {
        if (failure_field != nullptr) {
            *failure_field = reason;
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return out;
}

core::Result<MetricCapacityConfig>
MetricCapacityConfig::from_json(const nlohmann::json& j, std::string_view* failure_field) noexcept {
    if (!j.is_object()) {
        if (failure_field != nullptr) {
            *failure_field = "document";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    Builder builder;
    std::uint32_t meters = 16;
    std::uint32_t counters = 64;
    std::uint32_t gauges = 64;
    std::uint32_t states = 16;
    std::uint32_t statistics = 32;
    std::uint32_t explicit_histograms = 16;
    std::uint32_t exponential_histograms = 8;
    std::uint32_t observable_counters = 64;
    const bool ok =
        core::json_field::read_optional_unsigned(j, "max_meters", meters) &&
        core::json_field::read_optional_unsigned(j, "max_counters", counters) &&
        core::json_field::read_optional_unsigned(j, "max_gauges", gauges) &&
        core::json_field::read_optional_unsigned(j, "max_states", states) &&
        core::json_field::read_optional_unsigned(j, "max_statistics", statistics) &&
        core::json_field::read_optional_unsigned(j, "max_explicit_histograms",
                                                 explicit_histograms) &&
        core::json_field::read_optional_unsigned(j, "max_exponential_histograms",
                                                 exponential_histograms) &&
        core::json_field::read_optional_unsigned(j, "max_observable_counters", observable_counters);
    if (!ok) {
        if (failure_field != nullptr) {
            *failure_field = "capacity";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    builder.set_max_meters(meters)
        .set_max_counters(counters)
        .set_max_gauges(gauges)
        .set_max_states(states)
        .set_max_statistics(statistics)
        .set_max_explicit_histograms(explicit_histograms)
        .set_max_exponential_histograms(exponential_histograms)
        .set_max_observable_counters(observable_counters);
    return builder.build(failure_field);
}

void to_json(nlohmann::json& j, const MetricCapacityConfig& capacity) {
    j = nlohmann::json{
        {"max_meters", capacity.max_meters()},
        {"max_counters", capacity.max_counters()},
        {"max_gauges", capacity.max_gauges()},
        {"max_states", capacity.max_states()},
        {"max_statistics", capacity.max_statistics()},
        {"max_explicit_histograms", capacity.max_explicit_histograms()},
        {"max_exponential_histograms", capacity.max_exponential_histograms()},
        {"max_observable_counters", capacity.max_observable_counters()},
    };
}

std::string MetricCapacityConfig::to_string() const {
    return std::format("MetricCapacityConfig(max_meters={}, max_counters={}, max_gauges={}, "
                       "max_states={}, max_statistics={}, max_explicit_histograms={}, "
                       "max_exponential_histograms={}, max_observable_counters={})",
                       max_meters_, max_counters_, max_gauges_, max_states_, max_statistics_,
                       max_explicit_histograms_, max_exponential_histograms_,
                       max_observable_counters_);
}

namespace detail {

std::uint64_t registry_block_bytes(const ValidatedMetricProviderConfig& config) noexcept {
    return registry_block_bytes(config.capacity());
}

} // namespace detail

ValidatedMetricProviderConfig::Builder&
ValidatedMetricProviderConfig::Builder::set_collect_interval(
    std::chrono::nanoseconds value) noexcept {
    collect_interval_ = value;
    return *this;
}

ValidatedMetricProviderConfig::Builder& ValidatedMetricProviderConfig::Builder::set_background_cpus(
    nexigen::runtime::CpuSet value) noexcept {
    background_cpus_ = std::move(value);
    return *this;
}

ValidatedMetricProviderConfig::Builder&
ValidatedMetricProviderConfig::Builder::set_capacity(MetricCapacityConfig value) noexcept {
    capacity_ = value;
    return *this;
}

ValidatedMetricProviderConfig::Builder&
ValidatedMetricProviderConfig::Builder::set_publish_unchanged(bool value) noexcept {
    publish_unchanged_ = value;
    return *this;
}

core::Result<ValidatedMetricProviderConfig>
ValidatedMetricProviderConfig::Builder::build(std::string_view* failure_field) const noexcept {
    ValidatedMetricProviderConfig out;
    out.collect_interval_ = collect_interval_;
    out.background_cpus_ = background_cpus_;
    out.capacity_ = capacity_;
    out.publish_unchanged_ = publish_unchanged_;
    if (const core::Status valid =
            config_validation::metric_provider_config_status(out, failure_field);
        !valid) {
        return std::unexpected(valid.error());
    }
    return out;
}

std::string ValidatedMetricProviderConfig::to_string() const {
    return std::format("MetricProviderConfig(collect_interval_ns={}, background_cpus={}, "
                       "max_meters={}, max_counters={}, max_gauges={}, max_states={}, "
                       "max_statistics={}, max_explicit_histograms={}, "
                       "max_exponential_histograms={}, max_observable_counters={}, "
                       "publish_unchanged={})",
                       collect_interval_.count(), background_cpus_.to_string(),
                       capacity_.max_meters(), capacity_.max_counters(), capacity_.max_gauges(),
                       capacity_.max_states(), capacity_.max_statistics(),
                       capacity_.max_explicit_histograms(), capacity_.max_exponential_histograms(),
                       capacity_.max_observable_counters(), publish_unchanged_);
}

void to_json(nlohmann::json& j, const ValidatedMetricProviderConfig& config) {
    const MetricCapacityConfig& capacity = config.capacity();
    j = nlohmann::json{
        {"collect_interval_ns", config.collect_interval().count()},
        {"background_cpus", config.background_cpus()},
        {"max_meters", capacity.max_meters()},
        {"max_counters", capacity.max_counters()},
        {"max_gauges", capacity.max_gauges()},
        {"max_states", capacity.max_states()},
        {"max_statistics", capacity.max_statistics()},
        {"max_explicit_histograms", capacity.max_explicit_histograms()},
        {"max_exponential_histograms", capacity.max_exponential_histograms()},
        {"max_observable_counters", capacity.max_observable_counters()},
        {"publish_unchanged", config.publish_unchanged()},
    };
}

core::Result<ValidatedMetricProviderConfig>
ValidatedMetricProviderConfig::from_json(const nlohmann::json& j,
                                         std::string_view* failure_field) noexcept {
    if (!j.is_object()) {
        if (failure_field != nullptr) {
            *failure_field = "document";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    generated_json_schema::ValidationFailure failure{};
    if (!generated_json_schema::validate_metric_provider_config_partial(j, failure)) {
        if (failure_field != nullptr) {
            static_cast<void>(failure.keyword);
            *failure_field = stable_failure_path(failure.path);
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    auto capacity = MetricCapacityConfig::from_json(j, failure_field);
    if (!capacity) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    Builder builder;
    std::int64_t interval = 0;
    core::json_field::read_signed(j, "collect_interval_ns", interval);
    builder.set_collect_interval(std::chrono::nanoseconds{interval});
    nexigen::runtime::CpuSet cpus{};
    if (const auto it = j.find("background_cpus"); it != j.end()) {
        if (!nexigen::runtime::parse_cpu_set_json(*it, cpus)) {
            if (failure_field != nullptr) {
                *failure_field = "background_cpus";
            }
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
    }
    builder.set_background_cpus(cpus);
    builder.set_capacity(std::move(*capacity));
    bool publish = true;
    core::json_field::read_bool(j, "publish_unchanged", publish);
    builder.set_publish_unchanged(publish);
    return builder.build(failure_field);
}

} // namespace nexigen::metrics
