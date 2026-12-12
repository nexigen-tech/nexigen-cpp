// nexigen::metrics — compiled JSON definitions for the null sink.
//
// Declared in null_metric_sink.hpp with <nlohmann/json_fwd.hpp> (ADR 0033);
// the definitions live here so a consumer that includes the sink header never
// compiles the parser.
#include <nlohmann/json.hpp>

#include <nexigen/metrics/null_metric_sink.hpp>

namespace nexigen::metrics {

void to_json(nlohmann::json& j, const NullMetricSink&) {
    j = nlohmann::json{{"type", "NullMetricSink"}};
}

void from_json(const nlohmann::json&, NullMetricSink&) noexcept {
    // Stateless: nothing to restore.
}

} // namespace nexigen::metrics
