// nexigen::metrics — MetricDaemonDraft (change add-metrics-daemon;
// spec metrics/metrics-daemon "MetricsDaemon configuration" / diagnostics).

#include "metrics_test_support.hpp"
#include "../support/metrics_config_drafts.hpp"

#include <bit>
#include <string>
#include <type_traits>

#include <nexigen/metrics/com_metric_sink_config.hpp>
#include <nexigen/metrics/metric_daemon_config.hpp>
#include <nexigen/metrics/metric_provider_config.hpp>

namespace {

void test_metric_daemon_config_roundtrip() {
    metrics::MetricDaemonDraft config;
    config.service_name = "nexigen/metrics/stream";
    config.storage_directory = "/tmp/metrics_history";
    config.max_storage_mb = 64;
    config.batch_flush_interval_ms = 250;
    config.max_metrics = 128;
    NX_CHECK(config.bg_cpu_affinity.set_name("metrics-bg").has_value());
    config.bg_cpu_affinity.set_cpus(nexigen::runtime::CpuSet::from_core_mask(1ULL));

    const nlohmann::json j = config;
    NX_CHECK(j.is_object());
    metrics::MetricDaemonDraft parsed;
    metrics::from_json(j, parsed);
    NX_CHECK(parsed.to_string() == config.to_string());
    NX_CHECK(parsed.service_name == config.service_name);
    NX_CHECK(parsed.storage_directory == config.storage_directory);
    NX_CHECK(parsed.max_storage_mb == 64U);
    NX_CHECK(parsed.batch_flush_interval_ms == 250U);
    NX_CHECK(parsed.max_metrics == 128U);
    NX_CHECK(parsed.bg_cpu_affinity == config.bg_cpu_affinity);

    NX_CHECK(metrics::to_string(config) == config.to_string());
    NX_CHECK(std::format("{}", config) == config.to_string());
    NX_CHECK(config.validate().has_value());
}

void test_metric_daemon_config_removed_http_fields() {
    metrics::MetricDaemonDraft config;
    config.service_name = "nexigen/metrics/stream";
    config.storage_directory = "/tmp/metrics_history";
    config.max_storage_mb = 32;
    config.batch_flush_interval_ms = 100;
    config.max_metrics = 64;

    const nlohmann::json serialized = config;
    NX_CHECK(!serialized.contains("bind_address"));
    NX_CHECK(!serialized.contains("port"));
    NX_CHECK(!serialized.contains("endpoint"));
    NX_CHECK(!serialized.contains("enable_http"));
    NX_CHECK(!serialized.contains("http_thread"));

    // @scenario metrics/metrics-daemon#Removed HTTP fields are absent
    const nlohmann::json retired = {
        {"service_name", "nexigen/metrics/retired"},
        {"storage_directory", "/tmp/metrics_retired"},
        {"max_storage_mb", 12U},
        {"batch_flush_interval_ms", 75U},
        {"max_metrics", 16U},
        {"bind_address", "0.0.0.0"},
        {"port", 9200U},
        {"endpoint", "/metrics"},
        {"enable_http", true},
        {"http_thread", {{"name", "retired-http"}}},
    };
    metrics::MetricDaemonDraft parsed;
    metrics::from_json(retired, parsed);
    NX_CHECK(parsed.service_name == "nexigen/metrics/retired");
    NX_CHECK(parsed.storage_directory == "/tmp/metrics_retired");
    NX_CHECK(parsed.max_storage_mb == 12U);
    NX_CHECK(parsed.batch_flush_interval_ms == 75U);
    NX_CHECK(parsed.max_metrics == 16U);
    NX_CHECK(parsed.validate().has_value());
    const nlohmann::json reserialized = parsed;
    NX_CHECK(!reserialized.contains("bind_address"));
    NX_CHECK(!reserialized.contains("port"));
    NX_CHECK(!reserialized.contains("endpoint"));
    NX_CHECK(!reserialized.contains("enable_http"));
    NX_CHECK(!reserialized.contains("http_thread"));
}

void test_metric_daemon_config_validation() {
    metrics::MetricDaemonDraft base;

    auto empty_service = base;
    empty_service.service_name.clear();
    NX_CHECK(!empty_service.validate().has_value());

    auto long_service = base;
    long_service.service_name = std::string(512U, 's');
    NX_CHECK(!long_service.validate().has_value());

    auto empty_storage = base;
    empty_storage.storage_directory.clear();
    NX_CHECK(!empty_storage.validate().has_value());

    auto relative_storage = base;
    relative_storage.storage_directory = "relative/dir";
    NX_CHECK(!relative_storage.validate().has_value());

    auto long_storage = base;
    long_storage.storage_directory = "/" + std::string(511U, 'd');
    NX_CHECK(!long_storage.validate().has_value());

    auto bad_bg_affinity = base;
    NX_CHECK(bad_bg_affinity.bg_cpu_affinity.set_name("metrics-bg").has_value());
    bad_bg_affinity.bg_cpu_affinity.set_apply_mode(std::bit_cast<nexigen::runtime::ThreadApplyMode>(
        static_cast<std::underlying_type_t<nexigen::runtime::ThreadApplyMode>>(99)));
    NX_CHECK(!bad_bg_affinity.validate().has_value());
}

void test_validated_metric_configs() {
    // @scenario metrics/config-api#Valid factories preserve values
    metrics::MetricProviderDraft provider_cfg{};
    provider_cfg.collect_interval = std::chrono::nanoseconds{500};
    provider_cfg.capacity.max_meters = 3U;
    provider_cfg.publish_unchanged = false;
    const auto validated_provider = metrics::make_validated_metric_provider_config(provider_cfg);
    NX_CHECK(validated_provider.has_value());
    if (validated_provider) {
        NX_CHECK(validated_provider->collect_interval() == std::chrono::nanoseconds{500});
        NX_CHECK(validated_provider->capacity().max_meters() == 3U);
        NX_CHECK(!validated_provider->publish_unchanged());
        NX_CHECK(validated_provider->to_string() == provider_cfg.to_string());
    }
    metrics::MetricDaemonDraft daemon_cfg{};
    daemon_cfg.service_name = "Nexigen/Test/MetricConfigDaemon";
    daemon_cfg.storage_directory = "/tmp/nexigen_metric_config";
    daemon_cfg.max_storage_mb = 7;
    daemon_cfg.batch_flush_interval_ms = 42;
    daemon_cfg.max_metrics = 12;
    NX_CHECK(daemon_cfg.bg_cpu_affinity.set_name("drain").has_value());
    const auto validated_daemon = metrics::make_validated_metric_daemon_config(daemon_cfg);
    NX_CHECK(validated_daemon.has_value());
    if (validated_daemon) {
        NX_CHECK(validated_daemon->service_name() == daemon_cfg.service_name);
        NX_CHECK(validated_daemon->storage_directory() == daemon_cfg.storage_directory);
        NX_CHECK(validated_daemon->max_storage_mb() == 7);
        NX_CHECK(validated_daemon->batch_flush_interval_ms() == 42U);
        NX_CHECK(validated_daemon->max_metrics() == 12U);
        NX_CHECK(validated_daemon->bg_cpu_affinity() == daemon_cfg.bg_cpu_affinity);
        NX_CHECK(validated_daemon->to_string() == daemon_cfg.to_string());
    }
    metrics::MetricSinkDraft sink_cfg{};
    sink_cfg.app_id = nexigen::core::AppId::from_literal("LIDR");
    sink_cfg.service_name = "Nexigen/Test/MetricConfigSink";
    sink_cfg.subscriber_max_buffer_size = 9;
    const auto validated_sink = metrics::make_validated_com_metric_sink_config(sink_cfg);
    NX_CHECK(validated_sink.has_value());
    if (validated_sink) {
        NX_CHECK(validated_sink->app_id() == sink_cfg.app_id);
        NX_CHECK(validated_sink->service_name() == sink_cfg.service_name);
        NX_CHECK(validated_sink->subscriber_max_buffer_size() == 9);
        NX_CHECK(validated_sink->to_string() == sink_cfg.to_string());
    }

    // @scenario metrics/config-api#Invalid configs fail atomically
    std::string_view field{};
    auto bad_daemon = daemon_cfg;
    bad_daemon.service_name.clear();
    const auto bad_daemon_result = metrics::make_validated_metric_daemon_config(bad_daemon, &field);
    NX_CHECK(!bad_daemon_result.has_value());
    NX_CHECK(bad_daemon_result.error() == core::ErrorCode::InvalidArgument);
    NX_CHECK(field == "service_name");
    auto bad_storage = daemon_cfg;
    bad_storage.storage_directory = "relative/path";
    field = {};
    const auto bad_storage_result =
        metrics::make_validated_metric_daemon_config(bad_storage, &field);
    NX_CHECK(!bad_storage_result.has_value());
    NX_CHECK(field == "storage_directory");
    auto bad_sink = sink_cfg;
    bad_sink.app_id = nexigen::core::AppId{};
    field = {};
    const auto bad_sink_result = metrics::make_validated_com_metric_sink_config(bad_sink, &field);
    NX_CHECK(!bad_sink_result.has_value());
    NX_CHECK(bad_sink_result.error() == core::ErrorCode::InvalidArgument);
    NX_CHECK(field == "app_id");
    metrics::MetricProviderDraft bad_provider{};
    bad_provider.capacity.max_counters =
        metrics::MetricProviderDraft::max_instruments_per_kind + 1U;
    field = {};
    const auto bad_provider_result =
        metrics::make_validated_metric_provider_config(bad_provider, &field);
    NX_CHECK(!bad_provider_result.has_value());
    NX_CHECK(bad_provider_result.error() == core::ErrorCode::InvalidArgument);
    NX_CHECK(field == "capacity");

    // @scenario metrics/config-api#Validated values are immutable
    auto mutable_source = provider_cfg;
    mutable_source.capacity.max_meters = 99U;
    mutable_source.publish_unchanged = true;
    NX_CHECK(mutable_source.capacity.max_meters == 99U);
    NX_CHECK(validated_provider->capacity().max_meters() == 3U);
    NX_CHECK(!validated_provider->publish_unchanged());
    metrics::ValidatedMetricProviderConfig copied{*validated_provider};
    NX_CHECK(copied.capacity().max_meters() == 3U);
    mutable_source.capacity.max_meters = 11U;
    NX_CHECK(copied.capacity().max_meters() == 3U);
    static_assert(!std::is_default_constructible_v<metrics::ValidatedMetricProviderConfig>);
    static_assert(!std::is_default_constructible_v<metrics::ValidatedMetricDaemonConfig>);
    static_assert(!std::is_default_constructible_v<metrics::ValidatedComMetricSinkConfig>);
}

void test_metric_daemon_validated_loading() {
    // @scenario metrics/config-api#Metrics daemon loads validated config
    const nlohmann::json document{{"service_name", "Nexigen/Test/MetricsdValidated"},
                                  {"storage_directory", "/tmp/nexigen_metricsd_validated"},
                                  {"max_storage_mb", 16U},
                                  {"batch_flush_interval_ms", 125U},
                                  {"max_metrics", 32U}};
    metrics::MetricDaemonDraft raw{};
    metrics::from_json(document, raw);
    const auto validated = metrics::make_validated_metric_daemon_config(raw);
    NX_CHECK(validated.has_value());
    if (validated) {
        const std::string rendered = validated->to_string();
        // @scenario metrics/metrics-daemon#Config renders its state
        NX_CHECK(rendered.find("Nexigen/Test/MetricsdValidated") != std::string::npos);
        NX_CHECK(rendered.find("/tmp/nexigen_metricsd_validated") != std::string::npos);
        NX_CHECK(metrics::to_string(*validated) == rendered);
        NX_CHECK(std::format("{}", *validated) == rendered);
        nlohmann::json encoded;
        metrics::to_json(encoded, *validated);
        const auto round_trip = metrics::ValidatedMetricDaemonConfig::from_json(encoded);
        // @scenario metrics/metrics-daemon#Config serialization round-trip
        NX_CHECK(round_trip.has_value());
        if (round_trip.has_value()) {
            NX_CHECK(round_trip->service_name() == validated->service_name());
            NX_CHECK(round_trip->storage_directory() == validated->storage_directory());
            NX_CHECK(round_trip->max_storage_mb() == validated->max_storage_mb());
            NX_CHECK(round_trip->batch_flush_interval_ms() == validated->batch_flush_interval_ms());
            NX_CHECK(round_trip->max_metrics() == validated->max_metrics());
            NX_CHECK(round_trip->bg_cpu_affinity() == validated->bg_cpu_affinity());
        }
        NX_CHECK(validated->service_name() == "Nexigen/Test/MetricsdValidated");
        NX_CHECK(validated->storage_directory() == "/tmp/nexigen_metricsd_validated");
        NX_CHECK(validated->max_storage_mb() == 16U);
        NX_CHECK(validated->batch_flush_interval_ms() == 125U);
        NX_CHECK(validated->max_metrics() == 32U);
    }
    const nlohmann::json invalid_document{{"service_name", ""},
                                          {"storage_directory", "/tmp/store"}};
    const auto rejected = metrics::ValidatedMetricDaemonConfig::from_json(invalid_document);
    NX_CHECK(!rejected.has_value());
    if (!rejected.has_value()) {
        NX_CHECK(rejected.error() == core::ErrorCode::InvalidArgument);
    }
}

void test_metric_daemon_config() {
    test_metric_daemon_config_roundtrip();
    test_metric_daemon_config_removed_http_fields();
    test_metric_daemon_config_validation();
    test_validated_metric_configs();
    test_metric_daemon_validated_loading();
}

} // namespace

void suite_metric_daemon_config() {
    run_suite("metric_daemon_config", test_metric_daemon_config);
}
