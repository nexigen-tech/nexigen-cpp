// nexigen::metrics — MetricSinkDraft (change add-metrics-daemon;
// spec metrics/iceoryx2-metric-sink "Iceoryx2 metric sink configuration").

#include "metrics_test_support.hpp"
#include "../support/metrics_config_drafts.hpp"

#include <nexigen/metrics/iceoryx2_metric_sink_config.hpp>

namespace {

void test_iceoryx2_metric_sink_config() {
    metrics::MetricSinkDraft config;
    config.app_id = nexigen::core::AppId::from_literal("LIDR");
    config.service_name = "nexigen/metrics/stream";
    config.subscriber_max_buffer_size = 8;

    const nlohmann::json j = config;
    NX_CHECK(j.is_object());
    metrics::MetricSinkDraft parsed;
    metrics::from_json(j, parsed);
    NX_CHECK(parsed.app_id.text() == "LIDR");
    NX_CHECK(parsed.service_name == "nexigen/metrics/stream");
    NX_CHECK(parsed.subscriber_max_buffer_size == 8U);

    NX_CHECK(metrics::to_string(config) == config.to_string());
    NX_CHECK(std::format("{}", config) == config.to_string());
    NX_CHECK(config.to_string().find("LIDR") != std::string::npos);

    // Non-object documents are ignored; an invalid app_id clears the field.
    metrics::MetricSinkDraft untouched = config;
    metrics::from_json(nlohmann::json::array(), untouched);
    NX_CHECK(untouched.app_id.text() == "LIDR");
    const auto cleared = metrics::ValidatedIceoryx2MetricSinkConfig::from_json(
        nlohmann::json{{"app_id", "bad id!"}});
    NX_CHECK(!cleared.has_value());
    if (!cleared.has_value()) {
        NX_CHECK(cleared.error() == nexigen::core::ErrorCode::InvalidArgument);
    }
}

} // namespace

void suite_iceoryx2_metric_sink_config() {
    run_suite("iceoryx2_metric_sink_config", test_iceoryx2_metric_sink_config);
}
