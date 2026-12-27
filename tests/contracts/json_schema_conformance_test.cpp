// COM-free JSON schema conformance: parity fixtures, descriptor drift and real
// production emitters/parsers for config and manifest contracts (ADR 0109).
#include <algorithm>
#include "../support/metrics_config_drafts.hpp"
#include "../support/logging_config_drafts.hpp"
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
#include "../support/field_coverage.hpp"
#include "../support/json_conformance.hpp"

#include <nexigen/app/app_settings.hpp>
#include <nexigen/app/supervision_settings.hpp>
#include <nexigen/chrono/settings.hpp>
#include <nexigen/chrono/time_base_daemon_config.hpp>
#include <nexigen/com/telemetry_spool_config.hpp>
#include <nexigen/core/settings_paths.hpp>
#include <nexigen/exec/suite/metrics_bridge_config.hpp>
#include <nexigen/exec/suite/recorder_config.hpp>
#include <nexigen/exec/suite/suite_manifest.hpp>
#include <nexigen/logging/console_logger.hpp>
#include <nexigen/logging/file_logger.hpp>
#include <nexigen/logging/iceoryx2_logger.hpp>
#include <nexigen/logging/log_daemon_config.hpp>
#include <nexigen/logging/settings.hpp>
#include <nexigen/metrics/iceoryx2_metric_sink_config.hpp>
#include <nexigen/metrics/metric_daemon_config.hpp>
#include <nexigen/metrics/metric_provider_config.hpp>
#include <nexigen/metrics/metrics_settings.hpp>
#include <nexigen/recorder/recorder_daemon_config.hpp>
#include <nexigen/runtime/thread_management_json.hpp>
#include <nexigen/tools/contracts/json_schema_validator.hpp>
#include <nexigen/tracing/iceoryx2_trace_sink_config.hpp>
#include <nexigen/tracing/trace_daemon_config.hpp>
#include <nexigen/tracing/tracer_provider_config.hpp>
#include <nexigen/tracing/tracing_settings.hpp>

// Private production validators are exercised by tests only through relative
// includes; production code never links or includes tools/json-contracts.
#include "../../src/app/generated/json_schema_validation.hpp"
#include "../../src/chrono/generated/json_schema_validation.hpp"
#include "../../src/com/generated/json_schema_validation.hpp"
#include "../../src/exec/generated/json_schema_validation.hpp"
#include "../../src/logging/generated/json_schema_validation.hpp"
#include "../../src/metrics/generated/json_schema_validation.hpp"
#include "../../src/recorder/generated/json_schema_validation.hpp"
#include "../../src/tracing/generated/json_schema_validation.hpp"
#include "../../tools/nexigen-observe/src/generated/json_schema_validation.hpp"
#include "../../tools/nexigen-probe/src/generated/json_schema_validation.hpp"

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

struct ProductionValidation {
    bool available{false};
    bool ok{true};
    std::string path{};
    std::string keyword{};
};

template <class Validator>
ProductionValidation run_production(Validator validator, const nlohmann::json& document) {
    ProductionValidation result{};
    result.available = true;
    struct Failure {
        char path[256]{};
        char keyword[64]{};
    } failure{};
    result.ok = validator(document, failure);
    if (!result.ok) {
        result.path = failure.path;
        result.keyword = failure.keyword;
    }
    return result;
}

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

#include "chrono_schema_validation_helpers.hpp"
#include "com_schema_validation_helpers.hpp"
#include "tracing_schema_validation_helpers.hpp"

ProductionValidation validate_production(std::string_view schema_id,
                                         const nlohmann::json& document) {
    using observe_failure = nexigen::observe::generated_json_schema::ValidationFailure;
    using probe_failure = nexigen::tools::probe::generated_json_schema::ValidationFailure;
    using app_failure = nexigen::app::generated_json_schema::ValidationFailure;
    using exec_failure = nexigen::exec::generated_json_schema::ValidationFailure;
    using metrics_failure = nexigen::metrics::generated_json_schema::ValidationFailure;
    using recorder_failure = nexigen::recorder::generated_json_schema::ValidationFailure;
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
    if (schema_id == "metric-provider-config") {
        return run_typed_production<metrics_failure>(
            nexigen::metrics::generated_json_schema::validate_metric_provider_config, document);
    }
    if (schema_id == "metric-daemon-config") {
        return run_typed_production<metrics_failure>(
            nexigen::metrics::generated_json_schema::validate_metric_daemon_config, document);
    }
    if (schema_id == "iceoryx2-metric-sink-config") {
        return run_typed_production<metrics_failure>(
            nexigen::metrics::generated_json_schema::validate_iceoryx2_metric_sink_config,
            document);
    }
    if (schema_id == "metrics-config") {
        return run_typed_production<metrics_failure>(
            nexigen::metrics::generated_json_schema::validate_metrics_config, document);
    }
    if (const ProductionValidation tracing_result =
            validate_tracing_production(schema_id, document);
        tracing_result.available) {
        return tracing_result;
    }
    if (const ProductionValidation chrono_or_com_result =
            validate_chrono_or_com_production(schema_id, document);
        chrono_or_com_result.available) {
        return chrono_or_com_result;
    }
    const bool recorder_mirror_compiles = sizeof(recorder_failure) > 0U;
    static_cast<void>(recorder_mirror_compiles);
    return ProductionValidation{};
}

