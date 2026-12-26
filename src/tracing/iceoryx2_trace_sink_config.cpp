// nexigen::tracing — cold-path JSON serialization for Iceoryx2TraceSinkConfig
// (change add-iceoryx2-trace-sink; spec tracing/iceoryx2-trace-sink "Sink
// configuration and diagnostics").
//
// Strictly non-throwing under `JSON_NOEXCEPTION=1`: fields are updated in place
// so a missing or wrongly typed field keeps its prior value. nlohmann/json
// headers trigger
// -Wnull-dereference under -O3 (pre-existing upstream issue); suppress for
// this cold-path TU only.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnull-dereference"
#include <nlohmann/json.hpp>
#pragma GCC diagnostic pop

#include <cstdint>
#include <string>

#include <nexigen/core/json_field.hpp>
#include <nexigen/tracing/iceoryx2_trace_sink_config.hpp>

#include "generated/json_schema_validation.hpp"
#include "tracing_config_validation.hpp"

namespace nexigen::tracing {

core::Status Iceoryx2TraceSinkConfig::validate() const noexcept {
    return config_validation::iceoryx2_trace_sink_config_status(*this);
}

core::Result<ValidatedIceoryx2TraceSinkConfig>
make_validated_iceoryx2_trace_sink_config(const Iceoryx2TraceSinkConfig& config,
                                          std::string_view* failure_field) noexcept {
    if (const core::Status valid =
            config_validation::iceoryx2_trace_sink_config_status(config, failure_field);
        !valid) {
        return std::unexpected(valid.error());
    }
    ValidatedIceoryx2TraceSinkConfig out;
    out.service_name_ = config.service_name;
    out.app_id_ = config.app_id;
    out.subscriber_max_buffer_depth_ = config.subscriber_max_buffer_depth;
    return out;
}

std::string ValidatedIceoryx2TraceSinkConfig::to_string() const {
    std::string out = "Iceoryx2TraceSinkConfig(service=" + service_name_;
    out += ", app=" + app_id_.to_string();
    out += ", subscriber_max_buffer_depth=" + std::to_string(subscriber_max_buffer_depth_) + ")";
    return out;
}

void to_json(nlohmann::json& j, const Iceoryx2TraceSinkConfig& config) {
    j = nlohmann::json{
        {"service_name", config.service_name},
        {"app_id", config.app_id},
        {"subscriber_max_buffer_depth", config.subscriber_max_buffer_depth},
    };
}

void from_json(const nlohmann::json& j, Iceoryx2TraceSinkConfig& out) noexcept {
    if (!j.is_object()) {
        return;
    }
    generated_json_schema::ValidationFailure failure{};
    const bool schema_ok =
        generated_json_schema::validate_iceoryx2_trace_sink_config_partial(j, failure);
    if (!schema_ok) {
        static_cast<void>(failure.path);
        static_cast<void>(failure.keyword);
        return;
    }
    core::detail::read_string(j, "service_name", out.service_name);
    std::string app_text;
    if (core::detail::read_string(j, "app_id", app_text)) {
        if (auto id = core::AppId::create(app_text); id) {
            out.app_id = *id;
        }
    }
    core::detail::read_unsigned(j, "subscriber_max_buffer_depth", out.subscriber_max_buffer_depth);
}

} // namespace nexigen::tracing
