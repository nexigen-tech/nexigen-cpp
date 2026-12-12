// nexigen::com — compiled JSON pair for the E2E profile vocabulary (change
// com-compiled-units, task 3.3). Cold path only; the header declares the ADL
// surface.
#include <nexigen/com/e2e/e2e_profile.hpp>

#include <nlohmann/json.hpp>

#include <nexigen/core/enum_traits.hpp>

namespace nexigen::com {

void to_json(nlohmann::json& j, const E2eProfile value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, E2eProfile& out) noexcept {
    core::mandate::enum_from_json(j, out);
}

} // namespace nexigen::com
