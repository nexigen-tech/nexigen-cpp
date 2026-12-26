// COM-free JSON schema conformance: parity fixtures, descriptor drift and real
// production emitters/parsers for config and manifest contracts (ADR 0109).
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include <unistd.h>

#include <nlohmann/json.hpp>

#include "../support/descriptor_schema_check.hpp"
#include "../support/json_conformance.hpp"

#include <nexigen/app/app_settings.hpp>
#include <nexigen/app/supervision_settings.hpp>
#include <nexigen/chrono/settings.hpp>
#include <nexigen/core/settings_paths.hpp>
#include <nexigen/exec/suite/metrics_bridge_config.hpp>
#include <nexigen/exec/suite/suite_manifest.hpp>
#include <nexigen/logging/settings.hpp>
#include <nexigen/metrics/metrics_settings.hpp>
#include <nexigen/recorder/recorder_daemon_config.hpp>
#include <nexigen/runtime/thread_management_json.hpp>
#include <nexigen/tools/contracts/json_schema_validator.hpp>
#include <nexigen/tracing/tracing_settings.hpp>

#ifdef NEXIGEN_TEST_HAS_PROBE
#include <nexigen/tools/probe/probe_config_parse.hpp>
#endif

namespace contracts = nexigen::tools::contracts;
namespace core = nexigen::core;
namespace exec = nexigen::exec;
namespace app = nexigen::app;
namespace runtime = nexigen::runtime;

namespace {

int g_checks = 0;
int g_failures = 0;

#define CHECK(...)                                                                                 \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
        }                                                                                          \
    } while (false)

using nexigen::test_support::conformance_failure;
using nexigen::test_support::conformance_valid;
using nexigen::test_support::load_schema_example_json;
using nexigen::test_support::schema_example_names;

const std::filesystem::path& scratch_dir() {
    static const std::filesystem::path directory =
        std::filesystem::path("/tmp/opencode") /
        ("json-schema-conformance-" + std::to_string(static_cast<long>(::getpid())));
    static const bool ready = [] {
        std::error_code error;
        std::filesystem::create_directories(directory, error);
        return true;
    }();
    (void)ready;
    return directory;
}

std::filesystem::path write_document(std::string_view name, const nlohmann::json& document) {
    const std::filesystem::path path = scratch_dir() / std::string(name);
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << document.dump(2);
    return path;
}

[[maybe_unused]] std::string read_text(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    std::ostringstream buffer;
    buffer << input.rdbuf();
    return buffer.str();
}

bool check_document(std::string_view schema_id, std::string_view emitter,
                    const nlohmann::json& document) {
    return conformance_valid(schema_id, emitter, document, g_checks, g_failures);
}

bool schema_rejects(std::string_view schema_id, std::string_view fixture,
                    const nlohmann::json& document) {
    ++g_checks;
    const contracts::ValidationResult result = contracts::validate_json(schema_id, document);
    if (!result.ok) {
        return true;
    }
    ++g_failures;
    std::fprintf(stderr, "FAIL schema=%s fixture=%s was accepted\n", std::string(schema_id).c_str(),
                 std::string(fixture).c_str());
    return false;
}

template <class Loader>
void check_examples_with_loader(std::string_view schema_id, std::string_view adapter, Loader loader,
                                bool require_invalid_rejected) {
    const std::string adapter_name(adapter);
    for (const std::string& name : schema_example_names(schema_id, "valid")) {
        const std::string relative = std::string(schema_id) + "/valid/" + name;
        const nlohmann::json document = load_schema_example_json(relative);
        CHECK(!document.is_discarded());
        check_document(schema_id, adapter_name + " fixture:" + relative, document);
        CHECK(loader(document, adapter_name + "-valid-" + name));
    }
    for (const std::string& name : schema_example_names(schema_id, "invalid")) {
        const std::string relative = std::string(schema_id) + "/invalid/" + name;
        const nlohmann::json document = load_schema_example_json(relative);
        CHECK(!document.is_discarded());
        schema_rejects(schema_id, relative, document);
        if (require_invalid_rejected) {
            CHECK(!loader(document, adapter_name + "-invalid-" + name));
        }
    }
}

