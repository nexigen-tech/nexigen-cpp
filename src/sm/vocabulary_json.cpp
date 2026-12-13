// nexigen::sm — compiled JSON definitions for the module's enum vocabulary
// (change json-out-of-line-wave-4; ADR 0035).
//
// The public headers declare their ADL pairs with <nlohmann/json_fwd.hpp> and
// reach the JSON-free enum engine; the definitions live here so a consumer
// that does not serialise never compiles the parser. The enum helpers come
// from core/enum_traits.hpp; the headers themselves stay on
// core/enum_engine.hpp.
#include <nlohmann/json.hpp>

#include <nexigen/core/enum_traits.hpp>

#include <nexigen/sm/lightweight_state_machine.hpp>
#include <nexigen/sm/root_state.hpp>
#include <nexigen/sm/ucm.hpp>

namespace nexigen::sm {

void to_json(nlohmann::json& j, const LsmActionType value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, LsmActionType& out) noexcept {
    core::mandate::enum_from_json(j, out);
}

void to_json(nlohmann::json& j, const RootFG value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, RootFG& out) noexcept {
    core::mandate::enum_from_json(j, out);
}

void to_json(nlohmann::json& j, const UpdateAction value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, UpdateAction& out) noexcept {
    core::mandate::enum_from_json(j, out);
}

void to_json(nlohmann::json& j, const UpdateResult value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, UpdateResult& out) noexcept {
    core::mandate::enum_from_json(j, out);
}

} // namespace nexigen::sm
