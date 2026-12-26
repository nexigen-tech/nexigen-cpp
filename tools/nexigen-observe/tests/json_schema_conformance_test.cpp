// Observe JSON schema conformance: envelopes, all 8 SSE events, HostSnapshot,
// UI preference profiles, strict ObserveConfig and probe config (ADR 0109).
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

#include "../../../tests/support/field_coverage.hpp"
#include "../../../tests/support/json_conformance.hpp"

#include <nexigen/observe/api_error.hpp>
#include <nexigen/observe/host_snapshot.hpp>
#include <nexigen/observe/host_source_status.hpp>
#include <nexigen/observe/host_warning.hpp>
#include <nexigen/observe/live_model.hpp>
#include <nexigen/observe/observe_config.hpp>
#include <nexigen/observe/observe_envelope.hpp>
#include <nexigen/observe/observe_log_record.hpp>
#include <nexigen/observe/sse_event_type.hpp>

// Private generated production validators are exercised through test-only
// relative includes (never linked into production targets).
#include "../../../src/app/generated/json_schema_validation.hpp"
#include "../../../src/chrono/generated/json_schema_validation.hpp"
#include "../../../src/exec/generated/json_schema_validation.hpp"
#include "../../../src/logging/generated/json_schema_validation.hpp"
#include "../../../src/metrics/generated/json_schema_validation.hpp"
#include "../../../src/recorder/generated/json_schema_validation.hpp"
#include "../../../src/tracing/generated/json_schema_validation.hpp"
#include "../../../tools/nexigen-observe/src/generated/json_schema_validation.hpp"
#include "../../../tools/nexigen-probe/src/generated/json_schema_validation.hpp"

#ifdef NEXIGEN_TEST_HAS_PROBE
#include <nexigen/tools/probe/probe_config_parse.hpp>
#endif

namespace observe = nexigen::observe;
namespace contracts = nexigen::tools::contracts;