template <class Loader>
void check_lenient_extra_fields(std::string_view schema_id, std::string_view adapter,
                                const nlohmann::json& valid_document, Loader loader) {
    const std::string adapter_name(adapter);
    nlohmann::json with_extra = valid_document;
    with_extra["unknown_contract_field"] = true;
    if (with_extra.contains("apps")) {
        with_extra["apps"][0]["unknown_app_field"] = 7;
    }
    check_document(schema_id, adapter_name + " extra", with_extra);
    CHECK(loader(with_extra, adapter_name + "-extra"));
}

void test_parity_fixtures() {
    // @scenario quality/json-schema-conformance#C++ validator accepts and rejects parity fixtures
    const std::filesystem::path directory = NEXIGEN_PARITY_FIXTURE_DIR;
    std::ifstream manifest(directory / "manifest.tsv");
    CHECK(manifest.good());
    std::string line;
    std::size_t fixtures = 0;
    while (std::getline(manifest, line)) {
        if (line.empty() || line.front() == '#') {
            continue;
        }
        std::vector<std::string> cells;
        std::istringstream row(line);
        std::string cell;
        while (std::getline(row, cell, '\t')) {
            cells.push_back(cell);
        }
        CHECK(cells.size() == 5U);
        if (cells.size() != 5U) {
            continue;
        }
        ++fixtures;
        const std::string& fixture_name = cells[0];
        const std::string& schema_id = cells[1];
        const bool expect_ok = cells[2] == "true";
        const nlohmann::json document =
            nexigen::test_support::load_json_file(directory / "files" / fixture_name);
        CHECK(!document.is_discarded());
        const contracts::ValidationResult result = contracts::validate_json(schema_id, document);
        ++g_checks;
        if (result.ok != expect_ok) {
            ++g_failures;
            std::fprintf(stderr, "FAIL parity fixture=%s schema=%s expected_ok=%d actual_ok=%d\n",
                         fixture_name.c_str(), schema_id.c_str(), expect_ok ? 1 : 0,
                         result.ok ? 1 : 0);
            continue;
        }
        if (!expect_ok) {
            CHECK(result.path == cells[3]);
            CHECK(result.keyword == cells[4]);
            if (result.path != cells[3] || result.keyword != cells[4]) {
                std::fprintf(stderr,
                             "  parity %s: got path=%s keyword=%s expected path=%s keyword=%s\n",
                             fixture_name.c_str(), result.path.c_str(), result.keyword.c_str(),
                             cells[3].c_str(), cells[4].c_str());
            }
        }
    }
    CHECK(fixtures >= 70U);
}

void test_descriptor_schema_parity() {
    const std::filesystem::path root = NEXIGEN_SOURCE_DIR;
    const std::filesystem::path catalog_path = root / "quality" / "json-schemas.tsv";
    std::ifstream catalog(catalog_path);
    CHECK(catalog.good());
    std::string line;
    std::size_t schemas = 0;
    while (std::getline(catalog, line)) {
        if (line.empty() || line.front() == '#') {
            continue;
        }
        std::istringstream row(line);
        std::string id;
        std::string owner;
        std::string version;
        std::string schema_file;
        std::getline(row, id, '\t');
        std::getline(row, owner, '\t');
        std::getline(row, version, '\t');
        std::getline(row, schema_file, '\t');
        const contracts::SchemaDescriptor* descriptor = contracts::find_schema(id);
        ++g_checks;
        if (descriptor == nullptr) {
            ++g_failures;
            std::fprintf(stderr,
                         "descriptor drift: schema=%s field=root "
                         "source=tools/json-contracts/include/nexigen/tools/contracts/"
                         "generated_json_schema_descriptors.hpp (missing schema)\n",
                         id.c_str());
            continue;
        }
        ++schemas;
        const nlohmann::json schema_document =
            nexigen::test_support::load_json_file(root / schema_file);
        CHECK(!schema_document.is_discarded());
        const std::string drift = nexigen::test_support::check_descriptor_node(
            *descriptor, schema_document, descriptor->root_node, schema_document, "$", 0U);
        ++g_checks;
        if (!drift.empty()) {
            ++g_failures;
            std::fprintf(stderr,
                         "descriptor drift: schema=%s field=%s "
                         "source=tools/json-contracts/include/nexigen/tools/contracts/"
                         "generated_json_schema_descriptors.hpp (schema file %s)\n",
                         id.c_str(), drift.c_str(), schema_file.c_str());
        }
    }
    CHECK(schemas == 15U);
    CHECK(contracts::find_schema("missing-schema") == nullptr);
}

