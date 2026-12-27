// Split from json_schema_conformance_test.cpp: chrono config schema contracts.
#pragma once

// @scenario chrono/config-api#Two chrono schemas are registered
// @scenario chrono/config-api#Generated validators and profiles cover chrono schemas
// @scenario chrono/config-api#Field coverage includes emitter/parser/partial paths
// @scenario chrono/config-api#Existing chrono JSON contract is unchanged
void test_chrono_config_contracts() {
    nexigen::chrono::ProviderConfig provider{};
    provider.collect_interval = std::chrono::nanoseconds{1000000};
    provider.worker_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(0x3ULL));
    provider.kind = nexigen::chrono::ProviderKind::daemon;
    nlohmann::json provider_doc;
    nexigen::chrono::to_json(provider_doc, provider);
    check_document("chrono-provider-config", "ProviderConfig::to_json", provider_doc);

    nexigen::chrono::TimeBaseDaemonConfig daemon{};
    daemon.segment_name = "/nexigen-timebase";
    daemon.publish_interval = std::chrono::milliseconds{100};
    daemon.history_path = "chrono.jsonl";
    nexigen::chrono::HardwareDomainConfig domain{};
    domain.name = "phc0";
    domain.uuid = "uuid-0";
    domain.access = "/dev/ptp0";
    domain.mode = nexigen::chrono::DeviceAccessMode::PhcCrossTimestamp;
    domain.nominal_hz = 1000000000ULL;
    daemon.domains.push_back(domain);
    nlohmann::json daemon_doc;
    nexigen::chrono::to_json(daemon_doc, daemon);
    check_document("time-base-daemon-config", "TimeBaseDaemonConfig::to_json", daemon_doc);

    auto provider_loader = [](const nlohmann::json& document, const std::string&) {
        nexigen::chrono::ProviderConfig parsed{};
        parsed.collect_interval = std::chrono::nanoseconds{987654321};
        nexigen::chrono::from_json(document, parsed);
        return parsed.collect_interval != std::chrono::nanoseconds{987654321};
    };
    auto daemon_loader = [](const nlohmann::json& document, const std::string&) {
        nexigen::chrono::TimeBaseDaemonConfig parsed{};
        parsed.segment_name = "__sentinel__";
        nexigen::chrono::from_json(document, parsed);
        return parsed.segment_name != "__sentinel__";
    };
    check_examples_with_loader("chrono-provider-config", "chrono::from_json", provider_loader,
                               true);
    check_examples_with_loader("time-base-daemon-config", "chrono::from_json", daemon_loader, true);

    const nlohmann::json provider_partial{
        {"collect_interval_ns", 250000},
        {"worker_thread", {{"name", "chrono-w"}, {"cpus", {0}}}},
        {"kind", "manual"},
    };
    const ProductionValidation provider_partial_p =
        validate_production_partial("chrono-provider-config", provider_partial);
    CHECK(provider_partial_p.available && provider_partial_p.ok);
    nexigen::chrono::ProviderConfig provider_parsed{};
    provider_parsed.kind = nexigen::chrono::ProviderKind::daemon;
    nexigen::chrono::from_json(provider_partial, provider_parsed);
    CHECK(provider_parsed.kind == nexigen::chrono::ProviderKind::manual);
    const ProductionValidation daemon_partial_p = validate_production_partial(
        "time-base-daemon-config", nlohmann::json{{"segment_name", "/nexigen-timebase"}});
    CHECK(daemon_partial_p.available && daemon_partial_p.ok);

    // Legacy provider core_mask placement key is accepted and updates CPUs.
    const nlohmann::json legacy_provider{
        {"collect_interval_ns", 0}, {"core_mask", 5ULL}, {"kind", "manual"}};
    check_document("chrono-provider-config", "legacy provider core_mask", legacy_provider);
    nexigen::chrono::ProviderConfig legacy_parsed{};
    nexigen::chrono::from_json(legacy_provider, legacy_parsed);
    CHECK(legacy_parsed.worker_thread.cpus() == nexigen::runtime::CpuSet::from_core_mask(0x5ULL));
    CHECK(legacy_parsed.kind == nexigen::chrono::ProviderKind::manual);

    const ProductionValidation provider_p =
        validate_production("chrono-provider-config", provider_doc);
    CHECK(provider_p.available && provider_p.ok);
    const ProductionValidation daemon_p =
        validate_production("time-base-daemon-config", daemon_doc);
    CHECK(daemon_p.available && daemon_p.ok);

    for (const auto& [schema_id, document] : std::vector<std::pair<std::string, nlohmann::json>>{
             {"chrono-provider-config", nlohmann::json{{"collect_interval_ns", -1}}},
             {"time-base-daemon-config", nlohmann::json{{"publish_interval_ns", -1}}},
         }) {
        schema_rejects(schema_id, "malformed structural field", document);
        const ProductionValidation rejected = validate_production(schema_id, document);
        CHECK(rejected.available && !rejected.ok);
    }
}
