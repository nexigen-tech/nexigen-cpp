// Shared JSON schema field-coverage probe verification (ADR 0110).
#pragma once

#include <algorithm>
#include "tracing_config_drafts.hpp"
#include "metrics_config_drafts.hpp"
#include "logging_config_drafts.hpp"
#include "com_config_drafts.hpp"
#include "chrono_config_drafts.hpp"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include <unistd.h>

#include <nlohmann/json.hpp>

#include "json_conformance.hpp"

#include <nexigen/app/app_settings.hpp>
#include <nexigen/app/supervision_settings.hpp>
#include <nexigen/chrono/settings.hpp>
#include <nexigen/chrono/time_base_daemon_config.hpp>
#include <nexigen/com/telemetry_spool_config.hpp>
#include <nexigen/core/settings_paths.hpp>
#include <nexigen/exec/suite/metrics_bridge_config.hpp>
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
#ifdef NEXIGEN_TEST_HAS_OBSERVE
#include <nexigen/observe/observe_config.hpp>
#endif
#include <nexigen/recorder/recorder_daemon_config.hpp>
#include <nexigen/tracing/iceoryx2_trace_sink_config.hpp>
#include <nexigen/tracing/trace_daemon_config.hpp>
#include <nexigen/tracing/tracer_provider_config.hpp>
#include <nexigen/tracing/tracing_settings.hpp>

#ifdef NEXIGEN_TEST_HAS_PROBE
#include <nexigen/tools/probe/probe_config_parse.hpp>
#endif

// Private generated profile validators exercised through test-only relative
// includes (never linked or included by production code).
#include "../../src/app/generated/json_schema_validation.hpp"
#include "../../src/chrono/generated/json_schema_validation.hpp"
#include "../../src/com/generated/json_schema_validation.hpp"
#include "../../src/exec/generated/json_schema_validation.hpp"
#include "../../src/logging/generated/json_schema_validation.hpp"
#include "../../src/metrics/generated/json_schema_validation.hpp"
#include "../../src/tracing/generated/json_schema_validation.hpp"
#include "../../tools/nexigen-observe/src/generated/json_schema_validation.hpp"
#include "../../tools/nexigen-probe/src/generated/json_schema_validation.hpp"

namespace nexigen::test_support::field_coverage {

struct ProbeRow {
    std::string probe;
    std::string schema;
    std::string direction;
    std::string test_target;
    std::string fixture;
};

struct ManifestRow {
    std::string schema;
    std::string path;
    std::string direction;
    std::string probe;
};

inline std::filesystem::path repository_root() {
    return std::filesystem::path(NEXIGEN_SCHEMA_EXAMPLE_DIR).parent_path().parent_path();
}

inline std::vector<std::vector<std::string>> read_tsv(const std::filesystem::path& path) {
    std::vector<std::vector<std::string>> rows;
    std::ifstream input(path);
    std::string line;
    while (std::getline(input, line)) {
        if (line.empty() || line.front() == '#') {
            continue;
        }
        std::vector<std::string> cells;
        std::istringstream stream(line);
        std::string cell;
        while (std::getline(stream, cell, '\t')) {
            cells.push_back(cell);
        }
        rows.push_back(std::move(cells));
    }
    return rows;
}

inline std::filesystem::path scratch_dir() {
    static const std::filesystem::path directory =
        std::filesystem::path("/tmp/opencode") /
        ("field-coverage-" + std::to_string(static_cast<long>(::getpid())));
    static const bool ready = [] {
        std::error_code error;
        std::filesystem::create_directories(directory, error);
        return true;
    }();
    (void)ready;
    return directory;
}

inline bool write_document(const std::string& name, const nlohmann::json& document) {
    const std::filesystem::path path = scratch_dir() / name;
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        return false;
    }
    out << document.dump();
    return out.good();
}

inline bool probe_observe_config(const nlohmann::json& document) {
#ifdef NEXIGEN_TEST_HAS_OBSERVE
    nexigen::observe::ObserveConfig parsed{};
    return nexigen::observe::from_json_strict(document, parsed);
#else
    static_cast<void>(document);
    return true;
#endif
}

inline bool probe_probe_config(const nlohmann::json& document) {
#ifdef NEXIGEN_TEST_HAS_PROBE
    return nexigen::tools::probe::parse_probe_config_text(document.dump()).has_value();
#else
    static_cast<void>(document);
    return true;
#endif
}

