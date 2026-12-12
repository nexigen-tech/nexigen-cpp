// nexigen::com — compiled JSON pair for the timestamp-domain vocabulary (change
// com-compiled-units, design D2). Cold path only; the header declares the ADL
// surface.
#include <nexigen/com/pubsub/timestamp_domain.hpp>

#include <nlohmann/json.hpp>

#include <nexigen/core/enum_traits.hpp>

namespace nexigen::com {

void to_json(nlohmann::json& j, const TimestampDomain value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, TimestampDomain& value) noexcept {
    core::mandate::enum_from_json(j, value);
}

} // namespace nexigen::com
