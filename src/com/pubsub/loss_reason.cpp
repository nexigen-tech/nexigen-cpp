// nexigen::com — compiled JSON pair for the loss-reason vocabulary (change
// com-compiled-units, design D2). Cold path only; the header declares the ADL
// surface so a consumer no longer parses the bodies.
#include <nexigen/com/pubsub/loss_reason.hpp>

#include <nlohmann/json.hpp>

#include <nexigen/core/enum_traits.hpp>

namespace nexigen::com {

void to_json(nlohmann::json& j, const LossReason value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, LossReason& value) noexcept {
    core::mandate::enum_from_json(j, value);
}

} // namespace nexigen::com