inline bool probe_metrics_bridge_config(const nlohmann::json& document) {
    nexigen::exec::MetricsBridgeConfig parsed{};
    nexigen::exec::from_json(document, parsed);
    return parsed.process == document.value("process", std::string{});
}

inline bool probe_suite_manifest(const nlohmann::json& document) {
    nexigen::exec::SuiteManifest parsed{};
    nexigen::exec::from_json(document, parsed);
    return parsed.suite_id == document.value("suite_id", std::string{});
}

template <class Settings, class Loader>
inline bool load_probe_settings(const std::string& name, const nlohmann::json& document,
                                Loader loader) {
    if (!write_document(name, document)) {
        return false;
    }
    Settings parsed{};
    return loader(nexigen::core::SettingsPath{(scratch_dir() / name).string()}, parsed).has_value();
}

inline bool probe_logging_config(const nlohmann::json& document) {
    return load_probe_settings<nexigen::logging::Settings>(
        "probe-logging.json", document,
        [](const nexigen::core::SettingsPath& path, nexigen::logging::Settings& parsed) {
            return nexigen::logging::load_logging_settings(path, parsed, false);
        });
}

inline bool probe_file_logger_config(const nlohmann::json& document) {
    nexigen::logging::FileLogDraft parsed{};
    parsed.base_dir = "__probe_sentinel__";
    nexigen::logging::from_json(document, parsed);
    return parsed.base_dir != "__probe_sentinel__";
}

inline bool probe_console_logger_config(const nlohmann::json& document) {
    nexigen::logging::ConsoleLogDraft parsed{};
    static_cast<void>(parsed.worker_thread.set_name("__probe__"));
    nexigen::logging::from_json(document, parsed);
    return parsed.worker_thread.name() != "__probe__";
}

inline bool probe_iceoryx2_logger_config(const nlohmann::json& document) {
    nexigen::logging::Iceoryx2LogDraft parsed{};
    parsed.service_name = "__probe_sentinel__";
    nexigen::logging::from_json(document, parsed);
    return parsed.service_name != "__probe_sentinel__";
}

inline bool probe_log_daemon_config(const nlohmann::json& document) {
    nexigen::logging::LogDaemonDraft parsed{};
    parsed.service_name = "__probe_sentinel__";
    nexigen::logging::from_json(document, parsed);
    return parsed.service_name != "__probe_sentinel__";
}

inline bool probe_metrics_config(const nlohmann::json& document) {
    return load_probe_settings<nexigen::metrics::Settings>(
        "probe-metrics.json", document,
        [](const nexigen::core::SettingsPath& path, nexigen::metrics::Settings& parsed) {
            return nexigen::metrics::load_metrics_settings(path, parsed, false);
        });
}

inline bool probe_metric_provider_config(const nlohmann::json& document) {
    nexigen::metrics::MetricProviderDraft parsed{};
    parsed.capacity.max_meters = 987654321U;
    nexigen::metrics::from_json(document, parsed);
    return parsed.capacity.max_meters != 987654321U;
}

inline bool probe_metric_daemon_config(const nlohmann::json& document) {
    nexigen::metrics::MetricDaemonDraft parsed{};
    parsed.service_name = "__probe_sentinel__";
    nexigen::metrics::from_json(document, parsed);
    return parsed.service_name != "__probe_sentinel__";
}

inline bool probe_iceoryx2_metric_sink_config(const nlohmann::json& document) {
    nexigen::metrics::MetricSinkDraft parsed{};
    parsed.app_id = nexigen::core::AppId::from_literal("ZZZZ");
    nexigen::metrics::from_json(document, parsed);
    return parsed.app_id.text() != "ZZZZ";
}

inline bool probe_tracing_config(const nlohmann::json& document) {
    return load_probe_settings<nexigen::tracing::Settings>(
        "probe-tracing.json", document,
        [](const nexigen::core::SettingsPath& path, nexigen::tracing::Settings& parsed) {
            return nexigen::tracing::load_tracing_settings(path, parsed, false);
        });
}

inline bool probe_tracer_provider_config(const nlohmann::json& document) {
    nexigen::tracing::TraceProviderDraft parsed{};
    parsed.max_tracers = 987654321U;
    nexigen::tracing::from_json(document, parsed);
    return parsed.max_tracers != 987654321U;
}

inline bool probe_trace_daemon_config(const nlohmann::json& document) {
    nexigen::tracing::TraceDaemonDraft parsed{};
    parsed.service_name = "__probe_sentinel__";
    nexigen::tracing::from_json(document, parsed);
    return parsed.service_name != "__probe_sentinel__";
}

