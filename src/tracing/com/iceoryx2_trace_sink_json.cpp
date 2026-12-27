// nexigen::tracing — compiled JSON definition for the iceoryx2 trace sink.
//
// Declared in iceoryx2_trace_sink.hpp with <nlohmann/json_fwd.hpp> (ADR 0033).
// The header is COM-facing, so the definition compiles in the COM-gated unit;
// a COM-free build never sees the parser include.
#include <nlohmann/json.hpp>

#include <nexigen/tracing/iceoryx2_trace_sink.hpp>

namespace nexigen::tracing {

void to_json(nlohmann::json& j, const Iceoryx2TraceSink& sink) {
    j = nlohmann::json{
        {"service_name", sink.config().service_name()},
        {"app_id", sink.config().app_id()},
        {"subscriber_max_buffer_depth", sink.config().subscriber_max_buffer_depth()},
        {"pid", sink.pid()},
        {"published", sink.published()},
        {"dropped", sink.dropped()},
        {"hash_hits", sink.hash_hits()},
        {"hash_misses", sink.hash_misses()},
        {"started", sink.started()},
    };
}

} // namespace nexigen::tracing