void test_metrics_bridge_config_contract() {
    // clang-format off
    // @scenario quality/json-schema-conformance#Strict parsers accept valid and reject invalid examples
    // clang-format on
    exec::MetricsBridgeConfig config{};
    config.process = "metrics_bridge";
    config.probe_socket = "/run/nexigen-probe/probe.sock";
    config.probe_token_file = "/etc/nexigen/probe.token";
    config.max_series = 256U;
    config.sample_interval_ms = 500U;
    config.publish_interval_ms = 4000U;
    config.detail = true;
    config.lifetime_stats = true;
    CHECK(config.threads.main.set_name("bridge-main").has_value());
    CHECK(config.threads.collector.set_name("bridge-col").has_value());
    config.threads.collector.set_apply_mode(runtime::ThreadApplyMode::Required);
    CHECK(config.threads.logger.set_name("bridge-log").has_value());
    CHECK(config.threads.spool.set_name("bridge-spool").has_value());
    nlohmann::json emitted;
    exec::to_json(emitted, config);
    check_document("metrics-bridge-config", "exec::MetricsBridgeConfig::to_json", emitted);
    CHECK(emitted["process"] == "metrics_bridge");
    CHECK(emitted["max_series"] == 256U);

    // Valid documents are accepted and round-trip; invalid documents leave the
    // target unchanged (the parser rejects them).
    for (const std::string& name : schema_example_names("metrics-bridge-config", "valid")) {
        const std::string relative = "metrics-bridge-config/valid/" + name;
        const nlohmann::json document = load_schema_example_json(relative);
        check_document("metrics-bridge-config", "strict-parser fixture:" + relative, document);
        exec::MetricsBridgeConfig parsed{};
        exec::from_json(document, parsed);
        nlohmann::json roundtrip;
        exec::to_json(roundtrip, parsed);
        check_document("metrics-bridge-config", "strict-parser roundtrip:" + name, roundtrip);
        CHECK(parsed.process == document["process"].get<std::string>());
    }
    for (const std::string& name : schema_example_names("metrics-bridge-config", "invalid")) {
        const std::string relative = "metrics-bridge-config/invalid/" + name;
        const nlohmann::json document = load_schema_example_json(relative);
        schema_rejects("metrics-bridge-config", relative, document);
        exec::MetricsBridgeConfig target = config;
        const std::string before = target.to_string();
        exec::from_json(document, target);
        CHECK(target.to_string() == before);
    }
}

void test_suite_manifest_contract() {
    // @scenario quality/json-schema-conformance#Lenient parsers keep unknown fields
    const nlohmann::json example = load_schema_example_json("suite-manifest/valid/minimal.json");
    CHECK(!example.is_discarded());
    exec::SuiteManifest manifest{};
    exec::from_json(example, manifest);
    nlohmann::json emitted;
    exec::to_json(emitted, manifest);
    check_document("suite-manifest", "exec::SuiteManifest::to_json", emitted);
    CHECK(emitted["suite_id"] == "minimal");
    CHECK(emitted["apps"].size() == 1U);
    CHECK(emitted["apps"][0]["command"] == "/opt/nexigen/sensor");
    check_lenient_extra_fields("suite-manifest", "exec::SuiteManifest::from_json", emitted,
                               [](const nlohmann::json& document, const std::string&) {
                                   exec::SuiteManifest parsed{};
                                   exec::from_json(document, parsed);
                                   return parsed.version == 1U && parsed.suite_id == "minimal" &&
                                          parsed.apps.size() == 1U;
                               });
    nlohmann::json recorder_extra = emitted["recorder"];
    recorder_extra["unknown_recorder_section_field"] = true;
    exec::RecorderConfig recorder_parsed{};
    exec::from_json(recorder_extra, recorder_parsed);
    CHECK(recorder_parsed.process == manifest.recorder.process);
    nlohmann::json emitted_with_recorder_extra = emitted;
    emitted_with_recorder_extra["recorder"] = recorder_extra;
    check_document("suite-manifest", "lenient recorder section extra", emitted_with_recorder_extra);
    for (const std::string& name : schema_example_names("suite-manifest", "invalid")) {
        const std::string relative = "suite-manifest/invalid/" + name;
        const nlohmann::json document = load_schema_example_json(relative);
        schema_rejects("suite-manifest", relative, document);
    }
}

