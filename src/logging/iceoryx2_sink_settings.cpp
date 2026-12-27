// nexigen::logging — cold-path JSON and diagnostic rendering for iceoryx2 sink
// settings (spec logging/logging-settings "Nested sink sections separate
// provider and sink settings").
//
// Strictly non-throwing under `JSON_NOEXCEPTION=1`: a malformed known field
// leaves the destination unchanged. Cold path only; nlohmann/json headers
// trigger -Wnull-dereference under -O3, suppressed for this TU only.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnull-dereference"
#include <nlohmann/json.hpp>
#pragma GCC diagnostic pop

#include <cstddef>
#include <string>
#include <utility>

#include <nexigen/logging/detail/config_json.hpp>
#include <nexigen/logging/iceoryx2_sink_settings.hpp>

namespace nexigen::logging {

namespace {

constexpr std::size_t k_max_service_bytes = 511;

[[nodiscard]] bool valid_service_name(const std::string& value) noexcept {
    return value.size() <= k_max_service_bytes && value.find('\0') == std::string::npos;
}

} // namespace

std::string Iceoryx2SinkSettings::to_string() const {
    return "Iceoryx2SinkSettings(service_name=" + service_name +
           ", throttle=" + throttle.to_string() + ")";
}

void to_json(nlohmann::json& j, const Iceoryx2SinkSettings& settings) {
    nlohmann::json throttle_json;
    detail::write_throttle_json(throttle_json, settings.throttle);
    j = nlohmann::json{
        {"service_name", settings.service_name},
        {"throttle", std::move(throttle_json)},
    };
}

void from_json(const nlohmann::json& j, Iceoryx2SinkSettings& settings) noexcept {
    if (!j.is_object()) {
        return;
    }
    Iceoryx2SinkSettings parsed = settings;
    if (const auto name = j.find("service_name"); name != j.end()) {
        if (!name->is_string()) {
            return;
        }
        const std::string value = name->get<std::string>();
        if (!valid_service_name(value)) {
            return;
        }
        parsed.service_name = value;
    }
    if (const auto throttle = j.find("throttle"); throttle != j.end()) {
        auto parsed_throttle = ThrottleConfig::from_json(*throttle);
        if (!parsed_throttle) {
            return;
        }
        parsed.throttle = std::move(*parsed_throttle);
    }
    settings = std::move(parsed);
}

} // namespace nexigen::logging
