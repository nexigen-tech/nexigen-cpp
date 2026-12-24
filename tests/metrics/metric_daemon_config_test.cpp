// nexigen::metrics — MetricDaemonConfig (change add-metrics-daemon;
// spec metrics/metrics-daemon "MetricsDaemon configuration" / diagnostics).

#include "metrics_test_support.hpp"

#include <bit>
#include <string>
#include <type_traits>

#include <nexigen/metrics/metric_daemon_config.hpp>

namespace {

void test_metric_daemon_config_roundtrip() {
    metrics::MetricDaemonConfig config;
    config.service_name = "nexigen/metrics/stream";
    config.storage_directory = "/tmp/metrics_history";
    config.max_storage_mb = 64;
    config.batch_flush_interval_ms = 250;
    config.max_metrics = 128;
    NX_CHECK(config.bg_cpu_affinity.set_name("metrics-bg").has_value());
    config.bg_cpu_affinity.set_cpus(nexigen::runtime::CpuSet::from_core_mask(1ULL));

    const nlohmann::json j = config;
    NX_CHECK(j.is_object());
    metrics::MetricDaemonConfig parsed;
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
    metrics::MetricDaemonConfig config;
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
    metrics::MetricDaemonConfig parsed;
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
    metrics::MetricDaemonConfig base;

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

void test_metric_daemon_config() {
    test_metric_daemon_config_roundtrip();
    test_metric_daemon_config_removed_http_fields();
    test_metric_daemon_config_validation();
}

} // namespace

void suite_metric_daemon_config() {
    run_suite("metric_daemon_config", test_metric_daemon_config);
}
