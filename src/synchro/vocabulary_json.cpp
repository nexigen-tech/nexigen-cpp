// nexigen::synchro — compiled JSON definitions for the protocol enums.
//
// Declared in the public headers with <nlohmann/json_fwd.hpp> (ADR 0033);
// the definitions live here so a consumer that does not serialise never
// compiles the parser. The enum helpers come from core/enum_traits.hpp;
// the headers themselves stay on core/enum_engine.hpp.
#include <nlohmann/json.hpp>

#include <nexigen/core/enum_traits.hpp>

#include <nexigen/synchro/late_event_policy.hpp>
#include <nexigen/synchro/past_target_policy.hpp>
#include <nexigen/synchro/start_mode.hpp>
#include <nexigen/synchro/sync_consumer_state.hpp>
#include <nexigen/synchro/sync_error_kind.hpp>
#include <nexigen/synchro/sync_state.hpp>

namespace nexigen::synchro {

void to_json(nlohmann::json& j, const LateEventPolicy value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, LateEventPolicy& value) noexcept {
    core::mandate::enum_from_json(j, value);
}

void to_json(nlohmann::json& j, const PastTargetPolicy value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, PastTargetPolicy& value) noexcept {
    core::mandate::enum_from_json(j, value);
}

void to_json(nlohmann::json& j, const StartMode value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, StartMode& value) noexcept {
    core::mandate::enum_from_json(j, value);
}

void to_json(nlohmann::json& j, const SyncConsumerState value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, SyncConsumerState& value) noexcept {
    core::mandate::enum_from_json(j, value);
}

void to_json(nlohmann::json& j, const SyncErrorKind value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, SyncErrorKind& value) noexcept {
    core::mandate::enum_from_json(j, value);
}

void to_json(nlohmann::json& j, const SyncState value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, SyncState& value) noexcept {
    core::mandate::enum_from_json(j, value);
}

} // namespace nexigen::synchro
