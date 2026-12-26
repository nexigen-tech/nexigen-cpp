// Split from json_schema_conformance_test.cpp: tracing config schema contracts.
#pragma once

// @scenario tracing/config-api#Three tracing schemas are registered
// @scenario tracing/config-api#Generated validators and profiles cover tracing schemas
// @scenario tracing/config-api#Field coverage includes emitter/parser/partial paths
// @scenario tracing/config-api#Existing tracing JSON contract is unchanged
void test_tracing_config_contracts() {
    nexigen::tracing::TracerProviderConfig provider{};
    provider.background_cpus = nexigen::runtime::CpuSet::from_core_mask(0x3ULL);
    provider.max_tracers = 16;
    provider.max_spans_per_window = 0;
    provider.window_ns = 0;
    provider.worker_poll_interval_us = 1000;
    nlohmann::json provider_doc;
    nexigen::tracing::to_json(provider_doc, provider);
    check_document("tracer-provider-config", "TracerProviderConfig::to_json", provider_doc);

    nexigen::tracing::TraceDaemonConfig daemon{};
    daemon.service_name = "Nexigen/run-1/Tracing";
    daemon.drain_interval_ms = 20;
    daemon.dump_directory = "/var/log/nexigen/traces";
    nlohmann::json daemon_doc;
    nexigen::tracing::to_json(daemon_doc, daemon);
    check_document("trace-daemon-config", "TraceDaemonConfig::to_json", daemon_doc);

    nexigen::tracing::Iceoryx2TraceSinkConfig sink{};
    sink.service_name = "Nexigen/Test/Tracing";
    sink.app_id = nexigen::core::AppId::from_literal("TRCE");
    sink.subscriber_max_buffer_depth = 1024;
    nlohmann::json sink_doc;
    nexigen::tracing::to_json(sink_doc, sink);
    check_document("iceoryx2-trace-sink-config", "Iceoryx2TraceSinkConfig::to_json", sink_doc);

    auto provider_loader = [](const nlohmann::json& document, const std::string&) {
        nexigen::tracing::TracerProviderConfig parsed{};
        parsed.max_tracers = 987654321U;
        nexigen::tracing::from_json(document, parsed);
        return parsed.max_tracers != 987654321U;
    };
    auto daemon_loader = [](const nlohmann::json& document, const std::string&) {
        nexigen::tracing::TraceDaemonConfig parsed{};
        parsed.service_name = "__sentinel__";
        nexigen::tracing::from_json(document, parsed);
        return parsed.service_name != "__sentinel__";
    };
    auto sink_loader = [](const nlohmann::json& document, const std::string&) {
        nexigen::tracing::Iceoryx2TraceSinkConfig parsed{};
        parsed.app_id = nexigen::core::AppId::from_literal("ZZZZ");
        nexigen::tracing::from_json(document, parsed);
        return parsed.app_id.text() != "ZZZZ";
    };
    check_examples_with_loader("tracer-provider-config", "tracing::from_json", provider_loader,
                               true);
    check_examples_with_loader("trace-daemon-config", "tracing::from_json", daemon_loader, true);
    check_examples_with_loader("iceoryx2-trace-sink-config", "tracing::from_json", sink_loader,
                               true);

    const nlohmann::json provider_partial{{"max_tracers", 8U}};
    const ProductionValidation provider_partial_p =
        validate_production_partial("tracer-provider-config", provider_partial);
    CHECK(provider_partial_p.available && provider_partial_p.ok);
    nexigen::tracing::TracerProviderConfig provider_parsed{};
    provider_parsed.window_ns = 123;
    nexigen::tracing::from_json(provider_partial, provider_parsed);
    CHECK(provider_parsed.max_tracers == 8U && provider_parsed.window_ns == 123U);
    const ProductionValidation daemon_partial_p = validate_production_partial(
        "trace-daemon-config", nlohmann::json{{"service_name", "Nexigen/Tracing"}});
    CHECK(daemon_partial_p.available && daemon_partial_p.ok);
    const ProductionValidation sink_partial_p = validate_production_partial(
        "iceoryx2-trace-sink-config", nlohmann::json{{"app_id", "TRCE"}});
    CHECK(sink_partial_p.available && sink_partial_p.ok);

    const ProductionValidation provider_p =
        validate_production("tracer-provider-config", provider_doc);
    CHECK(provider_p.available && provider_p.ok);
    const ProductionValidation daemon_p = validate_production("trace-daemon-config", daemon_doc);
    CHECK(daemon_p.available && daemon_p.ok);
    const ProductionValidation sink_p = validate_production("iceoryx2-trace-sink-config", sink_doc);
    CHECK(sink_p.available && sink_p.ok);

    for (const auto& [schema_id, document] : std::vector<std::pair<std::string, nlohmann::json>>{
             {"tracer-provider-config", nlohmann::json{{"max_tracers", "many"}}},
             {"trace-daemon-config", nlohmann::json{{"drain_interval_ms", -1}}},
             {"iceoryx2-trace-sink-config", nlohmann::json{{"app_id", 7}}},
         }) {
        schema_rejects(schema_id, "malformed structural field", document);
        const ProductionValidation rejected = validate_production(schema_id, document);
        CHECK(rejected.available && !rejected.ok);
    }
}