ProductionValidation validate_production_partial(std::string_view schema_id,
                                                 const nlohmann::json& document) {
    using observe_failure = nexigen::observe::generated_json_schema::ValidationFailure;
    using probe_failure = nexigen::tools::probe::generated_json_schema::ValidationFailure;
    using app_failure = nexigen::app::generated_json_schema::ValidationFailure;
    using exec_failure = nexigen::exec::generated_json_schema::ValidationFailure;
    using metrics_failure = nexigen::metrics::generated_json_schema::ValidationFailure;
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
    if (schema_id == "metric-provider-config") {
        return run_typed_production<metrics_failure>(
            nexigen::metrics::generated_json_schema::validate_metric_provider_config_partial,
            document);
    }
    if (schema_id == "metric-daemon-config") {
        return run_typed_production<metrics_failure>(
            nexigen::metrics::generated_json_schema::validate_metric_daemon_config_partial,
            document);
    }
    if (schema_id == "iceoryx2-metric-sink-config") {
        return run_typed_production<metrics_failure>(
            nexigen::metrics::generated_json_schema::validate_iceoryx2_metric_sink_config_partial,
            document);
    }
    if (schema_id == "metrics-config") {
        return run_typed_production<metrics_failure>(
            nexigen::metrics::generated_json_schema::validate_metrics_config_partial, document);
    }
    if (const ProductionValidation chrono_or_com_result =
            validate_chrono_or_com_production_partial(schema_id, document);
        chrono_or_com_result.available) {
        return chrono_or_com_result;
    }
    return validate_tracing_production_partial(schema_id, document);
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
        ("json-schema-conformance-" + std::to_string(static_cast<long>(::getpid())));
    static const bool ready = [] {
        std::error_code error;
        std::filesystem::create_directories(directory, error);
        return true;
    }();
    (void)ready;
    return directory;
}

template <class Failure, class Validator>
void check_hostile_validator(const char* schema_id, Validator validator,
                             const std::vector<nlohmann::json>& hostile_documents) {
    for (const nlohmann::json& document : hostile_documents) {
        Failure failure{};
        const bool ok = validator(document, failure);
        const auto* path_end = std::find(failure.path, failure.path + sizeof(failure.path), '\0');
        const auto* keyword_end =
            std::find(failure.keyword, failure.keyword + sizeof(failure.keyword), '\0');
        ++g_checks;
        if (path_end == failure.path + sizeof(failure.path) ||
            keyword_end == failure.keyword + sizeof(failure.keyword) ||
            (!ok && keyword_end == failure.keyword)) {
            ++g_failures;
            std::fprintf(stderr,
                         "FAIL hostile production validator schema=%s ok=%d path_terminated=%d "
                         "keyword_terminated=%d\n",
                         schema_id, ok ? 1 : 0,
                         path_end != failure.path + sizeof(failure.path) ? 1 : 0,
                         keyword_end != failure.keyword + sizeof(failure.keyword) ? 1 : 0);
        }
    }
}

