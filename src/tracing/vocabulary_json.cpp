// nexigen::tracing — compiled JSON definitions for the enum vocabulary.
//
// Declared in the public headers with <nlohmann/json_fwd.hpp> (ADR 0033);
// the definitions live here so a consumer that does not serialise never
// compiles the parser. The enum helpers come from core/enum_traits.hpp;
// the headers themselves stay on core/enum_engine.hpp.
#include <nlohmann/json.hpp>

#include <nexigen/core/enum_traits.hpp>

#include <nexigen/tracing/rotation_policy.hpp>
#include <nexigen/tracing/sampling_decision.hpp>
#include <nexigen/tracing/span_kind.hpp>
#include <nexigen/tracing/span_record.hpp>
#include <nexigen/tracing/span_status.hpp>

namespace nexigen::tracing {

void to_json(nlohmann::json& j, const RotationPolicy policy) {
    core::mandate::enum_to_json(j, policy);
}

void from_json(const nlohmann::json& j, RotationPolicy& out) noexcept {
    core::mandate::enum_from_json(j, out);
}

void to_json(nlohmann::json& j, const SamplingDecision samplingDecision) {
    core::mandate::enum_to_json(j, samplingDecision);
}

void from_json(const nlohmann::json& j, SamplingDecision& out) noexcept {
    core::mandate::enum_from_json(j, out);
}

void to_json(nlohmann::json& j, const SpanKind spanKind) {
    core::mandate::enum_to_json(j, spanKind);
}

void from_json(const nlohmann::json& j, SpanKind& out) noexcept {
    core::mandate::enum_from_json(j, out);
}

void to_json(nlohmann::json& j, const SpanStatus spanStatus) {
    core::mandate::enum_to_json(j, spanStatus);
}

void from_json(const nlohmann::json& j, SpanStatus& out) noexcept {
    core::mandate::enum_from_json(j, out);
}

void to_json(nlohmann::json& j, const SpanAttributeType type) {
    core::mandate::enum_to_json(j, type);
}

void from_json(const nlohmann::json& j, SpanAttributeType& out) noexcept {
    core::mandate::enum_from_json(j, out);
}

} // namespace nexigen::tracing
