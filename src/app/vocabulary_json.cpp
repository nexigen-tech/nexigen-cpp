// nexigen::app — compiled JSON definitions for the app vocabulary enums.
//
// Declared in the public headers with <nlohmann/json_fwd.hpp> (ADR 0033);
// the definitions live here so a consumer that does not serialise never
// compiles the parser. The enum helpers come from core/enum_traits.hpp;
// the headers themselves stay on core/enum_engine.hpp.
#include <nlohmann/json.hpp>

#include <nexigen/core/enum_traits.hpp>

#include <nexigen/app/stop_reason.hpp>
#include <nexigen/app/time_base_mode.hpp>

namespace nexigen::app {

void to_json(nlohmann::json& j, const StopReason reason) {
    core::mandate::enum_to_json(j, reason);
}

void from_json(const nlohmann::json& j, StopReason& out) noexcept {
    core::mandate::enum_from_json(j, out);
}

void to_json(nlohmann::json& j, const TimeBaseMode mode) {
    core::mandate::enum_to_json(j, mode);
}

void from_json(const nlohmann::json& j, TimeBaseMode& out) noexcept {
    core::mandate::enum_from_json(j, out);
}

} // namespace nexigen::app