void test_hostile_production_validators() {
    // clang-format off
    // @scenario quality/json-schema-production-validation#Validators are bounded and non-throwing
    // clang-format on
    std::vector<nlohmann::json> hostile;
    hostile.push_back(nlohmann::json::array({1, 2, 3}));
    hostile.push_back(nlohmann::json(std::string(4096U, 'x')));
    nlohmann::json long_key = nlohmann::json::object();
    long_key[std::string(1024U, 'k')] = 11;
    hostile.push_back(std::move(long_key));
    nlohmann::json deep = 1;
    for (int depth = 0; depth < 600; ++depth) {
        deep = nlohmann::json{{"nested", std::move(deep)}};
    }
    hostile.push_back(std::move(deep));

    using app_failure = nexigen::app::generated_json_schema::ValidationFailure;
    using chrono_failure = nexigen::chrono::generated_json_schema::ValidationFailure;
    using com_failure = nexigen::com::generated_json_schema::ValidationFailure;
    using exec_failure = nexigen::exec::generated_json_schema::ValidationFailure;
    using logging_failure = nexigen::logging::generated_json_schema::ValidationFailure;
    using metrics_failure = nexigen::metrics::generated_json_schema::ValidationFailure;
    using recorder_failure = nexigen::recorder::generated_json_schema::ValidationFailure;
    using tracing_failure = nexigen::tracing::generated_json_schema::ValidationFailure;
    using observe_failure = nexigen::observe::generated_json_schema::ValidationFailure;
    using probe_failure = nexigen::tools::probe::generated_json_schema::ValidationFailure;

    check_hostile_validator<app_failure>(
        "application-config", nexigen::app::generated_json_schema::validate_application_config,
        hostile);
    check_hostile_validator<app_failure>(
        "supervision-config", nexigen::app::generated_json_schema::validate_supervision_config,
        hostile);
    check_hostile_validator<chrono_failure>(
        "chrono-config", nexigen::chrono::generated_json_schema::validate_chrono_config, hostile);
    check_hostile_validator<chrono_failure>(
        "chrono-provider-config",
        nexigen::chrono::generated_json_schema::validate_chrono_provider_config, hostile);
    check_hostile_validator<chrono_failure>(
        "time-base-daemon-config",
        nexigen::chrono::generated_json_schema::validate_time_base_daemon_config, hostile);
    check_hostile_validator<com_failure>(
        "telemetry-spool-config",
        nexigen::com::generated_json_schema::validate_telemetry_spool_config, hostile);
    check_hostile_validator<exec_failure>(
        "metrics-bridge-config",
        nexigen::exec::generated_json_schema::validate_metrics_bridge_config, hostile);
    check_hostile_validator<exec_failure>(
        "suite-manifest", nexigen::exec::generated_json_schema::validate_suite_manifest, hostile);
    check_hostile_validator<exec_failure>(
        "recorder-config", nexigen::exec::generated_json_schema::validate_recorder_config, hostile);
    check_hostile_validator<recorder_failure>(
        "recorder-config-mirror",
        nexigen::recorder::generated_json_schema::validate_recorder_config, hostile);
    check_hostile_validator<logging_failure>(
        "logging-config", nexigen::logging::generated_json_schema::validate_logging_config,
        hostile);
    check_hostile_validator<metrics_failure>(
        "metrics-config", nexigen::metrics::generated_json_schema::validate_metrics_config,
        hostile);
    check_hostile_validator<metrics_failure>(
        "metric-provider-config",
        nexigen::metrics::generated_json_schema::validate_metric_provider_config, hostile);
    check_hostile_validator<metrics_failure>(
        "metric-daemon-config",
        nexigen::metrics::generated_json_schema::validate_metric_daemon_config, hostile);
    check_hostile_validator<metrics_failure>(
        "iceoryx2-metric-sink-config",
        nexigen::metrics::generated_json_schema::validate_iceoryx2_metric_sink_config, hostile);
    check_hostile_validator<tracing_failure>(
        "tracer-provider-config",
        nexigen::tracing::generated_json_schema::validate_tracer_provider_config, hostile);
    check_hostile_validator<tracing_failure>(
        "trace-daemon-config",
        nexigen::tracing::generated_json_schema::validate_trace_daemon_config, hostile);
    check_hostile_validator<tracing_failure>(
        "iceoryx2-trace-sink-config",
        nexigen::tracing::generated_json_schema::validate_iceoryx2_trace_sink_config, hostile);
    check_hostile_validator<tracing_failure>(
        "tracing-config", nexigen::tracing::generated_json_schema::validate_tracing_config,
        hostile);
    check_hostile_validator<observe_failure>(
        "observe-config", nexigen::observe::generated_json_schema::validate_observe_config,
        hostile);
    check_hostile_validator<probe_failure>(
        "probe-config", nexigen::tools::probe::generated_json_schema::validate_probe_config,
        hostile);
    check_hostile_validator<app_failure>(
        "application-config-partial",
        nexigen::app::generated_json_schema::validate_application_config_partial, hostile);
    check_hostile_validator<app_failure>(
        "supervision-config-partial",
        nexigen::app::generated_json_schema::validate_supervision_config_partial, hostile);
    check_hostile_validator<chrono_failure>(
        "chrono-config-partial",
        nexigen::chrono::generated_json_schema::validate_chrono_config_partial, hostile);
    check_hostile_validator<chrono_failure>(
        "chrono-provider-config-partial",
        nexigen::chrono::generated_json_schema::validate_chrono_provider_config_partial, hostile);
    check_hostile_validator<chrono_failure>(
        "time-base-daemon-config-partial",
        nexigen::chrono::generated_json_schema::validate_time_base_daemon_config_partial, hostile);
    check_hostile_validator<com_failure>(
        "telemetry-spool-config-partial",
        nexigen::com::generated_json_schema::validate_telemetry_spool_config_partial, hostile);
    check_hostile_validator<exec_failure>(
        "metrics-bridge-config-partial",
        nexigen::exec::generated_json_schema::validate_metrics_bridge_config_partial, hostile);
    check_hostile_validator<exec_failure>(
        "suite-manifest-partial",
        nexigen::exec::generated_json_schema::validate_suite_manifest_partial, hostile);
    check_hostile_validator<exec_failure>(
        "recorder-config-partial",
        nexigen::exec::generated_json_schema::validate_recorder_config_partial, hostile);
    check_hostile_validator<logging_failure>(
        "logging-config-partial",
        nexigen::logging::generated_json_schema::validate_logging_config_partial, hostile);
    check_hostile_validator<metrics_failure>(
        "metrics-config-partial",
        nexigen::metrics::generated_json_schema::validate_metrics_config_partial, hostile);
    check_hostile_validator<metrics_failure>(
        "metric-provider-config-partial",
        nexigen::metrics::generated_json_schema::validate_metric_provider_config_partial, hostile);
    check_hostile_validator<metrics_failure>(
        "metric-daemon-config-partial",
        nexigen::metrics::generated_json_schema::validate_metric_daemon_config_partial, hostile);
    check_hostile_validator<metrics_failure>(
        "iceoryx2-metric-sink-config-partial",
        nexigen::metrics::generated_json_schema::validate_iceoryx2_metric_sink_config_partial,
        hostile);
    check_hostile_validator<tracing_failure>(
        "tracer-provider-config-partial",
        nexigen::tracing::generated_json_schema::validate_tracer_provider_config_partial, hostile);
    check_hostile_validator<tracing_failure>(
        "trace-daemon-config-partial",
        nexigen::tracing::generated_json_schema::validate_trace_daemon_config_partial, hostile);
    check_hostile_validator<tracing_failure>(
        "iceoryx2-trace-sink-config-partial",
        nexigen::tracing::generated_json_schema::validate_iceoryx2_trace_sink_config_partial,
        hostile);
    check_hostile_validator<tracing_failure>(
        "tracing-config-partial",
        nexigen::tracing::generated_json_schema::validate_tracing_config_partial, hostile);
    for (const nlohmann::json& document : hostile) {
        nlohmann::json normalized = document;
        nexigen::exec::generated_json_schema::normalize_suite_manifest_full(normalized);
    }

    // A schema-driven additional property path longer than the fixed buffer
    // truncates at path[255] and still terminates cleanly.
    nlohmann::json long_path = load_schema_example_json("suite-manifest/valid/minimal.json");
    CHECK(!long_path.is_discarded());
    long_path["apps"][0]["startup_configs"][0]["env"][std::string(400U, 'k')] = 7;
    exec_failure failure{};
    CHECK(!nexigen::exec::generated_json_schema::validate_suite_manifest(long_path, failure));
    const auto* path_end = std::find(failure.path, failure.path + sizeof(failure.path), '\0');
    const auto* keyword_end =
        std::find(failure.keyword, failure.keyword + sizeof(failure.keyword), '\0');
    CHECK(path_end != failure.path + sizeof(failure.path));
    CHECK(keyword_end != failure.keyword + sizeof(failure.keyword));
    CHECK(static_cast<std::size_t>(path_end - failure.path) == sizeof(failure.path) - 1U);
    if (keyword_end != failure.keyword + sizeof(failure.keyword)) {
        CHECK(std::string_view(failure.keyword,
                               static_cast<std::size_t>(keyword_end - failure.keyword)) == "type");
    }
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

void check_production_parity(const std::string& fixture_name, const std::string& schema_id,
                             const contracts::ValidationResult& result,
                             const nlohmann::json& document) {
    const ProductionValidation production = validate_production(schema_id, document);
    if (!production.available) {
        return;
    }
    ++g_checks;
    if (production.ok != result.ok ||
        (!result.ok && (production.path != result.path || production.keyword != result.keyword))) {
        ++g_failures;
        std::fprintf(stderr,
                     "FAIL production parity fixture=%s schema=%s ok=%d/%d "
                     "path=%s/%s keyword=%s/%s\n",
                     fixture_name.c_str(), schema_id.c_str(), production.ok ? 1 : 0,
                     result.ok ? 1 : 0, production.path.c_str(), result.path.c_str(),
                     production.keyword.c_str(), result.keyword.c_str());
    }
    if (schema_id != "recorder-config") {
        return;
    }
    const auto mirror =
        run_typed_production<nexigen::recorder::generated_json_schema::ValidationFailure>(
            nexigen::recorder::generated_json_schema::validate_recorder_config, document);
    ++g_checks;
    if (mirror.ok != production.ok ||
        (!mirror.ok && (mirror.path != production.path || mirror.keyword != production.keyword))) {
        ++g_failures;
        std::fprintf(stderr, "FAIL recorder mirror parity fixture=%s\n", fixture_name.c_str());
    }
}

void report_parity_failure(const std::string& fixture_name, const std::string& schema_id,
                           const std::string& mode, bool expect_ok, bool actual_ok,
                           const std::string& actual_path, const std::string& actual_keyword,
                           const std::string& expect_path, const std::string& expect_keyword) {
    ++g_checks;
    if (actual_ok != expect_ok) {
        ++g_failures;
        std::fprintf(stderr,
                     "FAIL parity fixture=%s schema=%s mode=%s expected_ok=%d actual_ok=%d\n",
                     fixture_name.c_str(), schema_id.c_str(), mode.c_str(), expect_ok ? 1 : 0,
                     actual_ok ? 1 : 0);
        return;
    }
    if (expect_ok) {
        return;
    }
    CHECK(actual_path == expect_path);
    CHECK(actual_keyword == expect_keyword);
    if (actual_path != expect_path || actual_keyword != expect_keyword) {
        std::fprintf(stderr, "  parity %s: got path=%s keyword=%s expected path=%s keyword=%s\n",
                     fixture_name.c_str(), actual_path.c_str(), actual_keyword.c_str(),
                     expect_path.c_str(), expect_keyword.c_str());
    }
}

bool check_profile_parity_row(const std::vector<std::string>& cells, const std::string& mode,
                              const nlohmann::json& document, const std::string& fixture_name) {
    const ProductionValidation production = validate_production_profile(cells[1], mode, document);
    ++g_checks;
    if (!production.available) {
        ++g_failures;
        std::fprintf(stderr, "FAIL parity mode=%s fixture=%s schema=%s unavailable\n", mode.c_str(),
                     fixture_name.c_str(), cells[1].c_str());
        return true;
    }
    report_parity_failure(fixture_name, cells[1], mode, cells[2] == "true", production.ok,
                          production.path, production.keyword, cells[3], cells[4]);
    return true;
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
        CHECK(cells.size() == 5U || cells.size() == 6U);
        if (cells.size() != 5U && cells.size() != 6U) {
            continue;
        }
        ++fixtures;
        const std::string fixture_name = cells[0];
        const std::string schema_id = cells[1];
        const std::string mode = cells.size() == 6U ? cells[5] : "full";
        nlohmann::json document =
            nexigen::test_support::load_json_file(directory / "files" / fixture_name);
        CHECK(!document.is_discarded());
        if (mode == "partial" || mode == "manifest") {
            static_cast<void>(check_profile_parity_row(cells, mode, document, fixture_name));
            continue;
        }
        if (mode == "normalize_full") {
            if (schema_id != "suite-manifest") {
                ++g_checks;
                ++g_failures;
                std::fprintf(stderr, "FAIL parity fixture=%s unknown normalize schema=%s\n",
                             fixture_name.c_str(), schema_id.c_str());
                continue;
            }
            nexigen::exec::generated_json_schema::normalize_suite_manifest_full(document);
        }
        const contracts::ValidationResult result = contracts::validate_json(schema_id, document);
        check_production_parity(fixture_name, schema_id, result, document);
        report_parity_failure(fixture_name, schema_id, mode, cells[2] == "true", result.ok,
                              result.path, result.keyword, cells[3], cells[4]);
    }
    CHECK(fixtures >= 80U);
}