inline bool probe_iceoryx2_trace_sink_config(const nlohmann::json& document) {
    nexigen::tracing::TraceSinkDraft parsed{};
    parsed.app_id = nexigen::core::AppId::from_literal("ZZZZ");
    nexigen::tracing::from_json(document, parsed);
    return parsed.app_id.text() != "ZZZZ";
}

inline bool probe_chrono_config(const nlohmann::json& document) {
    return load_probe_settings<nexigen::chrono::Settings>(
        "probe-chrono.json", document,
        [](const nexigen::core::SettingsPath& path, nexigen::chrono::Settings& parsed) {
            return nexigen::chrono::load_chrono_settings(path, parsed, false);
        });
}

inline bool probe_chrono_provider_config(const nlohmann::json& document) {
    nexigen::chrono::ChronoProviderDraft parsed{};
    parsed.collect_interval = std::chrono::nanoseconds{987654321};
    nexigen::chrono::from_json(document, parsed);
    return parsed.collect_interval != std::chrono::nanoseconds{987654321};
}

inline bool probe_time_base_daemon_config(const nlohmann::json& document) {
    nexigen::chrono::ChronoDaemonDraft parsed{};
    parsed.segment_name = "__probe_sentinel__";
    nexigen::chrono::from_json(document, parsed);
    return parsed.segment_name != "__probe_sentinel__";
}

inline bool probe_telemetry_spool_config(const nlohmann::json& document) {
    nexigen::com::SpoolDraft parsed{};
    parsed.path = "__probe_sentinel__";
    nexigen::com::from_json(document, parsed);
    return parsed.path != "__probe_sentinel__";
}

inline bool probe_supervision_config(const nlohmann::json& document) {
    return load_probe_settings<nexigen::app::SupervisionSettings>(
        "probe-supervision.json", document,
        [](const nexigen::core::SettingsPath& path, nexigen::app::SupervisionSettings& parsed) {
            return nexigen::app::load_supervision_settings(path, parsed);
        });
}

inline bool probe_application_config(const nlohmann::json& document) {
    return load_probe_settings<nexigen::app::Settings>(
        "probe-application.json", document,
        [](const nexigen::core::SettingsPath& path, nexigen::app::Settings& parsed) {
            return nexigen::app::load_application_settings(path, parsed);
        });
}

inline bool probe_recorder_config(const nlohmann::json& document) {
    const std::string name = "probe-recorder.json";
    if (!write_document(name, document)) {
        return false;
    }
    nexigen::recorder::RecorderDaemonConfig parsed{};
    return nexigen::recorder::load_recorder_daemon_config((scratch_dir() / name).string(), parsed)
        .has_value();
}

using ProbeParser = bool (*)(const nlohmann::json&);

inline const std::map<std::string, ProbeParser>& parser_probes() {
    static const std::map<std::string, ProbeParser> probes = {
        {"observe-config", &probe_observe_config},
        {"probe-config", &probe_probe_config},
        {"metrics-bridge-config", &probe_metrics_bridge_config},
        {"suite-manifest", &probe_suite_manifest},
        {"logging-config", &probe_logging_config},
        {"file-logger-config", &probe_file_logger_config},
        {"console-logger-config", &probe_console_logger_config},
        {"iceoryx2-logger-config", &probe_iceoryx2_logger_config},
        {"log-daemon-config", &probe_log_daemon_config},
        {"metric-provider-config", &probe_metric_provider_config},
        {"metric-daemon-config", &probe_metric_daemon_config},
        {"iceoryx2-metric-sink-config", &probe_iceoryx2_metric_sink_config},
        {"metrics-config", &probe_metrics_config},
        {"tracer-provider-config", &probe_tracer_provider_config},
        {"trace-daemon-config", &probe_trace_daemon_config},
        {"iceoryx2-trace-sink-config", &probe_iceoryx2_trace_sink_config},
        {"tracing-config", &probe_tracing_config},
        {"chrono-config", &probe_chrono_config},
        {"chrono-provider-config", &probe_chrono_provider_config},
        {"time-base-daemon-config", &probe_time_base_daemon_config},
        {"telemetry-spool-config", &probe_telemetry_spool_config},
        {"supervision-config", &probe_supervision_config},
        {"application-config", &probe_application_config},
        {"recorder-config", &probe_recorder_config},
    };
    return probes;
}

inline bool parser_probe_accepts(const std::string& schema, const nlohmann::json& document) {
    const auto it = parser_probes().find(schema);
    return it != parser_probes().end() && it->second(document);
}

