// nexigen::diagnostics — compiled JSON definitions for the module vocabulary
// (change json-out-of-line-wave-4; ADR 0035).
//
// The public header declares the ADL pair with <nlohmann/json_fwd.hpp> and
// reaches the JSON-free enum engine; the definition lives here so a consumer
// that does not serialise never compiles the parser. The enum helpers come
// from core/enum_traits.hpp; the header itself stays on
// core/enum_engine.hpp.
#include <nlohmann/json.hpp>

#include <nexigen/core/enum_traits.hpp>

#include <nexigen/diagnostics/stopwatch_state.hpp>

namespace nexigen::diagnostics {

void to_json(nlohmann::json& j, const StopwatchState state) {
    core::mandate::enum_to_json(j, state);
}

void from_json(const nlohmann::json& j, StopwatchState& out) noexcept {
    core::mandate::enum_from_json(j, out);
}

} // namespace nexigen::diagnostics
