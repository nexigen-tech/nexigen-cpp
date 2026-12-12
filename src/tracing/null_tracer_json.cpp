// nexigen::tracing — compiled JSON definitions for the null tracer types.
//
// Declared in concepts/tracer_concept.hpp with <nlohmann/json_fwd.hpp>
// (ADR 0033); the definitions live here so a consumer that includes the
// concepts header never compiles the parser.
#include <nlohmann/json.hpp>

#include <nexigen/tracing/concepts/tracer_concept.hpp>

namespace nexigen::tracing {

void to_json(nlohmann::json& j, const NullTracer&) {
    j = nlohmann::json{{"type", "NullTracer"}};
}

void to_json(nlohmann::json& j, const NullTracer::NullSpan&) {
    j = nlohmann::json{{"type", "NullTracer::NullSpan"}};
}

} // namespace nexigen::tracing
