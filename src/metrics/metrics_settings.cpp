// nexigen::metrics — cold-path implementation of the global/local settings
// loader (change refactor-settings-into-subsystem-modules; spec
// metrics/metrics-settings; suite-platform-orchestration adds nested sink
// sections; retire-legacy-sink-aliases rejects the retired `sink` object).
//
// Everything in this unit is initialization-time code: file I/O, JSON,
// std::string and diagnostics are explicitly allowed here and never reach a
// producer or collection hot path. nlohmann/json headers trigger
// -Wnull-dereference under -O3 (pre-existing upstream issue), so the pragma
// guards this cold unit only.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnull-dereference"
#include <nlohmann/json.hpp>

#include <nexigen/core/settings_io.hpp>
#include <nexigen/metrics/json_file_metric_sink.hpp>
#include <nexigen/metrics/metric_provider.hpp>
#include <nexigen/metrics/metrics_settings.hpp>
#pragma GCC diagnostic pop

#include "generated/json_schema_validation.hpp"

#include <cerrno>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace nexigen::metrics {
namespace {

namespace io = nexigen::core::settings_io;
using nexigen::core::settings_io::add_diagnostic;
using nexigen::core::settings_io::FileRead;
using nexigen::core::settings_io::parse_u64;
using nexigen::core::settings_io::read_text_file;

} // namespace

std::string Settings::Options::to_string() const {
    return "MetricProviderConfig(collect_interval_ns=" + std::to_string(collect_interval.count()) +
           ", background_cpus=" + background_cpus.to_string() +
           ", max_meters=" + std::to_string(capacity.max_meters) +
           ", max_counters=" + std::to_string(capacity.max_counters) +
           ", max_gauges=" + std::to_string(capacity.max_gauges) +
           ", max_states=" + std::to_string(capacity.max_states) +
           ", max_statistics=" + std::to_string(capacity.max_statistics) +
           ", max_explicit_histograms=" + std::to_string(capacity.max_explicit_histograms) +
           ", max_exponential_histograms=" + std::to_string(capacity.max_exponential_histograms) +
           ", max_observable_counters=" + std::to_string(capacity.max_observable_counters) +
           ", publish_unchanged=" + std::string(publish_unchanged ? "true" : "false") + ")";
}

std::string Sinks::to_string() const {
    return "Sinks(iceoryx2=" + iceoryx2.to_string() + ", file=" + file.to_string() + ")";
}

std::string Settings::to_string() const {
    std::string out = "Settings(loaded=" + std::string(loaded ? "true" : "false") +
                      ", options=" + options.to_string() + ", sinks=" + sinks.to_string() +
                      ", diagnostics=[";
    for (std::size_t i = 0; i < diagnostics.size(); ++i) {
        if (i != 0U) {
            out += "; ";
        }
        out += diagnostics[i].to_string();
    }
    out += "])";
    return out;
}

