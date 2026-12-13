// nexigen::phm — compiled JSON definitions for the supervision vocabulary.
//
// Declared in the public headers with <nlohmann/json_fwd.hpp> (ADR 0034); the
// definitions live here so a consumer that does not serialise never compiles
// the parser. The enum helpers come from core/enum_traits.hpp; the headers
// themselves stay on core/enum_engine.hpp.
#include <nlohmann/json.hpp>

#include <nexigen/core/enum_traits.hpp>

#include <nexigen/phm/em_lifecycle.hpp>
#include <nexigen/phm/fault_kind.hpp>
#include <nexigen/phm/health_state.hpp>
#include <nexigen/phm/security_event_kind.hpp>
#include <nexigen/phm/supervision_status.hpp>
#include <nexigen/phm/watchdog_state.hpp>

namespace nexigen::phm {

void to_json(nlohmann::json& j, const EmLifecycleState value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, EmLifecycleState& out) noexcept {
    core::mandate::enum_from_json(j, out);
}

void to_json(nlohmann::json& j, const FaultKind value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, FaultKind& out) noexcept {
    core::mandate::enum_from_json(j, out);
}

void to_json(nlohmann::json& j, const HealthState value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, HealthState& out) noexcept {
    core::mandate::enum_from_json(j, out);
}

void to_json(nlohmann::json& j, const SecurityEventKind value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, SecurityEventKind& out) noexcept {
    core::mandate::enum_from_json(j, out);
}

void to_json(nlohmann::json& j, const SupervisionStatus value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, SupervisionStatus& out) noexcept {
    core::mandate::enum_from_json(j, out);
}

void to_json(nlohmann::json& j, const WatchdogState value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, WatchdogState& out) noexcept {
    core::mandate::enum_from_json(j, out);
}

} // namespace nexigen::phm
