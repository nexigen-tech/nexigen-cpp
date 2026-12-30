// nexigen::metrics — cold-path implementation of the metrics settings loader
// (change refactor-settings-into-subsystem-modules; spec metrics/metrics-settings;
// ADR 0121 adds module-private immutable staging).
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnull-dereference"
#include <nlohmann/json.hpp>

#include <nexigen/core/settings_io.hpp>
#include <nexigen/metrics/json_file_metric_sink.hpp>
#include <nexigen/metrics/metric_provider.hpp>
#include <nexigen/metrics/metrics_settings.hpp>
#pragma GCC diagnostic pop

#include "generated/json_schema_validation.hpp"
#include "settings_staging.hpp"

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
using Staging = detail::MetricsSettingsStaging;

// --- field hooks ----------------------------------------------------------

void read_collect_interval(const char* key, const nlohmann::json& document,
                           core::SettingsSource source,
                           std::vector<core::SettingsDiagnostic>& diagnostics, Staging& out) {
    io::read_duration_ns(document, key, source, diagnostics, out.collect_interval);
}

void read_max_meters(const char* key, const nlohmann::json& document, core::SettingsSource source,
                     std::vector<core::SettingsDiagnostic>& diagnostics, Staging& out) {
    io::read_bounded_u32(document, key, source, diagnostics, out.max_meters);
}

void read_max_counters(const char* key, const nlohmann::json& document, core::SettingsSource source,
                       std::vector<core::SettingsDiagnostic>& diagnostics, Staging& out) {
    io::read_bounded_u32(document, key, source, diagnostics, out.max_counters);
}

void read_max_gauges(const char* key, const nlohmann::json& document, core::SettingsSource source,
                     std::vector<core::SettingsDiagnostic>& diagnostics, Staging& out) {
    io::read_bounded_u32(document, key, source, diagnostics, out.max_gauges);
}

void read_max_statistics(const char* key, const nlohmann::json& document,
                         core::SettingsSource source,
                         std::vector<core::SettingsDiagnostic>& diagnostics, Staging& out) {
    io::read_bounded_u32(document, key, source, diagnostics, out.max_statistics);
}

void read_max_explicit_histograms(const char* key, const nlohmann::json& document,
                                  core::SettingsSource source,
                                  std::vector<core::SettingsDiagnostic>& diagnostics,
                                  Staging& out) {
    io::read_bounded_u32(document, key, source, diagnostics, out.max_explicit_histograms);
}

void read_max_exponential_histograms(const char* key, const nlohmann::json& document,
                                     core::SettingsSource source,
                                     std::vector<core::SettingsDiagnostic>& diagnostics,
                                     Staging& out) {
    io::read_bounded_u32(document, key, source, diagnostics, out.max_exponential_histograms);
}

constexpr io::ReadField<Staging> document_fields[] = {
    {"collect_interval_ns", &read_collect_interval},
    {"max_meters", &read_max_meters},
    {"max_counters", &read_max_counters},
    {"max_gauges", &read_max_gauges},
    {"max_statistics", &read_max_statistics},
    {"max_explicit_histograms", &read_max_explicit_histograms},
    {"max_exponential_histograms", &read_max_exponential_histograms},
};

void read_file_path(const nlohmann::json& file, core::SettingsSource source,
                    std::vector<core::SettingsDiagnostic>& diagnostics, const char* field,
                    Staging& out) {
    const auto it = file.find("path");
    if (it == file.end()) {
        return;
    }
    if (!it->is_string()) {
        add_diagnostic(diagnostics, source, field, "expected a string");
        return;
    }
    out.file.path = it->get<std::string>();
}

void read_file_append(const nlohmann::json& file, core::SettingsSource source,
                      std::vector<core::SettingsDiagnostic>& diagnostics, const char* field,
                      Staging& out) {
    const auto it = file.find("append");
    if (it == file.end()) {
        return;
    }
    if (!it->is_boolean()) {
        add_diagnostic(diagnostics, source, field, "expected a boolean");
        return;
    }
    out.file.append = it->get<bool>();
}

void read_com_service(const nlohmann::json& ice, core::SettingsSource source,
                      std::vector<core::SettingsDiagnostic>& diagnostics, Staging& out) {
    const auto it = ice.find("service_name");
    if (it == ice.end()) {
        return;
    }
    if (!it->is_string()) {
        add_diagnostic(diagnostics, source, "sinks.com.service_name", "expected a string");
        return;
    }
    out.com.service_name = it->get<std::string>();
}