namespace {

// --- field hooks (refactor-settings-table-parsing) --------------------------
// One line per field: the key arrives from the table, the MEANING lives once
// in core::settings_io. Table order = the exact sequence merge_metrics_document
// used to read fields.

void read_collect_interval(const char* key, const nlohmann::json& document,
                           core::SettingsSource source,
                           std::vector<core::SettingsDiagnostic>& diagnostics, Settings& out) {
    io::read_duration_ns(document, key, source, diagnostics, out.options.collect_interval);
}

void read_max_meters(const char* key, const nlohmann::json& document, core::SettingsSource source,
                     std::vector<core::SettingsDiagnostic>& diagnostics, Settings& out) {
    io::read_bounded_u32(document, key, source, diagnostics, out.options.capacity.max_meters);
}

void read_max_counters(const char* key, const nlohmann::json& document, core::SettingsSource source,
                       std::vector<core::SettingsDiagnostic>& diagnostics, Settings& out) {
    io::read_bounded_u32(document, key, source, diagnostics, out.options.capacity.max_counters);
}

void read_max_gauges(const char* key, const nlohmann::json& document, core::SettingsSource source,
                     std::vector<core::SettingsDiagnostic>& diagnostics, Settings& out) {
    io::read_bounded_u32(document, key, source, diagnostics, out.options.capacity.max_gauges);
}

void read_max_statistics(const char* key, const nlohmann::json& document,
                         core::SettingsSource source,
                         std::vector<core::SettingsDiagnostic>& diagnostics, Settings& out) {
    io::read_bounded_u32(document, key, source, diagnostics, out.options.capacity.max_statistics);
}

void read_max_explicit_histograms(const char* key, const nlohmann::json& document,
                                  core::SettingsSource source,
                                  std::vector<core::SettingsDiagnostic>& diagnostics,
                                  Settings& out) {
    io::read_bounded_u32(document, key, source, diagnostics,
                         out.options.capacity.max_explicit_histograms);
}

void read_max_exponential_histograms(const char* key, const nlohmann::json& document,
                                     core::SettingsSource source,
                                     std::vector<core::SettingsDiagnostic>& diagnostics,
                                     Settings& out) {
    io::read_bounded_u32(document, key, source, diagnostics,
                         out.options.capacity.max_exponential_histograms);
}

constexpr io::ReadField<Settings> document_fields[] = {
    {"collect_interval_ns", &read_collect_interval},
    {"max_meters", &read_max_meters},
    {"max_counters", &read_max_counters},
    {"max_gauges", &read_max_gauges},
    {"max_statistics", &read_max_statistics},
    {"max_explicit_histograms", &read_max_explicit_histograms},
    {"max_exponential_histograms", &read_max_exponential_histograms},
};

// --- nested sink sections and retired `sink` alias --------------------------

void read_file_path(const nlohmann::json& file, core::SettingsSource source,
                    std::vector<core::SettingsDiagnostic>& diagnostics, const char* field,
                    Settings& out) {
    const auto it = file.find("path");
    if (it == file.end()) {
        return;
    }
    if (!it->is_string()) {
        add_diagnostic(diagnostics, source, field, "expected a string");
        return;
    }
    out.sinks.file.path = it->get<std::string>();
}

void read_file_append(const nlohmann::json& file, core::SettingsSource source,
                      std::vector<core::SettingsDiagnostic>& diagnostics, const char* field,
                      Settings& out) {
    const auto it = file.find("append");
    if (it == file.end()) {
        return;
    }
    if (!it->is_boolean()) {
        add_diagnostic(diagnostics, source, field, "expected a boolean");
        return;
    }
    out.sinks.file.append = it->get<bool>();
}

void read_iceoryx2_service(const nlohmann::json& ice, core::SettingsSource source,
                           std::vector<core::SettingsDiagnostic>& diagnostics, Settings& out) {
    const auto it = ice.find("service_name");
    if (it == ice.end()) {
        return;
    }
    if (!it->is_string()) {
        add_diagnostic(diagnostics, source, "sinks.iceoryx2.service_name", "expected a string");
        return;
    }
    out.sinks.iceoryx2.service_name = it->get<std::string>();
}

void read_iceoryx2_buffer(const nlohmann::json& ice, core::SettingsSource source,
                          std::vector<core::SettingsDiagnostic>& diagnostics, Settings& out) {
    const auto it = ice.find("subscriber_max_buffer_size");
    if (it == ice.end()) {
        return;
    }
    if (!it->is_number_unsigned()) {
        add_diagnostic(diagnostics, source, "sinks.iceoryx2.subscriber_max_buffer_size",
                       "expected a non-negative integer");
        return;
    }
    out.sinks.iceoryx2.subscriber_max_buffer_size = it->get<std::uint64_t>();
}

void read_nested_sinks(const nlohmann::json& document, core::SettingsSource source, Settings& out) {
    const auto sinks = document.find("sinks");
    if (sinks == document.end()) {
        return;
    }
    if (!sinks->is_object()) {
        add_diagnostic(out.diagnostics, source, "sinks", "expected a JSON object");
        return;
    }
    if (const auto ice = sinks->find("iceoryx2"); ice != sinks->end()) {
        if (!ice->is_object()) {
            add_diagnostic(out.diagnostics, source, "sinks.iceoryx2", "expected a JSON object");
        } else {
            read_iceoryx2_service(*ice, source, out.diagnostics, out);
            read_iceoryx2_buffer(*ice, source, out.diagnostics, out);
        }
    }
    if (const auto file = sinks->find("file"); file != sinks->end()) {
        if (!file->is_object()) {
            add_diagnostic(out.diagnostics, source, "sinks.file", "expected a JSON object");
        } else {
            read_file_path(*file, source, out.diagnostics, "sinks.file.path", out);
            read_file_append(*file, source, out.diagnostics, "sinks.file.append", out);
        }
    }
    for (const auto& [key, value] : sinks->items()) {
        if (key == "iceoryx2" || key == "file") {
            continue;
        }
        if (!value.is_object()) {
            add_diagnostic(out.diagnostics, source, "sinks." + key, "expected a JSON object");
        }
    }
}

void reject_retired_sink(const nlohmann::json& document, core::SettingsSource source,
                         Settings& out) {
    const auto legacy = document.find("sink");
    if (legacy == document.end()) {
        return;
    }
    if (!legacy->is_object()) {
        add_diagnostic(out.diagnostics, source, "sink",
                       "retired alias for sinks.file; expected a JSON object");
        return;
    }
    if (legacy->contains("path")) {
        add_diagnostic(out.diagnostics, source, "sink.path", "retired alias for sinks.file.path");
    }
    if (legacy->contains("append")) {
        add_diagnostic(out.diagnostics, source, "sink.append",
                       "retired alias for sinks.file.append");
    }
}

void merge_sinks_document(const nlohmann::json& document, core::SettingsSource source,
                          Settings& out) {
    read_nested_sinks(document, source, out);
    reject_retired_sink(document, source, out);
}

// --- write hooks: the to_json slots, same table pattern (design D4). -------
void write_loaded(nlohmann::json& object, const char* key, const Settings& settings) {
    object[key] = settings.loaded;
}

void write_collect_interval(nlohmann::json& object, const char* key, const Settings& settings) {
    object[key] = settings.options.collect_interval.count();
}

void write_max_meters(nlohmann::json& object, const char* key, const Settings& settings) {
    object[key] = settings.options.capacity.max_meters;
}

void write_max_counters(nlohmann::json& object, const char* key, const Settings& settings) {
    object[key] = settings.options.capacity.max_counters;
}

void write_max_gauges(nlohmann::json& object, const char* key, const Settings& settings) {
    object[key] = settings.options.capacity.max_gauges;
}

void write_max_statistics(nlohmann::json& object, const char* key, const Settings& settings) {
    object[key] = settings.options.capacity.max_statistics;
}

void write_max_explicit_histograms(nlohmann::json& object, const char* key,
                                   const Settings& settings) {
    object[key] = settings.options.capacity.max_explicit_histograms;
}

void write_max_exponential_histograms(nlohmann::json& object, const char* key,
                                      const Settings& settings) {
    object[key] = settings.options.capacity.max_exponential_histograms;
}

constexpr io::WriteField<Settings> json_fields[] = {
    {"loaded", &write_loaded},
    {"collect_interval_ns", &write_collect_interval},
    {"max_meters", &write_max_meters},
    {"max_counters", &write_max_counters},
    {"max_gauges", &write_max_gauges},
    {"max_statistics", &write_max_statistics},
    {"max_explicit_histograms", &write_max_explicit_histograms},
    {"max_exponential_histograms", &write_max_exponential_histograms},
};

void merge_metrics_document(const nlohmann::json& document, core::SettingsSource source,
                            Settings& out) {
    if (!document.is_object()) {
        add_diagnostic(out.diagnostics, source, "", "document is not a JSON object");
        return;
    }
    // Validate the raw document against the partial profile before projection;
    // the legacy best-effort merge preserves per-field diagnostics and partial
    // profiles.
    generated_json_schema::ValidationFailure failure{};
    const bool schema_ok =
        generated_json_schema::validate_metrics_config_partial(document, failure);
    io::read_fields(document, source, document_fields, out);
    merge_sinks_document(document, source, out);
    if (!schema_ok) {
        const std::string field(failure.path);
        const std::string message = std::string("schema: ") + failure.keyword;
        bool duplicate = false;
        for (const core::SettingsDiagnostic& diag : out.diagnostics) {
            if (diag.source == source && diag.field == field) {
                duplicate = true;
                break;
            }
        }
        if (!duplicate) {
            add_diagnostic(out.diagnostics, source, field, message);
        }
    }
}

void apply_env_interval(const char* env_name, const char* field,
                        std::vector<core::SettingsDiagnostic>& diagnostics, Settings& out) {
    io::read_env_duration_ns(env_name, field, diagnostics, out.options.collect_interval);
}

constexpr io::EnvField<Settings> env_fields[] = {
    {"NEXIGEN_METRICS_COLLECT_INTERVAL_NS", "collect_interval_ns", &apply_env_interval},
};

void apply_metrics_environment(Settings& out) {
    io::apply_env_fields(env_fields, out);
}

} // namespace

