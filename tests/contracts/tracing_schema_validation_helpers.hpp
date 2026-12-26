// Split from json_schema_conformance_test.cpp: tracing production validator mapping.
#pragma once

ProductionValidation validate_tracing_production(std::string_view schema_id,
                                                 const nlohmann::json& document) {
    using tracing_failure = nexigen::tracing::generated_json_schema::ValidationFailure;
    if (schema_id == "tracer-provider-config") {
        return run_typed_production<tracing_failure>(
            nexigen::tracing::generated_json_schema::validate_tracer_provider_config, document);
    }
    if (schema_id == "trace-daemon-config") {
        return run_typed_production<tracing_failure>(
            nexigen::tracing::generated_json_schema::validate_trace_daemon_config, document);
    }
    if (schema_id == "iceoryx2-trace-sink-config") {
        return run_typed_production<tracing_failure>(
            nexigen::tracing::generated_json_schema::validate_iceoryx2_trace_sink_config, document);
    }
    if (schema_id == "tracing-config") {
        return run_typed_production<tracing_failure>(
            nexigen::tracing::generated_json_schema::validate_tracing_config, document);
    }
    return ProductionValidation{};
}

ProductionValidation validate_tracing_production_partial(std::string_view schema_id,
                                                         const nlohmann::json& document) {
    using tracing_failure = nexigen::tracing::generated_json_schema::ValidationFailure;
    if (schema_id == "tracer-provider-config") {
        return run_typed_production<tracing_failure>(
            nexigen::tracing::generated_json_schema::validate_tracer_provider_config_partial,
            document);
    }
    if (schema_id == "trace-daemon-config") {
        return run_typed_production<tracing_failure>(
            nexigen::tracing::generated_json_schema::validate_trace_daemon_config_partial,
            document);
    }
    if (schema_id == "iceoryx2-trace-sink-config") {
        return run_typed_production<tracing_failure>(
            nexigen::tracing::generated_json_schema::validate_iceoryx2_trace_sink_config_partial,
            document);
    }
    if (schema_id == "tracing-config") {
        return run_typed_production<tracing_failure>(
            nexigen::tracing::generated_json_schema::validate_tracing_config_partial, document);
    }
    return ProductionValidation{};
}
