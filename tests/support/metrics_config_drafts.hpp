#pragma once
#include <chrono>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <nlohmann/json.hpp>
#include <nexigen/core/result.hpp>
#if __has_include(<nexigen/metrics/iceoryx2_metric_sink_config.hpp>) && \
    __has_include(<nexigen/metrics/metric_daemon_config.hpp>)
#include <nexigen/metrics/iceoryx2_metric_sink_config.hpp>
#include <nexigen/metrics/metric_daemon_config.hpp>
#define NEXIGEN_TEST_SUPPORT_METRICS_COM 1
#else
#define NEXIGEN_TEST_SUPPORT_METRICS_COM 0
#endif
#include <nexigen/metrics/metric_provider_config.hpp>
#include <nexigen/metrics/metrics_settings.hpp>

namespace nexigen::metrics {
struct MetricCapacityConfigDraft {
    std::uint32_t max_meters{16};
    std::uint32_t max_counters{64};
    std::uint32_t max_gauges{64};
    std::uint32_t max_states{16};
    std::uint32_t max_statistics{32};
    std::uint32_t max_explicit_histograms{16};
    std::uint32_t max_exponential_histograms{8};
    std::uint32_t max_observable_counters{64};

    MetricCapacityConfigDraft& operator=(const MetricCapacityConfig& cfg) noexcept {
        max_meters = cfg.max_meters();
        max_counters = cfg.max_counters();
        max_gauges = cfg.max_gauges();
        max_states = cfg.max_states();
        max_statistics = cfg.max_statistics();
        max_explicit_histograms = cfg.max_explicit_histograms();
        max_exponential_histograms = cfg.max_exponential_histograms();
        max_observable_counters = cfg.max_observable_counters();
        return *this;
    }
    [[nodiscard]] core::Result<MetricCapacityConfig>
    try_build(std::string_view* failure = nullptr) const noexcept {
        MetricCapacityConfig::Builder builder;
        builder.set_max_meters(max_meters)
            .set_max_counters(max_counters)
            .set_max_gauges(max_gauges)
            .set_max_states(max_states)
            .set_max_statistics(max_statistics)
            .set_max_explicit_histograms(max_explicit_histograms)
            .set_max_exponential_histograms(max_exponential_histograms)
            .set_max_observable_counters(max_observable_counters);
        return builder.build(failure);
    }
    [[nodiscard]] std::string to_string() const {
        auto v = try_build();
        return v ? v->to_string() : std::string{"invalid"};
    }
};
inline std::string to_string(const MetricCapacityConfigDraft& c) {
    return c.to_string();
}

struct MetricProviderDraft;
#if NEXIGEN_TEST_SUPPORT_METRICS_COM
struct MetricDaemonDraft;
struct MetricSinkDraft;
#endif
} // namespace nexigen::metrics