void to_json(nlohmann::json& j, const Settings& settings) {
    nlohmann::json object = nlohmann::json::object();
    io::write_fields(object, json_fields, settings);
    nlohmann::json iceoryx2;
    to_json(iceoryx2, settings.sinks.iceoryx2);
    nlohmann::json file;
    to_json(file, settings.sinks.file);
    object["sinks"] = nlohmann::json{{"iceoryx2", std::move(iceoryx2)}, {"file", std::move(file)}};
    io::write_diagnostics(object, settings.diagnostics);
    j = std::move(object);
}

core::Status load_metrics_settings(const core::SettingsPath& path, Settings& out,
                                   bool apply_environment_flag) noexcept {
    return core::settings_io::load_settings_document(
        path, out, &merge_metrics_document, &apply_metrics_environment, apply_environment_flag);
}

core::Result<ValidatedMetricProviderConfig>
make_validated_metric_provider_config(const Settings& settings,
                                      std::string_view* failure_field) noexcept {
    ValidatedMetricProviderConfig::Builder builder;
    builder.set_collect_interval(settings.options.collect_interval);
    builder.set_background_cpus(settings.options.background_cpus);
    builder.set_capacity(settings.options.capacity);
    builder.set_publish_unchanged(settings.options.publish_unchanged);
    return builder.build(failure_field);
}

} // namespace nexigen::metrics