namespace {

int g_checks = 0;
int g_failures = 0;

#define NX_CHECK(...)                                                                              \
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

struct ProductionValidation {
    bool available{false};
    bool ok{true};
    std::string path{};
    std::string keyword{};
};

template <class Failure, class Validator>
ProductionValidation run_typed_production(Validator validator, const nlohmann::json& document) {
    ProductionValidation result{};
    result.available = true;
    Failure failure{};
    result.ok = validator(document, failure);
    if (!result.ok) {
        result.path = failure.path;
        result.keyword = failure.keyword;
    }
    return result;
}

ProductionValidation validate_logging_production_full(std::string_view schema_id,
                                                      const nlohmann::json& document) {
    using logging_failure = nexigen::logging::generated_json_schema::ValidationFailure;
    if (schema_id == "logging-config") {
        return run_typed_production<logging_failure>(
            nexigen::logging::generated_json_schema::validate_logging_config, document);
    }
    if (schema_id == "file-logger-config") {
        return run_typed_production<logging_failure>(
            nexigen::logging::generated_json_schema::validate_file_logger_config, document);
    }
    if (schema_id == "console-logger-config") {
        return run_typed_production<logging_failure>(
            nexigen::logging::generated_json_schema::validate_console_logger_config, document);
    }
    if (schema_id == "iceoryx2-logger-config") {
        return run_typed_production<logging_failure>(
            nexigen::logging::generated_json_schema::validate_iceoryx2_logger_config, document);
    }
    if (schema_id == "log-daemon-config") {
        return run_typed_production<logging_failure>(
            nexigen::logging::generated_json_schema::validate_log_daemon_config, document);
    }
    return {};
}

ProductionValidation validate_logging_production_partial(std::string_view schema_id,
                                                         const nlohmann::json& document) {
    using logging_failure = nexigen::logging::generated_json_schema::ValidationFailure;
    if (schema_id == "logging-config") {
        return run_typed_production<logging_failure>(
            nexigen::logging::generated_json_schema::validate_logging_config_partial, document);
    }
    if (schema_id == "file-logger-config") {
        return run_typed_production<logging_failure>(
            nexigen::logging::generated_json_schema::validate_file_logger_config_partial, document);
    }
    if (schema_id == "console-logger-config") {
        return run_typed_production<logging_failure>(
            nexigen::logging::generated_json_schema::validate_console_logger_config_partial,
            document);
    }
    if (schema_id == "iceoryx2-logger-config") {
        return run_typed_production<logging_failure>(
            nexigen::logging::generated_json_schema::validate_iceoryx2_logger_config_partial,
            document);
    }
    if (schema_id == "log-daemon-config") {
        return run_typed_production<logging_failure>(
            nexigen::logging::generated_json_schema::validate_log_daemon_config_partial, document);
    }
    return {};
}

ProductionValidation validate_production(std::string_view schema_id,
                                         const nlohmann::json& document) {
    using observe_failure = nexigen::observe::generated_json_schema::ValidationFailure;
    using probe_failure = nexigen::tools::probe::generated_json_schema::ValidationFailure;
    using app_failure = nexigen::app::generated_json_schema::ValidationFailure;
    using chrono_failure = nexigen::chrono::generated_json_schema::ValidationFailure;
    using exec_failure = nexigen::exec::generated_json_schema::ValidationFailure;
    using metrics_failure = nexigen::metrics::generated_json_schema::ValidationFailure;
    using recorder_failure = nexigen::recorder::generated_json_schema::ValidationFailure;
    using tracing_failure = nexigen::tracing::generated_json_schema::ValidationFailure;
    if (schema_id == "observe-config") {
        return run_typed_production<observe_failure>(
            nexigen::observe::generated_json_schema::validate_observe_config, document);
    }
    if (schema_id == "probe-config") {
        return run_typed_production<probe_failure>(
            nexigen::tools::probe::generated_json_schema::validate_probe_config, document);
    }
    if (schema_id == "application-config") {
        return run_typed_production<app_failure>(
            nexigen::app::generated_json_schema::validate_application_config, document);
    }
    if (schema_id == "supervision-config") {
        return run_typed_production<app_failure>(
            nexigen::app::generated_json_schema::validate_supervision_config, document);
    }
    if (schema_id == "chrono-config") {
        return run_typed_production<chrono_failure>(
            nexigen::chrono::generated_json_schema::validate_chrono_config, document);
    }
    if (schema_id == "metrics-bridge-config") {
        return run_typed_production<exec_failure>(
            nexigen::exec::generated_json_schema::validate_metrics_bridge_config, document);
    }
    if (schema_id == "recorder-config") {
        return run_typed_production<exec_failure>(
            nexigen::exec::generated_json_schema::validate_recorder_config, document);
    }
    if (schema_id == "suite-manifest") {
        return run_typed_production<exec_failure>(
            nexigen::exec::generated_json_schema::validate_suite_manifest, document);
    }
    if (const ProductionValidation logging_result =
            validate_logging_production_full(schema_id, document);
        logging_result.available) {
        return logging_result;
    }
    if (schema_id == "metrics-config") {
        return run_typed_production<metrics_failure>(
            nexigen::metrics::generated_json_schema::validate_metrics_config, document);
    }
    if (schema_id == "tracing-config") {
        return run_typed_production<tracing_failure>(
            nexigen::tracing::generated_json_schema::validate_tracing_config, document);
    }
    const bool mirror_available = sizeof(recorder_failure) > 0U;
    static_cast<void>(mirror_available);
    return ProductionValidation{};
}

ProductionValidation validate_production_partial(std::string_view schema_id,
                                                 const nlohmann::json& document) {
    using observe_failure = nexigen::observe::generated_json_schema::ValidationFailure;
    using probe_failure = nexigen::tools::probe::generated_json_schema::ValidationFailure;
    using app_failure = nexigen::app::generated_json_schema::ValidationFailure;
    using chrono_failure = nexigen::chrono::generated_json_schema::ValidationFailure;
    using exec_failure = nexigen::exec::generated_json_schema::ValidationFailure;
    using metrics_failure = nexigen::metrics::generated_json_schema::ValidationFailure;
    using tracing_failure = nexigen::tracing::generated_json_schema::ValidationFailure;
    if (schema_id == "observe-config") {
        return run_typed_production<observe_failure>(
            nexigen::observe::generated_json_schema::validate_observe_config_partial, document);
    }
    if (schema_id == "probe-config") {
        return run_typed_production<probe_failure>(
            nexigen::tools::probe::generated_json_schema::validate_probe_config_partial, document);
    }
    if (schema_id == "application-config") {
        return run_typed_production<app_failure>(
            nexigen::app::generated_json_schema::validate_application_config_partial, document);
    }
    if (schema_id == "supervision-config") {
        return run_typed_production<app_failure>(
            nexigen::app::generated_json_schema::validate_supervision_config_partial, document);
    }
    if (schema_id == "chrono-config") {
        return run_typed_production<chrono_failure>(
            nexigen::chrono::generated_json_schema::validate_chrono_config_partial, document);
    }
    if (schema_id == "metrics-bridge-config") {
        return run_typed_production<exec_failure>(
            nexigen::exec::generated_json_schema::validate_metrics_bridge_config_partial, document);
    }
    if (schema_id == "recorder-config") {
        return run_typed_production<exec_failure>(
            nexigen::exec::generated_json_schema::validate_recorder_config_partial, document);
    }
    if (schema_id == "suite-manifest") {
        return run_typed_production<exec_failure>(
            nexigen::exec::generated_json_schema::validate_suite_manifest_partial, document);
    }
    if (const ProductionValidation logging_result =
            validate_logging_production_partial(schema_id, document);
        logging_result.available) {
        return logging_result;
    }
    if (schema_id == "metrics-config") {
        return run_typed_production<metrics_failure>(
            nexigen::metrics::generated_json_schema::validate_metrics_config_partial, document);
    }
    if (schema_id == "tracing-config") {
        return run_typed_production<tracing_failure>(
            nexigen::tracing::generated_json_schema::validate_tracing_config_partial, document);
    }
    return ProductionValidation{};
}

ProductionValidation validate_production_profile(std::string_view schema_id,
                                                 std::string_view profile,
                                                 const nlohmann::json& document) {
    if (profile == "partial") {
        return validate_production_partial(schema_id, document);
    }
    if (profile == "manifest" && schema_id == "recorder-config") {
        using exec_failure = nexigen::exec::generated_json_schema::ValidationFailure;
        return run_typed_production<exec_failure>(
            nexigen::exec::generated_json_schema::validate_recorder_config_manifest, document);
    }
    return ProductionValidation{};
}

const std::filesystem::path& scratch_dir() {
    static const std::filesystem::path directory =
        std::filesystem::path("/tmp/opencode") /
        ("json-schema-observe-conformance-" + std::to_string(static_cast<long>(::getpid())));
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

[[maybe_unused]] std::string read_text(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    std::ostringstream buffer;
    buffer << input.rdbuf();
    return buffer.str();
}

void check_examples(std::string_view schema_id, std::string_view adapter) {
    const std::string adapter_name(adapter);
    for (const std::string& name : schema_example_names(schema_id, "valid")) {
        const std::string relative = std::string(schema_id) + "/valid/" + name;
        check_document(schema_id, adapter_name + " fixture:" + relative,
                       load_schema_example_json(relative));
    }
    for (const std::string& name : schema_example_names(schema_id, "invalid")) {
        const std::string relative = std::string(schema_id) + "/invalid/" + name;
        schema_rejects(schema_id, relative, load_schema_example_json(relative));
    }
}

void test_field_coverage_probes() {
    const auto coverage =
        nexigen::test_support::field_coverage::verify_field_coverage("observe-conformance");
    g_checks += coverage.checks;
    g_failures += coverage.failures;
}

void test_production_validator_parity() {
    const std::filesystem::path root =
        std::filesystem::path(NEXIGEN_SCHEMA_EXAMPLE_DIR).parent_path().parent_path();
    const std::filesystem::path directory = root / "tests" / "contracts" / "fixtures" / "parity";
    std::ifstream manifest(directory / "manifest.tsv");
    NX_CHECK(manifest.good());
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
        NX_CHECK(cells.size() == 5U || cells.size() == 6U);
        if (cells.size() != 5U && cells.size() != 6U) {
            continue;
        }
        ++fixtures;
        nlohmann::json document =
            nexigen::test_support::load_json_file(directory / "files" / cells[0]);
        NX_CHECK(!document.is_discarded());
        const bool expect_ok = cells[2] == "true";
        const std::string mode = cells.size() == 6U ? cells[5] : "full";
        if (mode == "normalize_full") {
            NX_CHECK(cells[1] == "suite-manifest");
            nexigen::exec::generated_json_schema::normalize_suite_manifest_full(document);
        }
        const ProductionValidation production =
            (mode == "partial" || mode == "manifest")
                ? validate_production_profile(cells[1], mode, document)
                : validate_production(cells[1], document);
        if (!production.available) {
            continue;
        }
        NX_CHECK(production.ok == expect_ok);
        if (!expect_ok && production.ok == expect_ok) {
            NX_CHECK(production.path == cells[3]);
            NX_CHECK(production.keyword == cells[4]);
        }
    }
    NX_CHECK(fixtures >= 80U);
}

void test_observe_http_and_sse_emitters() {
    // @scenario quality/json-schema-conformance#Observe emitters produce schema-valid JSON
    observe::ObserveConfig config{};
    config.listen_host = "127.0.0.1";
    config.listen_port = 0;
    observe::LiveModel model(config);
    model.configure_context("run1", "suite1", "", "", "live");
    model.set_ready(true);
    const observe::TimeBaseInfo time_base = model.time_base();

    auto emit_envelope = [&](std::string_view emitter, nlohmann::json payload) {
        const nlohmann::json document =
            observe::make_envelope_json(1000000000ULL, time_base, std::move(payload));
        return check_document("observe-http-api", emitter, document);
    };
    NX_CHECK(emit_envelope("make_envelope_json health", model.health_json()));
    NX_CHECK(emit_envelope("make_envelope_json overview", model.overview_json()));
    NX_CHECK(emit_envelope("make_envelope_json host", model.host_json()));
    NX_CHECK(emit_envelope("make_envelope_json metrics", model.metrics_json()));
    NX_CHECK(emit_envelope("make_envelope_json suites", model.suites_json()));

    observe::ApiError api_error{404, "not_found", "route not found"};
    nlohmann::json error_document;
    observe::to_json(error_document, api_error);
    check_document("observe-http-api", "observe::ApiError::to_json", error_document);

    // All eight named SSE event payloads, built through the production
    // envelope emitter and the LiveModel payload emitters.
    auto emit_sse = [&](std::string_view event_name, nlohmann::json payload) {
        payload["event"] = std::string(event_name);
        const nlohmann::json document =
            observe::make_envelope_json(1000000000ULL, time_base, std::move(payload));
        return check_document("observe-sse-events",
                              "make_envelope_json SSE " + std::string(event_name), document);
    };
    const nlohmann::json overview = model.overview_json();
    NX_CHECK(emit_sse("entity_delta", nlohmann::json{{"overview", overview}}));
    const nlohmann::json metrics = model.metrics_json();
    NX_CHECK(emit_sse("metric_batch",
                      nlohmann::json{{"points", metrics["series"].size()}, {"metrics", metrics}}));
    NX_CHECK(emit_sse("log_batch", model.logs_json(50, "", "")));
    NX_CHECK(emit_sse("event", nlohmann::json{{"snapshot", overview}}));
    NX_CHECK(emit_sse("app_phase", nlohmann::json{{"app", "app1"}, {"phase", "Running"}}));
    observe::ObserveLogRecord record{};
    record.seq = 4U;
    record.shard = 1U;
    record.slot = 7U;
    record.mono_ns = 998000000ULL;
    record.utc_ns = 1700000000000000000LL;
    record.level = nexigen::core::LogLevel::Info;
    record.file_line = 42U;
    record.message = "observer started";
    nlohmann::json record_json;
    observe::to_json(record_json, record);
    NX_CHECK(
        emit_sse("observe_log", nlohmann::json{{"records", nlohmann::json::array({record_json})},
                                               {"next_seq", 5U},
                                               {"dropped", 0U},
                                               {"gap", false}}));
    NX_CHECK(emit_sse("gap", nlohmann::json{{"reason", "LiveRingOverflow"}, {"dropped", 2U}}));
    NX_CHECK(emit_sse("resync_required", nlohmann::json{{"last_cursor", 12U}}));
    check_examples("observe-http-api", "observe-http-api examples");
    check_examples("observe-sse-events", "observe-sse-events examples");
}

void test_host_snapshot_and_ui_preferences() {
    observe::HostSnapshot snapshot{};
    snapshot.generated_mono_ns = 2000000000ULL;
    observe::HostSourceStatus source{};
    source.id = "cpu";
    source.path = "proc.stat";
    source.available = true;
    source.error_class = "none";
    source.last_update_mono_ns = 2000000000ULL;
    snapshot.sources.push_back(source);
    observe::HostWarning warning{};
    warning.kind = observe::HostWarningKind::SensorThreshold;
    warning.subject = "thermal_zone0";
    warning.detail = "temperature above threshold";
    warning.cpu = -1;
    warning.value = 95000.0;
    warning.threshold = 90000.0;
    warning.mono_ns = 2000000000ULL;
    snapshot.warnings.push_back(warning);
    snapshot.cpu =
        nlohmann::json{{"model", "Example CPU"},
                       {"cpus", nlohmann::json::object()},
                       {"vulnerabilities", nlohmann::json::object()},
                       {"numa", nlohmann::json::array({nlohmann::json{{"node", "node0"}}})}};
    snapshot.interrupts = nlohmann::json{{"interrupts", nlohmann::json::object()},
                                         {"softirqs", nlohmann::json::object()},
                                         {"irq_affinity", nlohmann::json::object()},
                                         {"pcie", nlohmann::json::array()}};
    snapshot.sensors = nlohmann::json{
        {"edac", nlohmann::json::array()},    {"hwmon", nlohmann::json::array()},
        {"pci_aer", nlohmann::json::array()}, {"power_supply", nlohmann::json::array()},
        {"rapl", nlohmann::json::array()},    {"thermal", nlohmann::json::array()}};
    snapshot.inventory =
        nlohmann::json{{"block", nlohmann::json::array()}, {"dmi", nlohmann::json::object()},
                       {"iio", nlohmann::json::array()},   {"iommu", nlohmann::json::array()},
                       {"net", nlohmann::json::array()},   {"nvme", nlohmann::json::array()},
                       {"ptp", nlohmann::json::array()},   {"usb", nlohmann::json::array()}};
    nlohmann::json document;
    observe::to_json(document, snapshot);
    check_document("observe-host-snapshot", "observe::HostSnapshot::to_json", document);
    check_examples("observe-host-snapshot", "observe-host-snapshot examples");

    // UI preferences are browser-local; the shared golden profiles are the
    // emitted contract and are validated through the generated descriptors.
    check_examples("observe-ui-preferences", "observe-ui-preferences examples");
    const nlohmann::json defaults =
        load_schema_example_json("observe-ui-preferences/valid/defaults.json");
    check_document("observe-ui-preferences", "ui preference default profile", defaults);
    NX_CHECK(defaults["version"] == 1);
    NX_CHECK(defaults["console"]["min_level"] == "info");
}

void test_observe_config_strict_contract() {
    // clang-format off
    // @scenario quality/json-schema-production-validation#Strict observe and probe configs validate before projection
    // clang-format on
    observe::ObserveConfig config{};
    config.listen_host = "127.0.0.1";
    config.listen_port = 8090;
    config.logging.directory = "./logs/observe";
    config.logging.file_name = "observe.jsonl";
    config.sample_interval_ms = 1000U;
    config.live_window_minutes = 60U;
    config.max_series = 128U;
    NX_CHECK(config.validate().has_value());
    nlohmann::json encoded;
    observe::to_json(encoded, config);
    check_document("observe-config", "observe::ObserveConfig::to_json", encoded);

    for (const std::string& name : schema_example_names("observe-config", "valid")) {
        const std::string relative = "observe-config/valid/" + name;
        const nlohmann::json document = load_schema_example_json(relative);
        check_document("observe-config", "valid fixture:" + relative, document);
        observe::ObserveConfig parsed{};
        NX_CHECK(observe::from_json_strict(document, parsed));
        const auto path = write_document("observe-valid-" + name, document);
        observe::ObserveConfig loaded{};
        std::string error;
        NX_CHECK(observe::load_config_file(path.string(), loaded, error).has_value());
    }
    for (const std::string& name : schema_example_names("observe-config", "invalid")) {
        const std::string relative = "observe-config/invalid/" + name;
        const nlohmann::json document = load_schema_example_json(relative);
        schema_rejects("observe-config", relative, document);
        observe::ObserveConfig parsed{};
        NX_CHECK(!observe::from_json_strict(document, parsed));
        const auto path = write_document("observe-invalid-" + name, document);
        observe::ObserveConfig loaded{};
        std::string error;
        NX_CHECK(!observe::load_config_file(path.string(), loaded, error).has_value());
    }
    // Strict error diagnostics stay consistent with schema failures.
    const nlohmann::json bad = nlohmann::json{{"unknown_key", true}};
    const std::string failure =
        conformance_failure("observe-config", "strict ObserveConfig fixture", bad);
    NX_CHECK(failure.find("observe-config") != std::string::npos);
    NX_CHECK(failure.find("path=$") != std::string::npos);
    NX_CHECK(failure.find("keyword=additionalProperties") != std::string::npos);
}

#ifdef NEXIGEN_TEST_HAS_PROBE
void test_probe_config_if_available() {
    nexigen::tools::probe::ProbeConfig probe{};
    nlohmann::json encoded;
    nexigen::tools::probe::to_json(encoded, probe);
    check_document("probe-config", "probe::ProbeConfig::to_json", encoded);
    for (const std::string& name : schema_example_names("probe-config", "valid")) {
        const std::string relative = "probe-config/valid/" + name;
        const std::string text =
            read_text(std::filesystem::path(NEXIGEN_SCHEMA_EXAMPLE_DIR) / relative);
        NX_CHECK(nexigen::tools::probe::parse_probe_config_text(text).has_value());
    }
    for (const std::string& name : schema_example_names("probe-config", "invalid")) {
        const std::string relative = "probe-config/invalid/" + name;
        const std::string text =
            read_text(std::filesystem::path(NEXIGEN_SCHEMA_EXAMPLE_DIR) / relative);
        NX_CHECK(!nexigen::tools::probe::parse_probe_config_text(text).has_value());
    }
}
#endif

} // namespace

int main() {
    test_field_coverage_probes();
    test_production_validator_parity();
    test_observe_http_and_sse_emitters();
    test_host_snapshot_and_ui_preferences();
    test_observe_config_strict_contract();
#ifdef NEXIGEN_TEST_HAS_PROBE
    test_probe_config_if_available();
#endif
    std::error_code error;
    std::filesystem::remove_all(scratch_dir(), error);
    std::printf("observe_json_schema_conformance: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
