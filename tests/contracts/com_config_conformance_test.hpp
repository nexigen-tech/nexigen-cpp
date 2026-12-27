// Split from json_schema_conformance_test.cpp: COM spool config schema contracts.
#pragma once

// @scenario com/spool-config-api#Spool schema is registered and covered
void test_com_config_contracts() {
    nexigen::com::TelemetrySpoolConfig spool{};
    spool.path = "/tmp/example-spool";
    spool.max_bytes = 4096U;
    CHECK(spool.worker_thread.set_name("spool-w").has_value());
    spool.worker_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(0x3ULL));
    CHECK(spool.worker_thread.set_scheduler(nexigen::runtime::SchedulingPolicy::Other, 0)
              .has_value());
    nlohmann::json document;
    nexigen::com::to_json(document, spool);
    check_document("telemetry-spool-config", "TelemetrySpoolConfig::to_json", document);

    auto spool_loader = [](const nlohmann::json& input, const std::string&) {
        nexigen::com::TelemetrySpoolConfig parsed{};
        parsed.path = "__sentinel__";
        parsed.max_bytes = 8192U;
        nexigen::com::from_json(input, parsed);
        return (input.is_object() && input.empty()) || parsed.path != "__sentinel__" ||
               parsed.max_bytes != 8192U;
    };
    check_examples_with_loader("telemetry-spool-config", "com::from_json", spool_loader, true);

    const ProductionValidation full = validate_production("telemetry-spool-config", document);
    CHECK(full.available && full.ok);
    const ProductionValidation partial = validate_production_partial(
        "telemetry-spool-config", nlohmann::json{{"worker_thread", {{"name", "spool-w"}}}});
    CHECK(partial.available && partial.ok);

    const nlohmann::json rejected_doc{{"worker_thread", {{"mode", "sometimes"}}}};
    schema_rejects("telemetry-spool-config", "malformed structural field", rejected_doc);
    const ProductionValidation rejected =
        validate_production("telemetry-spool-config", rejected_doc);
    CHECK(rejected.available && !rejected.ok);

    // Missing path / zero budget are structurally accepted and rejected only
    // semantically by the factory/open path.
    const nlohmann::json structural_only{{"max_bytes", 0ULL}};
    const ProductionValidation structural =
        validate_production("telemetry-spool-config", structural_only);
    CHECK(structural.available && structural.ok);
    nexigen::com::TelemetrySpoolConfig semantic{};
    semantic.path = "/tmp/example-spool";
    semantic.max_bytes = 4096U;
    nexigen::com::from_json(structural_only, semantic);
    CHECK(semantic.max_bytes == 0U);
    const auto validated = nexigen::com::make_validated_telemetry_spool_config(semantic);
    CHECK(!validated.has_value());
}
