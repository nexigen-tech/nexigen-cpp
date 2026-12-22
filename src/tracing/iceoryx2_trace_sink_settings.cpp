// nexigen::tracing — cold-path JSON and diagnostic rendering for iceoryx2
// trace sink settings (spec tracing/tracing-settings "Nested typed sink
// sections are the canonical tracing schema").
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

#include <nexigen/tracing/iceoryx2_trace_sink_settings.hpp>

namespace nexigen::tracing {

std::string Iceoryx2TraceSinkSettings::to_string() const {
    return "Iceoryx2TraceSinkSettings(service_name=" + service_name +
           ", subscriber_max_buffer_depth=" + std::to_string(subscriber_max_buffer_depth) + ")";
}

void to_json(nlohmann::json& j, const Iceoryx2TraceSinkSettings& settings) {
    j = nlohmann::json{
        {"service_name", settings.service_name},
        {"subscriber_max_buffer_depth", settings.subscriber_max_buffer_depth},
    };
}

void from_json(const nlohmann::json& j, Iceoryx2TraceSinkSettings& settings) noexcept {
    if (!j.is_object()) {
        return;
    }
    Iceoryx2TraceSinkSettings parsed = settings;
    if (const auto name = j.find("service_name"); name != j.end()) {
        if (!name->is_string()) {
            return;
        }
        parsed.service_name = name->get<std::string>();
    }
    if (const auto depth = j.find("subscriber_max_buffer_depth"); depth != j.end()) {
        if (!depth->is_number_unsigned()) {
            return;
        }
        parsed.subscriber_max_buffer_depth = depth->get<std::uint64_t>();
    }
    settings = std::move(parsed);
}

} // namespace nexigen::tracing
