// nexigen::metrics — cold-path JSON for Iceoryx2MetricSinkConfig.
//
// Bodies compiled once per module (spec quality/code-structure,
// "Cold-path serialization of compiled modules is built once").
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnull-dereference"
#include <nlohmann/json.hpp>
#pragma GCC diagnostic pop

#include <cstdint>
#include <string>
#include <utility>

#include <nexigen/core/app_id.hpp>
#include <nexigen/metrics/iceoryx2_metric_sink_config.hpp>

#include "generated/json_schema_validation.hpp"
#include "metric_config_validation.hpp"

namespace nexigen::metrics {

core::Status Iceoryx2MetricSinkConfig::validate() const noexcept {
    return config_validation::metric_sink_config_status(*this);
}

core::Result<ValidatedIceoryx2MetricSinkConfig>
make_validated_iceoryx2_metric_sink_config(const Iceoryx2MetricSinkConfig& config,
                                           std::string_view* failure_field) noexcept {
    if (const core::Status valid =
            config_validation::metric_sink_config_status(config, failure_field);
        !valid) {
        return std::unexpected(valid.error());
    }
    ValidatedIceoryx2MetricSinkConfig out;
    out.app_id_ = config.app_id;
    out.service_name_ = config.service_name;
    out.subscriber_max_buffer_size_ = config.subscriber_max_buffer_size;
    return out;
}

std::string ValidatedIceoryx2MetricSinkConfig::to_string() const {
    return "Iceoryx2MetricSinkConfig(app=" + app_id_.to_string() + ", service=" + service_name_ +
           ", buffer=" + std::to_string(subscriber_max_buffer_size_) + ")";
}

void to_json(nlohmann::json& j, const Iceoryx2MetricSinkConfig& config) {
    j = nlohmann::json{
        {"app_id", config.app_id},
        {"service_name", config.service_name},
        {"subscriber_max_buffer_size", config.subscriber_max_buffer_size},
    };
}

void from_json(const nlohmann::json& j, Iceoryx2MetricSinkConfig& out) noexcept {
    if (!j.is_object()) {
        return;
    }
    generated_json_schema::ValidationFailure failure{};
    const bool schema_ok =
        generated_json_schema::validate_iceoryx2_metric_sink_config_partial(j, failure);
    if (!schema_ok) {
        static_cast<void>(failure.path);
        static_cast<void>(failure.keyword);
        return;
    }
    Iceoryx2MetricSinkConfig parsed{};
    const auto app_it = j.find("app_id");
    if (app_it != j.end() && app_it->is_string()) {
        const std::string text = app_it->get<std::string>();
        if (auto id = core::AppId::create(text); id) {
            parsed.app_id = *id;
        } else {
            parsed.app_id = core::AppId{};
        }
    }
    const auto svc_it = j.find("service_name");
    if (svc_it != j.end() && svc_it->is_string()) {
        parsed.service_name = svc_it->get<std::string>();
    }
    const auto buf_it = j.find("subscriber_max_buffer_size");
    if (buf_it != j.end() && buf_it->is_number_unsigned()) {
        parsed.subscriber_max_buffer_size = buf_it->get<std::uint64_t>();
    }
    out = std::move(parsed);
}

} // namespace nexigen::metrics