namespace nexigen::test_support {
inline void copy_metric_provider(const metrics::ValidatedMetricProviderConfig&,
                                 metrics::MetricProviderDraft&) noexcept;
#if NEXIGEN_TEST_SUPPORT_METRICS_COM
inline void copy_metric_daemon(const metrics::ValidatedMetricDaemonConfig&,
                               metrics::MetricDaemonDraft&) noexcept;
inline void copy_metric_sink(const metrics::ValidatedIceoryx2MetricSinkConfig&,
                             metrics::MetricSinkDraft&) noexcept;
#endif
} // namespace nexigen::test_support
namespace nexigen::metrics {
struct MetricProviderDraft {
    std::chrono::nanoseconds collect_interval{0};
    nexigen::runtime::CpuSet background_cpus{};
    MetricCapacityConfigDraft capacity{};
    bool publish_unchanged{true};
    static constexpr std::uint32_t max_instruments_per_kind =
        ValidatedMetricProviderConfig::max_instruments_per_kind;
    [[nodiscard]] core::Result<ValidatedMetricProviderConfig>
    build(std::string_view* f = nullptr) const noexcept {
        auto capacity_cfg = capacity.try_build(f);
        if (!capacity_cfg) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        ValidatedMetricProviderConfig::Builder b;
        b.set_collect_interval(collect_interval)
            .set_background_cpus(background_cpus)
            .set_capacity(std::move(*capacity_cfg))
            .set_publish_unchanged(publish_unchanged);
        return b.build(f);
    }
    [[nodiscard]] core::Status validate(std::string_view* f = nullptr) const noexcept {
        auto r = build(f);
        return r ? core::Status{} : core::Status{std::unexpected(r.error())};
    }
    [[nodiscard]] std::string to_string() const {
        auto v = build();
        return v ? v->to_string() : std::string{"invalid"};
    }
    operator ValidatedMetricProviderConfig() const {
        auto v = build();
        return *v;
    }
};
inline std::string to_string(const MetricProviderDraft& c) {
    return c.to_string();
}
inline void to_json(nlohmann::json& j, const MetricProviderDraft& c) {
    auto v = c.build();
    if (v)
        nexigen::metrics::to_json(j, *v);
    else
        j = nlohmann::json::object();
}
inline void from_json(const nlohmann::json& j, MetricProviderDraft& o) noexcept {
    if (!j.is_object()) {
        return;
    }
    nlohmann::json merged = nlohmann::json::object();
    to_json(merged, o);
    for (auto it = j.begin(); it != j.end(); ++it) {
        merged[it.key()] = *it;
    }
    auto v = ValidatedMetricProviderConfig::from_json(merged);
    if (!v) {
        return;
    }
    test_support::copy_metric_provider(*v, o);
}
inline core::Result<ValidatedMetricProviderConfig>
make_validated_metric_provider_config(const MetricProviderDraft& c,
                                      std::string_view* f = nullptr) noexcept {
    return c.build(f);
}

#if NEXIGEN_TEST_SUPPORT_METRICS_COM
struct MetricDaemonDraft {
    std::string service_name{com::run_scoped_service("Metrics", "Nexigen/Metrics/nexigen")};
    std::string storage_directory{"/var/log/nexigen/metrics"};
    std::uint64_t max_storage_mb{50};
    std::uint32_t batch_flush_interval_ms{500};
    std::uint32_t max_metrics{256};
    nexigen::runtime::ThreadSpec bg_cpu_affinity{};
    [[nodiscard]] core::Result<ValidatedMetricDaemonConfig>
    build(std::string_view* f = nullptr) const noexcept {
        ValidatedMetricDaemonConfig::Builder b;
        b.set_service_name(service_name)
            .set_storage_directory(storage_directory)
            .set_max_storage_mb(max_storage_mb)
            .set_batch_flush_interval_ms(batch_flush_interval_ms)
            .set_max_metrics(max_metrics)
            .set_bg_cpu_affinity(bg_cpu_affinity);
        return b.build(f);
    }
    [[nodiscard]] core::Status validate(std::string_view* f = nullptr) const noexcept {
        auto r = build(f);
        return r ? core::Status{} : core::Status{std::unexpected(r.error())};
    }
    [[nodiscard]] std::string to_string() const {
        auto v = build();
        return v ? v->to_string() : std::string{"invalid"};
    }
    operator ValidatedMetricDaemonConfig() const {
        auto v = build();
        return *v;
    }
};
inline std::string to_string(const MetricDaemonDraft& c) {
    return c.to_string();
}
inline void to_json(nlohmann::json& j, const MetricDaemonDraft& c) {
    auto v = c.build();
    if (v)
        nexigen::metrics::to_json(j, *v);
    else
        j = nlohmann::json::object();
}
inline void from_json(const nlohmann::json& j, MetricDaemonDraft& o) noexcept {
    if (!j.is_object()) {
        return;
    }
    nlohmann::json merged = nlohmann::json::object();
    to_json(merged, o);
    for (auto it = j.begin(); it != j.end(); ++it) {
        merged[it.key()] = *it;
    }
    auto v = ValidatedMetricDaemonConfig::from_json(merged);
    if (!v) {
        return;
    }
    test_support::copy_metric_daemon(*v, o);
}
inline core::Result<ValidatedMetricDaemonConfig>
make_validated_metric_daemon_config(const MetricDaemonDraft& c,
                                    std::string_view* f = nullptr) noexcept {
    return c.build(f);
}

struct MetricSinkDraft {
    core::AppId app_id{core::AppId::from_literal("NEXG")};
    std::string service_name{com::run_scoped_service("Metrics", "Nexigen/Metrics/nexigen")};
    std::uint64_t subscriber_max_buffer_size{256};
    [[nodiscard]] core::Result<ValidatedIceoryx2MetricSinkConfig>
    build(std::string_view* f = nullptr) const noexcept {
        ValidatedIceoryx2MetricSinkConfig::Builder b;
        b.set_app_id(app_id)
            .set_service_name(service_name)
            .set_subscriber_max_buffer_size(subscriber_max_buffer_size);
        return b.build(f);
    }
    [[nodiscard]] core::Status validate(std::string_view* f = nullptr) const noexcept {
        auto r = build(f);
        return r ? core::Status{} : core::Status{std::unexpected(r.error())};
    }
    [[nodiscard]] std::string to_string() const {
        auto v = build();
        return v ? v->to_string() : std::string{"invalid"};
    }
    operator ValidatedIceoryx2MetricSinkConfig() const {
        auto v = build();
        return *v;
    }
};
inline std::string to_string(const MetricSinkDraft& c) {
    return c.to_string();
}
inline void to_json(nlohmann::json& j, const MetricSinkDraft& c) {
    auto v = c.build();
    if (v)
        nexigen::metrics::to_json(j, *v);
    else
        j = nlohmann::json::object();
}
inline void from_json(const nlohmann::json& j, MetricSinkDraft& o) noexcept {
    if (!j.is_object()) {
        return;
    }
    nlohmann::json merged = nlohmann::json::object();
    to_json(merged, o);
    for (auto it = j.begin(); it != j.end(); ++it) {
        merged[it.key()] = *it;
    }
    auto v = ValidatedIceoryx2MetricSinkConfig::from_json(merged);
    if (!v) {
        return;
    }
    test_support::copy_metric_sink(*v, o);
}
inline core::Result<ValidatedIceoryx2MetricSinkConfig>
make_validated_iceoryx2_metric_sink_config(const MetricSinkDraft& c,
                                           std::string_view* f = nullptr) noexcept {
    return c.build(f);
}
#endif
} // namespace nexigen::metrics
namespace nexigen::test_support {
inline void copy_metric_provider(const metrics::ValidatedMetricProviderConfig& v,
                                 metrics::MetricProviderDraft& d) noexcept {
    d.collect_interval = v.collect_interval();
    d.background_cpus = v.background_cpus();
    d.capacity = v.capacity();
    d.publish_unchanged = v.publish_unchanged();
}
#if NEXIGEN_TEST_SUPPORT_METRICS_COM
inline void copy_metric_daemon(const metrics::ValidatedMetricDaemonConfig& v,
                               metrics::MetricDaemonDraft& d) noexcept {
    d.service_name = v.service_name();
    d.storage_directory = v.storage_directory();
    d.max_storage_mb = v.max_storage_mb();
    d.batch_flush_interval_ms = v.batch_flush_interval_ms();
    d.max_metrics = v.max_metrics();
    d.bg_cpu_affinity = v.bg_cpu_affinity();
}
inline void copy_metric_sink(const metrics::ValidatedIceoryx2MetricSinkConfig& v,
                             metrics::MetricSinkDraft& d) noexcept {
    d.app_id = v.app_id();
    d.service_name = v.service_name();
    d.subscriber_max_buffer_size = v.subscriber_max_buffer_size();
}
#endif
} // namespace nexigen::test_support

#undef NEXIGEN_TEST_SUPPORT_METRICS_COM