void read_com_buffer(const nlohmann::json& ice, core::SettingsSource source,
                     std::vector<core::SettingsDiagnostic>& diagnostics, Staging& out) {
    const auto it = ice.find("subscriber_max_buffer_size");
    if (it == ice.end()) {
        return;
    }
    if (!it->is_number_unsigned()) {
        add_diagnostic(diagnostics, source, "sinks.com.subscriber_max_buffer_size",
                       "expected a non-negative integer");
        return;
    }
    out.com.subscriber_max_buffer_size = it->get<std::uint64_t>();
}

void read_nested_sinks(const nlohmann::json& document, core::SettingsSource source, Staging& out) {
    const auto sinks = document.find("sinks");
    if (sinks == document.end()) {
        return;
    }
    if (!sinks->is_object()) {
        add_diagnostic(out.diagnostics, source, "sinks", "expected a JSON object");
        return;
    }
    if (const auto ice = sinks->find("com"); ice != sinks->end()) {
        if (!ice->is_object()) {
            add_diagnostic(out.diagnostics, source, "sinks.com", "expected a JSON object");
        } else {
            read_com_service(*ice, source, out.diagnostics, out);
            read_com_buffer(*ice, source, out.diagnostics, out);
        }
    }
    if (sinks->contains("iceoryx2")) {
        add_diagnostic(out.diagnostics, source, "sinks.iceoryx2", "retired alias for sinks.com");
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
        if (key == "com" || key == "file" || key == "iceoryx2") {
            continue;
        }
        if (!value.is_object()) {
            add_diagnostic(out.diagnostics, source, "sinks." + key, "expected a JSON object");
        }
    }
}

void reject_retired_sink(const nlohmann::json& document, core::SettingsSource source,
                         Staging& out) {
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
                          Staging& out) {
    read_nested_sinks(document, source, out);
    reject_retired_sink(document, source, out);
}

// --- write hooks ----------------------------------------------------------

void write_loaded(nlohmann::json& object, const char* key, const Settings& settings) {
    object[key] = settings.loaded();
}

void write_collect_interval(nlohmann::json& object, const char* key, const Settings& settings) {
    object[key] = settings.options().collect_interval().count();
}

void write_max_meters(nlohmann::json& object, const char* key, const Settings& settings) {
    object[key] = settings.options().capacity().max_meters();
}

void write_max_counters(nlohmann::json& object, const char* key, const Settings& settings) {
    object[key] = settings.options().capacity().max_counters();
}

void write_max_gauges(nlohmann::json& object, const char* key, const Settings& settings) {
    object[key] = settings.options().capacity().max_gauges();
}

void write_max_statistics(nlohmann::json& object, const char* key, const Settings& settings) {
    object[key] = settings.options().capacity().max_statistics();
}

void write_max_explicit_histograms(nlohmann::json& object, const char* key,
                                   const Settings& settings) {
    object[key] = settings.options().capacity().max_explicit_histograms();
}

void write_max_exponential_histograms(nlohmann::json& object, const char* key,
                                      const Settings& settings) {
    object[key] = settings.options().capacity().max_exponential_histograms();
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
                            Staging& out) {
    if (!document.is_object()) {
        add_diagnostic(out.diagnostics, source, "", "document is not a JSON object");
        return;
    }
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
                        std::vector<core::SettingsDiagnostic>& diagnostics, Staging& out) {
    io::read_env_duration_ns(env_name, field, diagnostics, out.collect_interval);
}

constexpr io::EnvField<Staging> env_fields[] = {
    {"NEXIGEN_METRICS_COLLECT_INTERVAL_NS", "collect_interval_ns", &apply_env_interval},
};

void apply_metrics_environment(Staging& out) {
    io::apply_env_fields(env_fields, out);
}

} // namespace

Sinks::Builder::Builder(const Sinks& seed) noexcept : com_(seed.com_), file_(seed.file_) {}

Sinks::Builder& Sinks::Builder::set_com(ComMetricSinkSettings value) noexcept {
    com_ = std::move(value);
    return *this;
}
Sinks::Builder& Sinks::Builder::set_file(JsonFileMetricSinkConfig value) noexcept {
    file_ = std::move(value);
    return *this;
}
core::Result<Sinks> Sinks::Builder::build(std::string_view* failure_field) const noexcept {
    static_cast<void>(failure_field);
    Sinks out;
    out.com_ = com_;
    out.file_ = file_;
    return out;
}

std::string Sinks::to_string() const {
    return "Sinks(com=" + com_.to_string() + ", file=" + file_.to_string() + ")";
}

Settings::Options::Builder::Builder(const Options& seed) noexcept
    : collect_interval_(seed.collect_interval_), background_cpus_(seed.background_cpus_),
      capacity_(seed.capacity_), publish_unchanged_(seed.publish_unchanged_) {}

