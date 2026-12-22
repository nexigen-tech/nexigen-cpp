// nexigen::metrics — cold-path JSON and diagnostic rendering for iceoryx2
// metric sink settings (spec metrics/metrics-settings "Nested typed sink
// sections are the canonical metrics schema").
//
// Strictly non-throwing under `JSON_NOEXCEPTION=1`: a malformed known field
// leaves the destination unchanged.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnull-dereference"
#include <nlohmann/json.hpp>
#pragma GCC diagnostic pop

#include <cstdint>
#include <string>
#include <utility>

#include <nexigen/metrics/iceoryx2_metric_sink_settings.hpp>

namespace nexigen::metrics {

std::string Iceoryx2MetricSinkSettings::to_string() const {
    return "Iceoryx2MetricSinkSettings(service_name=" + service_name +
           ", subscriber_max_buffer_size=" + std::to_string(subscriber_max_buffer_size) + ")";
}

void to_json(nlohmann::json& j, const Iceoryx2MetricSinkSettings& settings) {
    j = nlohmann::json{
        {"service_name", settings.service_name},
        {"subscriber_max_buffer_size", settings.subscriber_max_buffer_size},
    };
}

void from_json(const nlohmann::json& j, Iceoryx2MetricSinkSettings& settings) noexcept {
    if (!j.is_object()) {
        return;
    }
    Iceoryx2MetricSinkSettings parsed = settings;
    if (const auto name = j.find("service_name"); name != j.end()) {
        if (!name->is_string()) {
            return;
        }
        parsed.service_name = name->get<std::string>();
    }
    if (const auto size = j.find("subscriber_max_buffer_size"); size != j.end()) {
        if (!size->is_number_unsigned()) {
            return;
        }
        parsed.subscriber_max_buffer_size = size->get<std::uint64_t>();
    }
    settings = std::move(parsed);
}

} // namespace nexigen::metrics