inline const std::map<std::string, ProbeParser>& partial_probes() {
    static const std::map<std::string, ProbeParser> probes = {
        {"observe-config",
         [](const nlohmann::json& document) noexcept {
             nexigen::observe::generated_json_schema::ValidationFailure failure{};
             return nexigen::observe::generated_json_schema::validate_observe_config_partial(
                 document, failure);
         }},
        {"probe-config",
         [](const nlohmann::json& document) noexcept {
             nexigen::tools::probe::generated_json_schema::ValidationFailure failure{};
             return nexigen::tools::probe::generated_json_schema::validate_probe_config_partial(
                 document, failure);
         }},
        {"metrics-bridge-config",
         [](const nlohmann::json& document) noexcept {
             nexigen::exec::generated_json_schema::ValidationFailure failure{};
             return nexigen::exec::generated_json_schema::validate_metrics_bridge_config_partial(
                 document, failure);
         }},
        {"suite-manifest",
         [](const nlohmann::json& document) noexcept {
             nexigen::exec::generated_json_schema::ValidationFailure failure{};
             return nexigen::exec::generated_json_schema::validate_suite_manifest_partial(document,
                                                                                          failure);
         }},
        {"logging-config",
         [](const nlohmann::json& document) noexcept {
             nexigen::logging::generated_json_schema::ValidationFailure failure{};
             return nexigen::logging::generated_json_schema::validate_logging_config_partial(
                 document, failure);
         }},
        {"file-logger-config",
         [](const nlohmann::json& document) noexcept {
             nexigen::logging::generated_json_schema::ValidationFailure failure{};
             return nexigen::logging::generated_json_schema::validate_file_logger_config_partial(
                 document, failure);
         }},
        {"console-logger-config",
         [](const nlohmann::json& document) noexcept {
             nexigen::logging::generated_json_schema::ValidationFailure failure{};
             return nexigen::logging::generated_json_schema::validate_console_logger_config_partial(
                 document, failure);
         }},
        {"iceoryx2-logger-config",
         [](const nlohmann::json& document) noexcept {
             nexigen::logging::generated_json_schema::ValidationFailure failure{};
             return nexigen::logging::generated_json_schema::
                 validate_iceoryx2_logger_config_partial(document, failure);
         }},
        {"log-daemon-config",
         [](const nlohmann::json& document) noexcept {
             nexigen::logging::generated_json_schema::ValidationFailure failure{};
             return nexigen::logging::generated_json_schema::validate_log_daemon_config_partial(
                 document, failure);
         }},
        {"metric-provider-config",
         [](const nlohmann::json& document) noexcept {
             nexigen::metrics::generated_json_schema::ValidationFailure failure{};
             return nexigen::metrics::generated_json_schema::
                 validate_metric_provider_config_partial(document, failure);
         }},
        {"metric-daemon-config",
         [](const nlohmann::json& document) noexcept {
             nexigen::metrics::generated_json_schema::ValidationFailure failure{};
             return nexigen::metrics::generated_json_schema::validate_metric_daemon_config_partial(
                 document, failure);
         }},
        {"iceoryx2-metric-sink-config",
         [](const nlohmann::json& document) noexcept {
             nexigen::metrics::generated_json_schema::ValidationFailure failure{};
             return nexigen::metrics::generated_json_schema::
                 validate_iceoryx2_metric_sink_config_partial(document, failure);
         }},
        {"metrics-config",
         [](const nlohmann::json& document) noexcept {
             nexigen::metrics::generated_json_schema::ValidationFailure failure{};
             return nexigen::metrics::generated_json_schema::validate_metrics_config_partial(
                 document, failure);
         }},
        {"tracing-config",
         [](const nlohmann::json& document) noexcept {
             nexigen::tracing::generated_json_schema::ValidationFailure failure{};
             return nexigen::tracing::generated_json_schema::validate_tracing_config_partial(
                 document, failure);
         }},
        {"tracer-provider-config",
         [](const nlohmann::json& document) noexcept {
             nexigen::tracing::generated_json_schema::ValidationFailure failure{};
             return nexigen::tracing::generated_json_schema::
                 validate_tracer_provider_config_partial(document, failure);
         }},
        {"trace-daemon-config",
         [](const nlohmann::json& document) noexcept {
             nexigen::tracing::generated_json_schema::ValidationFailure failure{};
             return nexigen::tracing::generated_json_schema::validate_trace_daemon_config_partial(
                 document, failure);
         }},
        {"iceoryx2-trace-sink-config",
         [](const nlohmann::json& document) noexcept {
             nexigen::tracing::generated_json_schema::ValidationFailure failure{};
             return nexigen::tracing::generated_json_schema::
                 validate_iceoryx2_trace_sink_config_partial(document, failure);
         }},
        {"recorder-config",
         [](const nlohmann::json& document) noexcept {
             nexigen::exec::generated_json_schema::ValidationFailure failure{};
             return nexigen::exec::generated_json_schema::validate_recorder_config_partial(document,
                                                                                           failure);
         }},
        {"chrono-config",
         [](const nlohmann::json& document) noexcept {
             nexigen::chrono::generated_json_schema::ValidationFailure failure{};
             return nexigen::chrono::generated_json_schema::validate_chrono_config_partial(document,
                                                                                           failure);
         }},
        {"chrono-provider-config",
         [](const nlohmann::json& document) noexcept {
             nexigen::chrono::generated_json_schema::ValidationFailure failure{};
             return nexigen::chrono::generated_json_schema::validate_chrono_provider_config_partial(
                 document, failure);
         }},
        {"time-base-daemon-config",
         [](const nlohmann::json& document) noexcept {
             nexigen::chrono::generated_json_schema::ValidationFailure failure{};
             return nexigen::chrono::generated_json_schema::
                 validate_time_base_daemon_config_partial(document, failure);
         }},
        {"telemetry-spool-config",
         [](const nlohmann::json& document) noexcept {
             nexigen::com::generated_json_schema::ValidationFailure failure{};
             return nexigen::com::generated_json_schema::validate_telemetry_spool_config_partial(
                 document, failure);
         }},
        {"supervision-config",
         [](const nlohmann::json& document) noexcept {
             nexigen::app::generated_json_schema::ValidationFailure failure{};
             return nexigen::app::generated_json_schema::validate_supervision_config_partial(
                 document, failure);
         }},
        {"application-config",
         [](const nlohmann::json& document) noexcept {
             nexigen::app::generated_json_schema::ValidationFailure failure{};
             return nexigen::app::generated_json_schema::validate_application_config_partial(
                 document, failure);
         }},
    };
    return probes;
}

