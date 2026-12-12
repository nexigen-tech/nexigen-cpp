// nexigen::com — compiled JSON pair for the error vocabulary (change
// com-compiled-units, design D2). Cold path only; the header declares the ADL
// surface so the ~42 includers no longer parse the JSON bodies.
#include <nexigen/com/pubsub/error.hpp>

#include <nlohmann/json.hpp>

#include <nexigen/core/enum_traits.hpp>

namespace nexigen::com {

void to_json(nlohmann::json& j, const Error error) {
    core::mandate::enum_to_json(j, error);
}

void from_json(const nlohmann::json& j, Error& out) noexcept {
    core::mandate::enum_from_json(j, out);
}

} // namespace nexigen::com