// @scenario quality/config-api-immutability#Schemas, contracts and surface budgets stay unchanged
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
    CHECK(schemas == 28U);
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
    // clang-format off
    // @scenario quality/json-schema-conformance#Lenient parsers keep unknown fields
    // @scenario quality/json-schema-production-validation#Exec suite manifest and bridge config keep leniency semantics
    // clang-format on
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
        const auto path = write_document("suite-invalid-" + name, document);
        exec::SuiteManifest loaded{};
        CHECK(!exec::load_suite_manifest(path.string(), loaded).has_value());
    }
}

// @scenario logging/config-api#Settings schema and public contracts stay unchanged
// @scenario logging/validated-config#No runtime or external contract drift

void test_logging_config_contract() {
    nexigen::logging::Settings settings{};
    settings = settings.with_loaded(true);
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
    settings = settings.with_loaded(true);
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

// @scenario metrics/config-api#Three metrics schemas are registered
// @scenario metrics/config-api#Generated validators and profiles cover metrics schemas
// @scenario metrics/config-api#Field coverage includes emitter/parser/partial paths
// @scenario metrics/config-api#Existing metrics JSON contract is unchanged
void test_metrics_config_contracts() {
    nexigen::metrics::MetricProviderDraft provider{};
    provider.collect_interval = std::chrono::nanoseconds{1000000};
    provider.background_cpus = nexigen::runtime::CpuSet::from_core_mask(0x3ULL);
    provider.capacity.max_meters = 16;
    provider.capacity.max_counters = 64;
    provider.capacity.max_gauges = 64;
    provider.capacity.max_states = 16;
    provider.capacity.max_statistics = 32;
    provider.capacity.max_explicit_histograms = 16;
    provider.capacity.max_exponential_histograms = 8;
    provider.capacity.max_observable_counters = 64;
    provider.publish_unchanged = true;
    nlohmann::json provider_doc;
    nexigen::metrics::to_json(provider_doc, provider);
    check_document("metric-provider-config", "MetricProviderDraft::to_json", provider_doc);

    nexigen::metrics::MetricDaemonDraft daemon{};
    daemon.service_name = "Nexigen/run-1/Metrics";
    daemon.storage_directory = "/var/log/nexigen/metrics";
    daemon.max_storage_mb = 50;
    daemon.batch_flush_interval_ms = 500;
    daemon.max_metrics = 256;
    CHECK(daemon.bg_cpu_affinity.set_name("drain").has_value());
    daemon.bg_cpu_affinity.set_cpus(nexigen::runtime::CpuSet::from_core_mask(0x1ULL));
    nlohmann::json daemon_doc;
    nexigen::metrics::to_json(daemon_doc, daemon);
    check_document("metric-daemon-config", "MetricDaemonDraft::to_json", daemon_doc);

    nexigen::metrics::MetricSinkDraft sink{};
    sink.app_id = nexigen::core::AppId::from_literal("LIDR");
    sink.service_name = "Nexigen/Test/Metrics";
    sink.subscriber_max_buffer_size = 256;
    nlohmann::json sink_doc;
    nexigen::metrics::to_json(sink_doc, sink);
    check_document("iceoryx2-metric-sink-config", "MetricSinkDraft::to_json", sink_doc);

    auto provider_loader = [](const nlohmann::json& document, const std::string&) {
        nexigen::metrics::MetricProviderDraft parsed{};
        parsed.capacity.max_meters = 987654321U;
        nexigen::metrics::from_json(document, parsed);
        return parsed.capacity.max_meters != 987654321U;
    };
    auto daemon_loader = [](const nlohmann::json& document, const std::string&) {
        nexigen::metrics::MetricDaemonDraft parsed{};
        parsed.service_name = "__sentinel__";
        nexigen::metrics::from_json(document, parsed);
        return parsed.service_name != "__sentinel__";
    };
    auto sink_loader = [](const nlohmann::json& document, const std::string&) {
        nexigen::metrics::MetricSinkDraft parsed{};
        parsed.app_id = nexigen::core::AppId::from_literal("ZZZZ");
        nexigen::metrics::from_json(document, parsed);
        return parsed.app_id.text() != "ZZZZ";
    };
    check_examples_with_loader("metric-provider-config", "metrics::from_json", provider_loader,
                               true);
    check_examples_with_loader("metric-daemon-config", "metrics::from_json", daemon_loader, true);
    check_examples_with_loader("iceoryx2-metric-sink-config", "metrics::from_json", sink_loader,
                               true);

    // Partial documents validate and preserve defaults.
    const nlohmann::json provider_partial{{"max_counters", 9U}};
    const ProductionValidation provider_partial_p =
        validate_production_partial("metric-provider-config", provider_partial);
    CHECK(provider_partial_p.available && provider_partial_p.ok);
    nexigen::metrics::MetricProviderDraft provider_parsed{};
    provider_parsed.capacity.max_meters = 7;
    nexigen::metrics::from_json(provider_partial, provider_parsed);
    CHECK(provider_parsed.capacity.max_meters == 7U && provider_parsed.capacity.max_counters == 9U);
    const ProductionValidation daemon_partial_p = validate_production_partial(
        "metric-daemon-config", nlohmann::json{{"service_name", "Nexigen/Metrics"}});
    CHECK(daemon_partial_p.available && daemon_partial_p.ok);
    const ProductionValidation sink_partial_p = validate_production_partial(
        "iceoryx2-metric-sink-config", nlohmann::json{{"app_id", "LIDR"}});
    CHECK(sink_partial_p.available && sink_partial_p.ok);

    const ProductionValidation provider_p =
        validate_production("metric-provider-config", provider_doc);
    CHECK(provider_p.available && provider_p.ok);
    const ProductionValidation daemon_p = validate_production("metric-daemon-config", daemon_doc);
    CHECK(daemon_p.available && daemon_p.ok);
    const ProductionValidation sink_p =
        validate_production("iceoryx2-metric-sink-config", sink_doc);
    CHECK(sink_p.available && sink_p.ok);

    // Malformed structural fields fail schema, production validator and parser atomically.
    for (const auto& [schema_id, document] : std::vector<std::pair<std::string, nlohmann::json>>{
             {"metric-provider-config", nlohmann::json{{"max_counters", "many"}}},
             {"metric-daemon-config", nlohmann::json{{"max_metrics", "many"}}},
             {"iceoryx2-metric-sink-config", nlohmann::json{{"subscriber_max_buffer_size", -1}}},
         }) {
        schema_rejects(schema_id, "malformed structural field", document);
        const ProductionValidation rejected = validate_production(schema_id, document);
        CHECK(rejected.available && !rejected.ok);
    }
}

void test_tracing_config_contract() {
    nexigen::tracing::Settings settings{};
    settings = settings.with_loaded(true);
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

#include "chrono_config_conformance_test.hpp"
#include "com_config_conformance_test.hpp"
#include "tracing_config_conformance_test.hpp"

void test_config_emitters_and_new_schemas() {
    // clang-format off
    // @scenario quality/json-schema-production-validation#Existing parser behavior is preserved
    // @scenario quality/json-schema-production-validation#Instance config loaders validate generated schemas
    // @scenario quality/json-schema-production-validation#Recorder config validation is integrated
    // @scenario quality/json-schema-conformance#Config emitters match schemas
    // @scenario quality/json-schema-conformance#Generated instance config documents match new schemas
    // clang-format on
    nexigen::chrono::Settings chrono_settings{};
    chrono_settings = chrono_settings.with_loaded(true);
    chrono_settings = chrono_settings.with_options(
        chrono_settings.options().with_collect_interval(std::chrono::nanoseconds{250000}));
    chrono_settings = chrono_settings.with_segment_name("/nexigen-timebase");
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
    supervision = supervision.with_loaded(true);
    supervision = supervision.with_checkpoint_service("Nexigen/run-1/PHM/CP");
    supervision =
        supervision.with_claim(supervision.claim().with_channel("Nexigen/run-1/PHM/Claim"));
    supervision =
        supervision.with_claim(supervision.claim().with_event("Nexigen/run-1/PHM/ClaimEvent"));
    supervision =
        supervision.with_claim(supervision.claim().with_interval(std::chrono::milliseconds{500}));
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
    app_settings = app_settings.with_background_cpus(runtime::CpuSet::from_core_mask(0x5ULL));
    nlohmann::json app_doc;
    app::to_json(app_doc, app_settings);
    check_document("application-config", "app::Settings::to_json", app_doc);
    nlohmann::json cpus;
    runtime::to_json(cpus, app_settings.background_cpus());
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

// @scenario logging/validated-config#Four logger-config schemas are registered
// @scenario logging/validated-config#JSON keys and validation behavior match parsers
// @scenario logging/validated-config#Generated descriptors/profiles cover logger configs
// @scenario logging/validated-config#Field coverage covers logger-config properties
void test_logger_config_contracts() {
    // Emit canonical raw DTO documents and validate through the descriptor engine.
    nexigen::logging::FileLogDraft file{};
    file.app_name = "contract-app";
    file.base_dir = "/tmp/nexigen-contract";
    file.file_name = "contract.jsonl";
    file.policy.initial_level = core::LogLevel::Debug;
    file.policy.spam_protection.enable_repeat_suppression = true;
    file.throttle.enabled = true;
    file.throttle.max_records_per_window = 5ULL;
    file.throttle.window_ns = 1000ULL;
    file.file.rotation.kind = nexigen::logging::RotationSchedule::Custom;
    file.file.rotation.custom_ns = 2000ULL;
    file.file.max_files = 3U;
    file.file.max_total_bytes = 4096ULL;
    CHECK(file.worker_thread.set_name("file-contract").has_value());
    CHECK(file.worker_thread.set_scheduler(runtime::SchedulingPolicy::FIFO, 2).has_value());
    nlohmann::json file_doc;
    nexigen::logging::to_json(file_doc, file);
    check_document("file-logger-config", "FileLogDraft::to_json", file_doc);

    nexigen::logging::ConsoleLogDraft console{};
    console.policy.initial_level = core::LogLevel::Warning;
    console.policy.worker_poll_interval_us = 250U;
    CHECK(console.worker_thread.set_name("console-cfg").has_value());
    CHECK(console.worker_thread.set_scheduler(runtime::SchedulingPolicy::RR, 3).has_value());
    nlohmann::json console_doc;
    nexigen::logging::to_json(console_doc, console);
    check_document("console-logger-config", "ConsoleLogDraft::to_json", console_doc);

    nexigen::logging::Iceoryx2LogDraft ice{};
    ice.service_name = "Nexigen/Test/LogContract";
    ice.app_id = *core::AppId::create("CONT");
    ice.policy.worker_poll_interval_us = 300U;
    ice.throttle.enabled = true;
    ice.throttle.max_records_per_window = 2ULL;
    ice.throttle.window_ns = 1000ULL;
    CHECK(ice.worker_thread.set_name("ice-contract").has_value());
    nlohmann::json ice_doc;
    nexigen::logging::to_json(ice_doc, ice);
    check_document("iceoryx2-logger-config", "Iceoryx2LogDraft::to_json", ice_doc);

    nexigen::logging::LogDaemonDraft daemon{};
    daemon.service_name = "Nexigen/Test/LogDaemonContract";
    daemon.log_directory = "/tmp/nexigen-logd-contract";
    daemon.min_log_level_storage = core::LogLevel::Error;
    CHECK(daemon.main_thread.set_name("main-contract").has_value());
    nlohmann::json daemon_doc;
    nexigen::logging::to_json(daemon_doc, daemon);
    check_document("log-daemon-config", "LogDaemonDraft::to_json", daemon_doc);

    auto file_loader = [](const nlohmann::json& document, const std::string&) {
        nexigen::logging::FileLogDraft parsed{};
        parsed.base_dir = "__sentinel__";
        nexigen::logging::from_json(document, parsed);
        return parsed.base_dir != "__sentinel__";
    };
    auto console_loader = [](const nlohmann::json& document, const std::string&) {
        nexigen::logging::ConsoleLogDraft parsed{};
        static_cast<void>(parsed.worker_thread.set_name("__probe__"));
        nexigen::logging::from_json(document, parsed);
        return parsed.worker_thread.name() != "__probe__";
    };
    auto ice_loader = [](const nlohmann::json& document, const std::string&) {
        nexigen::logging::Iceoryx2LogDraft parsed{};
        parsed.service_name = "__sentinel__";
        nexigen::logging::from_json(document, parsed);
        return parsed.service_name != "__sentinel__";
    };
    auto daemon_loader = [](const nlohmann::json& document, const std::string&) {
        nexigen::logging::LogDaemonDraft parsed{};
        parsed.service_name = "__sentinel__";
        nexigen::logging::from_json(document, parsed);
        return parsed.service_name != "__sentinel__";
    };
    check_examples_with_loader("file-logger-config", "logging::from_json", file_loader, true);
    check_examples_with_loader("console-logger-config", "logging::from_json", console_loader, true);
    check_examples_with_loader("iceoryx2-logger-config", "logging::from_json", ice_loader, true);
    check_examples_with_loader("log-daemon-config", "logging::from_json", daemon_loader, true);

    // Legacy placement keys map into the canonical specs.
    nexigen::logging::FileLogDraft legacy_file{};
    nexigen::logging::from_json(nlohmann::json{{"base_dir", "/tmp/legacy"},
                                               {"background_cpus", nlohmann::json::array({2U})}},
                                legacy_file);
    CHECK(legacy_file.worker_thread.cpus().contains(2U));
    nexigen::logging::ConsoleLogDraft legacy_console{};
    nexigen::logging::from_json(nlohmann::json{{"worker_thread", {{"name", "console-legacy"}}},
                                               {"background_cpus", nlohmann::json::array({3U})}},
                                legacy_console);
    CHECK(legacy_console.worker_thread.cpus().contains(3U));
    nexigen::logging::Iceoryx2LogDraft legacy_ice{};
    nexigen::logging::from_json(nlohmann::json{{"service_name", "Nexigen/Log"},
                                               {"background_cpus", nlohmann::json::array({4U})}},
                                legacy_ice);
    CHECK(legacy_ice.worker_thread.cpus().contains(4U));
    nexigen::logging::LogDaemonDraft legacy_daemon{};
    nexigen::logging::from_json(nlohmann::json{{"service_name", "Nexigen/Log"},
                                               {"bg_cpu_affinity", nlohmann::json::array({5U})}},
                                legacy_daemon);
    CHECK(legacy_daemon.main_thread.cpus().contains(5U));

    // Production validators match the descriptor engine and partial profiles
    // accept partial documents.
    const nlohmann::json file_partial{{"initial_level", "warning"}};
    const ProductionValidation file_p = validate_production("file-logger-config", file_doc);
    CHECK(file_p.available && file_p.ok);
    const ProductionValidation file_partial_p =
        validate_production_partial("file-logger-config", file_partial);
    CHECK(file_partial_p.available && file_partial_p.ok);
    const ProductionValidation console_p =
        validate_production("console-logger-config", console_doc);
    CHECK(console_p.available && console_p.ok);
    const ProductionValidation ice_p = validate_production("iceoryx2-logger-config", ice_doc);
    CHECK(ice_p.available && ice_p.ok);
    const ProductionValidation daemon_p = validate_production("log-daemon-config", daemon_doc);
    CHECK(daemon_p.available && daemon_p.ok);

    // Malformed structural fields fail both the schema and the parser atomically.
    for (const auto& [schema_id, document] : std::vector<std::pair<std::string, nlohmann::json>>{
             {"file-logger-config", nlohmann::json{{"base_dir", 7}}},
             {"console-logger-config", nlohmann::json{{"worker_poll_interval_us", "x"}}},
             {"iceoryx2-logger-config", nlohmann::json{{"app_id", "bad code!"}}},
             {"log-daemon-config", nlohmann::json{{"min_log_level_storage", "chatty"}}},
         }) {
        schema_rejects(schema_id, "malformed structural field", document);
        const ProductionValidation rejected = validate_production(schema_id, document);
        CHECK(rejected.available && !rejected.ok);
    }
}

void test_field_coverage_probes() {
    const auto coverage =
        nexigen::test_support::field_coverage::verify_field_coverage("json-schema-conformance");
    g_checks += coverage.checks;
    g_failures += coverage.failures;
}

void test_profile_enforcement_and_diagnostics() {
    // clang-format off
    // @scenario quality/json-schema-enforcement#Strict parsers enforce full validation
    // @scenario quality/json-schema-enforcement#Best-effort settings loaders no longer discard validation
    // @scenario quality/json-schema-enforcement#Partial override documents remain accepted
    // @scenario quality/json-schema-enforcement#Invalid values are diagnosed or rejected
    // @scenario quality/json-schema-enforcement#Structured failure fields reach diagnostics and errors
    // @scenario quality/json-schema-enforcement#Existing config and parser suites stay green
    // @scenario quality/json-schema-enforcement#Validation diagnostics are non-duplicative and bounded
    // @scenario quality/json-schema-enforcement#No public or runtime surface change
    // @scenario quality/json-schema-enforcement#Suite manifest dependency normalization is generated
    // @scenario quality/json-schema-enforcement#Recorder manifest context uses declared profile
    // @scenario quality/json-schema-enforcement#Normalizer and profile behavior is parity-tested
    // @scenario quality/json-schema-enforcement#Partial profile relaxes required checks recursively
    // @scenario quality/json-schema-enforcement#Partial profile still enforces value constraints
    // clang-format on
    // Partial override documents remain accepted by best-effort loaders.
    const auto logging_partial_path = write_document(
        "profile-logging-partial.json", nlohmann::json{{"initial_log_level", "debug"}});
    nexigen::logging::Settings logging_partial{};
    CHECK(nexigen::logging::load_logging_settings(core::SettingsPath{logging_partial_path.string()},
                                                  logging_partial, false)
              .has_value());
    CHECK(logging_partial.loaded());
    CHECK(logging_partial.diagnostics().empty());

    // A schema-only failure path is recorded with bounded path/keyword/source
    // diagnostics instead of discarding the generated partial result.
    const auto logging_schema_path =
        write_document("profile-logging-schema.json", nlohmann::json{{"loaded", "not-a-bool"}});
    nexigen::logging::Settings logging_schema{};
    CHECK(!nexigen::logging::load_logging_settings(core::SettingsPath{logging_schema_path.string()},
                                                   logging_schema, false)
               .has_value());
    CHECK(logging_schema.diagnostics().size() == 1U);
    CHECK(logging_schema.diagnostics()[0].source == core::SettingsSource::Local);
    CHECK(logging_schema.diagnostics()[0].field == "loaded");
    CHECK(logging_schema.diagnostics()[0].message == "schema: type");

    // Legacy per-field diagnostics at the same path are not duplicated by a
    // second schema diagnostic.
    const auto logging_dedup_path = write_document(
        "profile-logging-dedup.json", nlohmann::json{{"spsc_ring_buffer_capacity", "not-an-int"}});
    nexigen::logging::Settings logging_dedup{};
    CHECK(!nexigen::logging::load_logging_settings(core::SettingsPath{logging_dedup_path.string()},
                                                   logging_dedup, false)
               .has_value());
    CHECK(logging_dedup.diagnostics().size() == 1U);
    CHECK(logging_dedup.diagnostics()[0].field == "spsc_ring_buffer_capacity");
    CHECK(logging_dedup.diagnostics()[0].message.find("schema:") == std::string::npos);

    // Partial profiles relax required recursively, while full profiles reject
    // missing required fields; value constraints remain enforced.
    nexigen::exec::generated_json_schema::ValidationFailure suite_failure{};
    CHECK(nexigen::exec::generated_json_schema::validate_suite_manifest_partial(
        nlohmann::json::object(), suite_failure));
    CHECK(!nexigen::exec::generated_json_schema::validate_suite_manifest(nlohmann::json::object(),
                                                                         suite_failure));
    CHECK(std::string_view(suite_failure.path) == "$");
    CHECK(std::string_view(suite_failure.keyword) == "required");

    nexigen::metrics::generated_json_schema::ValidationFailure metrics_failure{};
    CHECK(!nexigen::metrics::generated_json_schema::validate_metrics_config_partial(
        nlohmann::json{{"max_meters", "bad"}}, metrics_failure));
    CHECK(std::string_view(metrics_failure.path) == "max_meters");
    CHECK(std::string_view(metrics_failure.keyword) == "type");

    nexigen::tracing::generated_json_schema::ValidationFailure tracing_failure{};
    CHECK(!nexigen::tracing::generated_json_schema::validate_tracing_config_partial(
        nlohmann::json{{"max_tracers", 0}}, tracing_failure));
    CHECK(std::string_view(tracing_failure.path) == "max_tracers");
    CHECK(std::string_view(tracing_failure.keyword) == "minimum");

    // Suite manifest parser calls the generated normalizer before validation.
    nlohmann::json manifest_with_upper_state =
        load_schema_example_json("suite-manifest/valid/minimal.json");
    manifest_with_upper_state["apps"][0]["startup_configs"][0]["dependencies"] =
        nlohmann::json::array({nlohmann::json{{"process", "chronod"}, {"state", "RUNNING"}}});
    nlohmann::json normalized = manifest_with_upper_state;
    nexigen::exec::generated_json_schema::normalize_suite_manifest_full(normalized);
    CHECK(normalized["apps"][0]["startup_configs"][0]["dependencies"][0]["state"] == "running");
    nexigen::exec::SuiteManifest parsed_manifest{};
    nexigen::exec::from_json(manifest_with_upper_state, parsed_manifest);
    CHECK(parsed_manifest.apps.size() == 1U);
    CHECK(parsed_manifest.apps[0].startup_configs.size() == 1U);
    CHECK(parsed_manifest.apps[0].startup_configs[0].dependencies.size() == 1U);
    CHECK(parsed_manifest.apps[0].startup_configs[0].dependencies[0].state ==
          nexigen::exec::ProcessState::Running);

    // Recorder manifest context accepts an empty session_root while the
    // daemon full profile still enforces minLength.
    nexigen::exec::RecorderConfig recorder_manifest{};
    nexigen::exec::from_json(nlohmann::json{{"process", "recd"}, {"session_root", ""}},
                             recorder_manifest);
    CHECK(recorder_manifest.process == "recd");
    CHECK(recorder_manifest.session_root.empty());
    const auto recd_path =
        write_document("profile-recd-empty-session.json", nlohmann::json{{"session_root", ""}});
    nexigen::recorder::RecorderDaemonConfig recd_config{};
    CHECK(!nexigen::recorder::load_recorder_daemon_config(recd_path.string(), recd_config)
               .has_value());

    // Strict parsers keep full validation failure behavior.
    const auto app_bad_path =
        write_document("profile-app-bad.json", nlohmann::json{{"background_cpus", "bad"}});
    app::Settings application{};
    CHECK(!app::load_application_settings(core::SettingsPath{app_bad_path.string()}, application)
               .has_value());
    const auto manifest_bad_path =
        write_document("profile-suite-missing.json", nlohmann::json::object());
    nexigen::exec::SuiteManifest strict_manifest{};
    CHECK(!nexigen::exec::load_suite_manifest(manifest_bad_path.string(), strict_manifest)
               .has_value());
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
    test_hostile_production_validators();
    test_descriptor_schema_parity();
    test_metrics_bridge_config_contract();
    test_suite_manifest_contract();
    test_logging_config_contract();
    test_metrics_config_contract();
    test_metrics_config_contracts();
    test_chrono_config_contracts();
    test_com_config_contracts();
    test_tracing_config_contract();
    test_tracing_config_contracts();
    test_config_emitters_and_new_schemas();
    test_logger_config_contracts();
    test_field_coverage_probes();
    test_profile_enforcement_and_diagnostics();
    test_conformance_failure_diagnostics();
    std::error_code error;
    std::filesystem::remove_all(scratch_dir(), error);
    std::printf("json_schema_conformance: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