inline bool partial_probe_accepts(const std::string& schema, const nlohmann::json& document) {
    const auto it = partial_probes().find(schema);
    return it != partial_probes().end() && it->second(document);
}

inline bool document_has_path(const nlohmann::json& document, std::string_view path) {
    std::vector<std::string> segments;
    std::string current;
    for (const char c : path) {
        if (c == '.') {
            segments.push_back(current);
            current.clear();
        } else {
            current.push_back(c);
        }
    }
    if (!current.empty()) {
        segments.push_back(current);
    }
    const auto contains = [&](const nlohmann::json& node, std::size_t index, auto& self) -> bool {
        if (index >= segments.size()) {
            return true;
        }
        const std::string& segment = segments[index];
        const std::size_t array = segment.find("[]");
        const std::string key = array == std::string::npos ? segment : segment.substr(0, array);
        if (!node.is_object() || !node.contains(key)) {
            return false;
        }
        const nlohmann::json& value = node.at(key);
        if (array == std::string::npos) {
            return self(value, index + 1U, self);
        }
        if (!value.is_array()) {
            return false;
        }
        for (const auto& item : value) {
            if (self(item, index + 1U, self)) {
                return true;
            }
        }
        return false;
    };
    // Union branch titles are synthetic path prefixes: a document emitted for
    // one branch does not wrap its fields under the branch title.
    for (std::size_t skip = 0; skip < segments.size(); ++skip) {
        if (contains(document, skip, contains)) {
            return true;
        }
    }
    return false;
}

struct VerificationResult {
    int checks{0};
    int failures{0};
};

inline void record_failure(VerificationResult& result, const char* tag,
                           const std::string& message) {
    ++result.failures;
    std::fprintf(stderr, "FAIL field-coverage %s: %s\n", tag, message.c_str());
}

inline std::map<std::string, ProbeRow> load_probes(const std::filesystem::path& fixtures,
                                                   const std::string& tag,
                                                   VerificationResult& result) {
    std::map<std::string, ProbeRow> probes;
    const auto rows = read_tsv(fixtures / "field-coverage-probes.tsv");
    for (const auto& cells : rows) {
        ++result.checks;
        if (cells.size() != 5U) {
            record_failure(result, tag.c_str(), "malformed probe row");
            continue;
        }
        ProbeRow row{cells[0], cells[1], cells[2], cells[3], cells[4]};
        if (!probes.emplace(row.probe, std::move(row)).second) {
            record_failure(result, tag.c_str(), "duplicate probe " + cells[0]);
        }
    }
    return probes;
}

