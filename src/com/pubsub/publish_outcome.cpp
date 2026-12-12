// nexigen::com — compiled JSON pair for the publish-outcome vocabulary (change
// com-compiled-units, design D2). Cold path only; the header declares the ADL
// surface so a consumer no longer parses the bodies.
#include <nexigen/com/pubsub/publish_outcome.hpp>

#include <nlohmann/json.hpp>

#include <nexigen/core/enum_traits.hpp>

namespace nexigen::com {

void to_json(nlohmann::json& j, const PublishOutcome value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, PublishOutcome& value) noexcept {
    core::mandate::enum_from_json(j, value);
}

} // namespace nexigen::com
