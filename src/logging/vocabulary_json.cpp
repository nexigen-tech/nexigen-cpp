// nexigen::logging — compiled JSON definitions for the configuration vocabulary.
//
// Declared in the public headers with <nlohmann/json_fwd.hpp> (ADR 0034); the
// definitions live here so a consumer that does not serialise never compiles
// the parser. The enum helpers come from core/enum_traits.hpp; the headers
// themselves stay on core/enum_engine.hpp.
#include <string>

#include <nlohmann/json.hpp>

#include <nexigen/core/enum_traits.hpp>

#include <nexigen/logging/rotation_schedule.hpp>
#include <nexigen/logging/shard_state.hpp>

namespace nexigen::logging {

void to_json(nlohmann::json& j, const RotationSchedule kind) {
    core::mandate::enum_to_json(j, kind);
}

void from_json(const nlohmann::json& j, RotationSchedule& out) noexcept {
    core::mandate::enum_from_json(j, out);
}

void to_json(nlohmann::json& j, const ShardState& s) {
    j = std::string(to_string(s));
}

void from_json(const nlohmann::json& j, ShardState& out) noexcept {
    core::mandate::enum_from_json(j, out);
}

} // namespace nexigen::logging