struct ManifestCoverage {
    std::map<std::string, std::vector<std::string>> paths_by_probe;
    std::set<std::string> used_probes;
};

inline void load_manifest(const std::filesystem::path& root,
                          const std::map<std::string, ProbeRow>& probes, const std::string& tag,
                          VerificationResult& result, ManifestCoverage& coverage) {
    const auto rows = read_tsv(root / "quality" / "json-schema-field-coverage.tsv");
    for (const auto& cells : rows) {
        ++result.checks;
        if (cells.size() != 4U) {
            record_failure(result, tag.c_str(), "malformed manifest row");
            continue;
        }
        const ManifestRow row{cells[0], cells[1], cells[2], cells[3]};
        const auto probe = probes.find(row.probe);
        if (probe == probes.end()) {
            record_failure(result, tag.c_str(), "manifest probe " + row.probe + " is missing");
            continue;
        }
        if (probe->second.schema != row.schema || probe->second.direction != row.direction) {
            record_failure(result, tag.c_str(),
                           "probe " + row.probe + " schema/direction mismatch");
        }
        coverage.paths_by_probe[row.probe].push_back(row.path);
        coverage.used_probes.insert(row.probe);
    }
}

inline bool load_fixture_array(const std::filesystem::path& path, nlohmann::json& fixture) {
    std::ifstream input(path);
    if (!input) {
        return false;
    }
    fixture = nlohmann::json::parse(input, nullptr, false);
    return !fixture.is_discarded() && fixture.is_array() && !fixture.empty();
}

inline void verify_fixture_documents(const ProbeRow& row, const std::string& tag,
                                     const nlohmann::json& fixture, VerificationResult& result) {
    for (const nlohmann::json& document : fixture) {
        ++result.checks;
        if (row.direction == "parser-partial") {
            if (!partial_probe_accepts(row.schema, document)) {
                record_failure(result, tag.c_str(),
                               "partial probe " + row.probe + " rejected partial document");
            }
            continue;
        }
        const contracts::ValidationResult valid = contracts::validate_json(row.schema, document);
        if (!valid.ok) {
            record_failure(result, tag.c_str(),
                           "probe " + row.probe + " fixture invalid path=" + valid.path +
                               " keyword=" + valid.keyword);
        }
        if (row.direction != "parser") {
            continue;
        }
        ++result.checks;
        if (!parser_probe_accepts(row.schema, document)) {
            record_failure(result, tag.c_str(),
                           "parser probe " + row.probe + " rejected valid document");
        }
    }
}

inline void verify_covered_paths(const std::string& probe, const std::vector<std::string>& paths,
                                 const std::string& tag, const nlohmann::json& fixture,
                                 VerificationResult& result) {
    for (const std::string& path : paths) {
        ++result.checks;
        const bool covered =
            std::any_of(fixture.begin(), fixture.end(), [&](const nlohmann::json& document) {
                return document_has_path(document, path);
            });
        if (!covered) {
            record_failure(result, tag.c_str(), "probe " + probe + " missing covered path " + path);
        }
    }
}

inline VerificationResult verify_field_coverage(const std::string& tag) {
    VerificationResult result{};
    const std::filesystem::path root = repository_root();
    const std::filesystem::path fixtures = root / "tests" / "contracts" / "fixtures";
    const auto probes = load_probes(fixtures, tag, result);
    ManifestCoverage coverage{};
    load_manifest(root, probes, tag, result, coverage);
    for (const auto& [probe, row] : probes) {
        ++result.checks;
        if (!coverage.used_probes.contains(probe)) {
            record_failure(result, tag.c_str(), "extra probe " + probe);
            continue;
        }
        nlohmann::json fixture;
        if (!load_fixture_array(fixtures / row.fixture, fixture)) {
            record_failure(result, tag.c_str(), "missing/invalid fixture " + row.fixture);
            continue;
        }
        verify_fixture_documents(row, tag, fixture, result);
        verify_covered_paths(probe, coverage.paths_by_probe[probe], tag, fixture, result);
    }
    std::error_code error;
    std::filesystem::remove_all(scratch_dir(), error);
    return result;
}

} // namespace nexigen::test_support::field_coverage