void test_logging_config_contract() {
    nexigen::logging::Settings settings{};
    settings.loaded = true;
    nlohmann::json emitted;
    nexigen::logging::to_json(emitted, settings);
    check_document("logging-config", "logging::to_json", emitted);
    auto loader = [](const nlohmann::json& document, const std::string& name) {
        const auto path = write_document(name + ".json", document);
        nexigen::logging::Settings parsed{};
        return nexigen::logging::load_logging_settings(core::SettingsPath{path.string()}, parsed,
                                                       false)
            .has_value();
    };
    check_examples_with_loader("logging-config", "logging::load_logging_settings", loader, true);
    const nlohmann::json valid =
        load_schema_example_json("logging-config/valid/iceoryx2-only.json");
    nlohmann::json extra = valid;
    extra["unknown_logging_key"] = nlohmann::json{{"nested", 1}};
    extra["sinks"]["extra_sink"] = true;
    check_document("logging-config", "lenient logging parser extra", extra);
    CHECK(loader(extra, "lenient-logging-extra"));
}

void test_metrics_config_contract() {
    nexigen::metrics::Settings settings{};
    settings.loaded = true;
    nlohmann::json emitted;
    nexigen::metrics::to_json(emitted, settings);
    check_document("metrics-config", "metrics::to_json", emitted);
    auto loader = [](const nlohmann::json& document, const std::string& name) {
        const auto path = write_document(name + ".json", document);
        nexigen::metrics::Settings parsed{};
        return nexigen::metrics::load_metrics_settings(core::SettingsPath{path.string()}, parsed,
                                                       false)
            .has_value();
    };
    check_examples_with_loader("metrics-config", "metrics::load_metrics_settings", loader, true);
    const nlohmann::json valid =
        load_schema_example_json("metrics-config/valid/iceoryx2-only.json");
    nlohmann::json extra = valid;
    extra["unknown_metrics_key"] = 3;
    check_document("metrics-config", "lenient metrics parser extra", extra);
    CHECK(loader(extra, "lenient-metrics-extra"));
}

void test_tracing_config_contract() {
    nexigen::tracing::Settings settings{};
    settings.loaded = true;
    nlohmann::json emitted;
    nexigen::tracing::to_json(emitted, settings);
    check_document("tracing-config", "tracing::to_json", emitted);
    auto loader = [](const nlohmann::json& document, const std::string& name) {
        const auto path = write_document(name + ".json", document);
        nexigen::tracing::Settings parsed{};
        return nexigen::tracing::load_tracing_settings(core::SettingsPath{path.string()}, parsed,
                                                       false)
            .has_value();
    };
    check_examples_with_loader("tracing-config", "tracing::load_tracing_settings", loader, true);
    const nlohmann::json valid =
        load_schema_example_json("tracing-config/valid/iceoryx2-only.json");
    nlohmann::json extra = valid;
    extra["unknown_tracing_key"] = true;
    check_document("tracing-config", "lenient tracing parser extra", extra);
    CHECK(loader(extra, "lenient-tracing-extra"));
}

