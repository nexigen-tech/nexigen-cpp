// nexigen::metrics — compiled JSON definitions for the policy enums.
//
// Declared in the public headers with <nlohmann/json_fwd.hpp> (ADR 0033);
// the definitions live here so a consumer that does not serialise never
// compiles the parser. The enum helpers come from core/enum_traits.hpp;
// the headers themselves stay on core/enum_engine.hpp.
#include <nlohmann/json.hpp>

#include <nexigen/core/enum_traits.hpp>

#include <nexigen/metrics/access_policy.hpp>
#include <nexigen/metrics/metric_gap_reason.hpp>
#include <nexigen/metrics/metric_kind.hpp>
#include <nexigen/metrics/metric_validity.hpp>
#include <nexigen/metrics/reset_policy.hpp>

namespace nexigen::metrics {

void to_json(nlohmann::json& j, const AccessPolicy accessPolicy) {
    core::mandate::enum_to_json(j, accessPolicy);
}

void from_json(const nlohmann::json& j, AccessPolicy& out) noexcept {
    core::mandate::enum_from_json(j, out);
}

void to_json(nlohmann::json& j, const MetricKind metricKind) {
    core::mandate::enum_to_json(j, metricKind);
}

void from_json(const nlohmann::json& j, MetricKind& out) noexcept {
    core::mandate::enum_from_json(j, out);
}

void to_json(nlohmann::json& j, const ResetPolicy resetPolicy) {
    core::mandate::enum_to_json(j, resetPolicy);
}

void from_json(const nlohmann::json& j, ResetPolicy& out) noexcept {
    core::mandate::enum_from_json(j, out);
}

void to_json(nlohmann::json& j, MetricValidity value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, MetricValidity& out) noexcept {
    core::mandate::enum_from_json(j, out);
}

void to_json(nlohmann::json& j, MetricGapReason value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, MetricGapReason& out) noexcept {
    core::mandate::enum_from_json(j, out);
}

} // namespace nexigen::metrics