Settings::Options::Builder&
Settings::Options::Builder::set_collect_interval(std::chrono::nanoseconds value) noexcept {
    collect_interval_ = value;
    return *this;
}
Settings::Options::Builder&
Settings::Options::Builder::set_background_cpus(nexigen::runtime::CpuSet value) noexcept {
    background_cpus_ = std::move(value);
    return *this;
}
Settings::Options::Builder&
Settings::Options::Builder::set_capacity(MetricCapacityConfig value) noexcept {
    capacity_ = std::move(value);
    return *this;
}
Settings::Options::Builder& Settings::Options::Builder::set_publish_unchanged(bool value) noexcept {
    publish_unchanged_ = value;
    return *this;
}
core::Result<Settings::Options>
Settings::Options::Builder::build(std::string_view* failure_field) const noexcept {
    static_cast<void>(failure_field);
    Options out;
    out.collect_interval_ = collect_interval_;
    out.background_cpus_ = background_cpus_;
    out.capacity_ = capacity_;
    out.publish_unchanged_ = publish_unchanged_;
    return out;
}

std::string Settings::Options::to_string() const {
    return "MetricProviderConfig(collect_interval_ns=" + std::to_string(collect_interval_.count()) +
           ", background_cpus=" + background_cpus_.to_string() +
           ", max_meters=" + std::to_string(capacity_.max_meters()) +
           ", max_counters=" + std::to_string(capacity_.max_counters()) +
           ", max_gauges=" + std::to_string(capacity_.max_gauges()) +
           ", max_states=" + std::to_string(capacity_.max_states()) +
           ", max_statistics=" + std::to_string(capacity_.max_statistics()) +
           ", max_explicit_histograms=" + std::to_string(capacity_.max_explicit_histograms()) +
           ", max_exponential_histograms=" +
           std::to_string(capacity_.max_exponential_histograms()) +
           ", max_observable_counters=" + std::to_string(capacity_.max_observable_counters()) +
           ", publish_unchanged=" + std::string(publish_unchanged_ ? "true" : "false") + ")";
}

Settings::Builder::Builder(const Settings& seed) noexcept
    : options_(seed.options_), sinks_(seed.sinks_), loaded_(seed.loaded_),
      diagnostics_(seed.diagnostics_) {}

Settings::Builder& Settings::Builder::set_options(Options value) noexcept {
    options_ = std::move(value);
    return *this;
}
Settings::Builder& Settings::Builder::set_sinks(Sinks value) noexcept {
    sinks_ = std::move(value);
    return *this;
}
Settings::Builder& Settings::Builder::set_loaded(bool value) noexcept {
    loaded_ = value;
    return *this;
}
Settings::Builder&
Settings::Builder::set_diagnostics(std::vector<core::SettingsDiagnostic> value) noexcept {
    diagnostics_ = std::move(value);
    return *this;
}
core::Result<Settings> Settings::Builder::build(std::string_view* failure_field) const noexcept {
    static_cast<void>(failure_field);
    Settings out;
    out.options_ = options_;
    out.sinks_ = sinks_;
    out.loaded_ = loaded_;
    out.diagnostics_ = diagnostics_;
    return out;
}

std::string Settings::to_string() const {
    std::string out = "Settings(loaded=" + std::string(loaded_ ? "true" : "false") +
                      ", options=" + options_.to_string() + ", sinks=" + sinks_.to_string() +
                      ", diagnostics=[";
    for (std::size_t i = 0; i < diagnostics_.size(); ++i) {
        if (i != 0U) {
            out += "; ";
        }
        out += diagnostics_[i].to_string();
    }
    out += "])";
    return out;
}

void to_json(nlohmann::json& j, const Settings& settings) {
    nlohmann::json object = nlohmann::json::object();
    io::write_fields(object, json_fields, settings);
    nlohmann::json com;
    to_json(com, settings.sinks().com());
    nlohmann::json file;
    to_json(file, settings.sinks().file());
    object["sinks"] = nlohmann::json{{"com", std::move(com)}, {"file", std::move(file)}};
    io::write_diagnostics(object, settings.diagnostics());
    j = std::move(object);
}

core::Status load_metrics_settings(const core::SettingsPath& path, Settings& out,
                                   bool apply_environment_flag) noexcept {
    Staging staging;
    const core::Status status = core::settings_io::load_settings_document(
        path, staging, &merge_metrics_document, &apply_metrics_environment, apply_environment_flag);
    out = staging.commit();
    return status;
}

core::Result<ValidatedMetricProviderConfig>
make_validated_metric_provider_config(const Settings& settings,
                                      std::string_view* failure_field) noexcept {
    ValidatedMetricProviderConfig::Builder builder;
    builder.set_collect_interval(settings.options().collect_interval());
    builder.set_background_cpus(settings.options().background_cpus());
    builder.set_capacity(settings.options().capacity());
    builder.set_publish_unchanged(settings.options().publish_unchanged());
    return builder.build(failure_field);
}

} // namespace nexigen::metrics