void test_config_emitters_and_new_schemas() {
    // @scenario quality/json-schema-conformance#Config emitters match schemas
    // clang-format off
    // @scenario quality/json-schema-conformance#Generated instance config documents match new schemas
    // clang-format on
    nexigen::chrono::Settings chrono_settings{};
    chrono_settings.loaded = true;
    chrono_settings.options.collect_interval = std::chrono::nanoseconds{250000};
    chrono_settings.segment_name = "/nexigen-timebase";
    nlohmann::json chrono_doc;
    nexigen::chrono::to_json(chrono_doc, chrono_settings);
    check_document("chrono-config", "chrono::Settings::to_json", chrono_doc);
    auto chrono_loader = [](const nlohmann::json& document, const std::string& name) {
        const auto path = write_document(name + ".json", document);
        nexigen::chrono::Settings parsed{};
        return nexigen::chrono::load_chrono_settings(core::SettingsPath{path.string()}, parsed,
                                                     false)
            .has_value();
    };
    for (const std::string& name : schema_example_names("chrono-config", "valid")) {
        const std::string relative = "chrono-config/valid/" + name;
        const nlohmann::json document = load_schema_example_json(relative);
        check_document("chrono-config", "fixture:" + relative, document);
        CHECK(chrono_loader(document, "chrono-valid-" + name));
    }
    for (const std::string& name : schema_example_names("chrono-config", "invalid")) {
        const std::string relative = "chrono-config/invalid/" + name;
        const nlohmann::json document = load_schema_example_json(relative);
        schema_rejects("chrono-config", relative, document);
    }
    CHECK(!chrono_loader(load_schema_example_json("chrono-config/invalid/negative_interval.json"),
                         "chrono-invalid-negative"));
    CHECK(!chrono_loader(load_schema_example_json("chrono-config/invalid/bad_worker_mode.json"),
                         "chrono-invalid-mode"));

    // supervision.json
    app::SupervisionSettings supervision{};
    supervision.loaded = true;
    supervision.checkpoint_service = "Nexigen/run-1/PHM/CP";
    supervision.claim.channel = "Nexigen/run-1/PHM/Claim";
    supervision.claim.event = "Nexigen/run-1/PHM/ClaimEvent";
    supervision.claim.interval = std::chrono::milliseconds{500};
    nlohmann::json supervision_doc;
    app::to_json(supervision_doc, supervision);
    check_document("supervision-config", "app::SupervisionSettings::to_json", supervision_doc);
    auto supervision_loader = [](const nlohmann::json& document, const std::string& name) {
        const auto path = write_document(name + ".json", document);
        app::SupervisionSettings parsed{};
        return app::load_supervision_settings(core::SettingsPath{path.string()}, parsed)
            .has_value();
    };
    for (const std::string& name : schema_example_names("supervision-config", "valid")) {
        const std::string relative = "supervision-config/valid/" + name;
        const nlohmann::json document = load_schema_example_json(relative);
        check_document("supervision-config", "fixture:" + relative, document);
        CHECK(supervision_loader(document, "supervision-valid-" + name));
    }
    for (const std::string& name : schema_example_names("supervision-config", "invalid")) {
        const std::string relative = "supervision-config/invalid/" + name;
        const nlohmann::json document = load_schema_example_json(relative);
        schema_rejects("supervision-config", relative, document);
    }
    CHECK(!supervision_loader(
        load_schema_example_json("supervision-config/invalid/negative_interval.json"),
        "supervision-invalid-negative"));
    CHECK(!supervision_loader(load_schema_example_json("supervision-config/invalid/bad_claim.json"),
                              "supervision-invalid-claim"));

    // application.json (background_cpus emitted by exec/instance, parsed by app)
    app::Settings app_settings{};
    app_settings.background_cpus = runtime::CpuSet::from_core_mask(0x5ULL);
    nlohmann::json app_doc;
    app::to_json(app_doc, app_settings);
    check_document("application-config", "app::Settings::to_json", app_doc);
    nlohmann::json cpus;
    runtime::to_json(cpus, app_settings.background_cpus);
    const nlohmann::json instance{{"background_cpus", cpus}};
    check_document("application-config", "exec instance application.json emitter", instance);
    CHECK(cpus == nlohmann::json::array({0, 2}));
    auto application_loader = [](const nlohmann::json& document, const std::string& name) {
        const auto path = write_document(name + ".json", document);
        app::Settings parsed{};
        return app::load_application_settings(core::SettingsPath{path.string()}, parsed)
            .has_value();
    };
    check_examples_with_loader("application-config", "app::load_application_settings",
                               application_loader, true);
    nlohmann::json app_extra = instance;
    app_extra["unknown_application_key"] = "kept";
    check_document("application-config", "lenient application parser extra", app_extra);
    CHECK(application_loader(app_extra, "lenient-application-extra"));

    // recd.json (RecorderDaemonConfig)
    nexigen::recorder::RecorderDaemonConfig recorder{};
    recorder.session_root = "/tmp/sessions";
    recorder.run_id = "run-1";
    nlohmann::json recorder_doc;
    nexigen::recorder::to_json(recorder_doc, recorder);
    check_document("recorder-config", "recorder::RecorderDaemonConfig::to_json", recorder_doc);
    auto recorder_loader = [](const nlohmann::json& document, const std::string& name) {
        const auto path = write_document(name + ".json", document);
        nexigen::recorder::RecorderDaemonConfig parsed{};
        return nexigen::recorder::load_recorder_daemon_config(path.string(), parsed).has_value();
    };
    check_examples_with_loader("recorder-config", "recorder::load_recorder_daemon_config",
                               recorder_loader, true);
    const nlohmann::json recorder_valid =
        load_schema_example_json("recorder-config/valid/generated.json");
    nlohmann::json recorder_extra = recorder_valid;
    recorder_extra["unknown_recorder_key"] = 1;
    check_document("recorder-config", "lenient recorder parser extra", recorder_extra);
    CHECK(recorder_loader(recorder_extra, "lenient-recorder-extra"));

#ifdef NEXIGEN_TEST_HAS_PROBE
    nexigen::tools::probe::ProbeConfig probe{};
    nlohmann::json probe_doc;
    nexigen::tools::probe::to_json(probe_doc, probe);
    check_document("probe-config", "probe::ProbeConfig::to_json", probe_doc);
    for (const std::string& name : schema_example_names("probe-config", "valid")) {
        const std::string relative = "probe-config/valid/" + name;
        const std::string text =
            read_text(std::filesystem::path(NEXIGEN_SCHEMA_EXAMPLE_DIR) / relative);
        CHECK(nexigen::tools::probe::parse_probe_config_text(text).has_value());
    }
    for (const std::string& name : schema_example_names("probe-config", "invalid")) {
        const std::string relative = "probe-config/invalid/" + name;
        const std::string text =
            read_text(std::filesystem::path(NEXIGEN_SCHEMA_EXAMPLE_DIR) / relative);
        CHECK(!nexigen::tools::probe::parse_probe_config_text(text).has_value());
    }
#endif
}

