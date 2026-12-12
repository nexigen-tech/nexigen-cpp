// nexigen::com — compiled JSON pair for the callback-progression vocabulary
// (change com-compiled-units, design D2). Cold path only; the header declares
// the ADL surface so a consumer no longer parses the bodies.
#include <nexigen/com/pubsub/callback_progression.hpp>

#include <nlohmann/json.hpp>

#include <nexigen/core/enum_traits.hpp>

namespace nexigen::com {

void to_json(nlohmann::json& j, const CallbackProgression value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, CallbackProgression& out) noexcept {
    core::mandate::enum_from_json(j, out);
}

} // namespace nexigen::com
