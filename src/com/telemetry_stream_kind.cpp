// nexigen::com — compiled JSON pair for the telemetry stream-kind vocabulary.
#include <nexigen/com/telemetry_stream_kind.hpp>

#include <nlohmann/json.hpp>

#include <nexigen/core/enum_traits.hpp>

namespace nexigen::com {

void to_json(nlohmann::json& j, const TelemetryStreamKind value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, TelemetryStreamKind& value) noexcept {
    core::mandate::enum_from_json(j, value);
}

} // namespace nexigen::com