void test_conformance_failure_diagnostics() {
    // @scenario quality/json-schema-conformance#Conformance failure names emitter and path
    const nlohmann::json missing_required =
        nlohmann::json{{"probe_socket", "/run/nexigen-probe/probe.sock"}};
    const std::string failure =
        conformance_failure("metrics-bridge-config", "emitter:missing_required", missing_required);
    CHECK(failure.find("metrics-bridge-config") != std::string::npos);
    CHECK(failure.find("emitter:missing_required") != std::string::npos);
    CHECK(failure.find("path=$") != std::string::npos);
    CHECK(failure.find("keyword=required") != std::string::npos);

    const nlohmann::json wrong_type = nlohmann::json{{"process", 7}};
    const std::string type_failure =
        conformance_failure("metrics-bridge-config", "emitter:wrong_type", wrong_type);
    CHECK(type_failure.find("path=process") != std::string::npos);
    CHECK(type_failure.find("keyword=type") != std::string::npos);

    const nlohmann::json unknown = nlohmann::json{{"process", "metrics_bridge"}, {"extra", 1}};
    const std::string extra_failure =
        conformance_failure("metrics-bridge-config", "emitter:unknown_strict", unknown);
    CHECK(extra_failure.find("path=$") != std::string::npos);
    CHECK(extra_failure.find("keyword=additionalProperties") != std::string::npos);
}

} // namespace

int main() {
    test_parity_fixtures();
    test_descriptor_schema_parity();
    test_metrics_bridge_config_contract();
    test_suite_manifest_contract();
    test_logging_config_contract();
    test_metrics_config_contract();
    test_tracing_config_contract();
    test_config_emitters_and_new_schemas();
    test_conformance_failure_diagnostics();
    std::error_code error;
    std::filesystem::remove_all(scratch_dir(), error);
    std::printf("json_schema_conformance: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
