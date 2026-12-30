// nexigen::tracing — cold-path implementation of the tracing settings loader
// (change refactor-settings-into-subsystem-modules; spec tracing/tracing-settings;
// ADR 0121 adds module-private immutable staging).
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnull-dereference"
#include <nlohmann/json.hpp>

#include <nexigen/core/settings_io.hpp>
#include <nexigen/tracing/json_file_trace_sink.hpp>
#include <nexigen/tracing/tracer_provider.hpp>
#include <nexigen/tracing/tracing_settings.hpp>
#pragma GCC diagnostic pop

#include "generated/json_schema_validation.hpp"
#include "settings_staging.hpp"

#include <cerrno>
#include <charconv>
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

namespace nexigen::tracing {
namespace {

namespace io = nexigen::core::settings_io;
using nexigen::core::settings_io::add_diagnostic;
using nexigen::core::settings_io::FileRead;
using nexigen::core::settings_io::parse_u64;
using nexigen::core::settings_io::read_text_file;
using Staging = detail::TracingSettingsStaging;

void read_max_tracers(const char* key, const nlohmann::json& document, core::SettingsSource source,
                      std::vector<core::SettingsDiagnostic>& diagnostics, Staging& out) {
    const auto it = document.find(key);
    if (it == document.end()) {
        return;
    }
    std::uint64_t value = 0;
    if (!io::unsigned_value(*it, value) || value < 1ULL || value > max_tracers_limit) {
        add_diagnostic(diagnostics, source, key, "expected an integer in 1..64");
        return;
    }
    out.max_tracers = static_cast<std::uint32_t>(value);
}

void read_max_spans_per_window(const char* key, const nlohmann::json& document,
                               core::SettingsSource source,
                               std::vector<core::SettingsDiagnostic>& diagnostics, Staging& out) {
    io::read_staged_u64(document, key, std::numeric_limits<std::uint64_t>::max(), source,
                        diagnostics, out.max_spans_per_window);
}

void read_window_ns(const char* key, const nlohmann::json& document, core::SettingsSource source,
                    std::vector<core::SettingsDiagnostic>& diagnostics, Staging& out) {
    io::read_staged_u64(document, key, std::numeric_limits<std::uint64_t>::max(), source,
                        diagnostics, out.window_ns);
}

void read_poll_interval(const char* key, const nlohmann::json& document,
                        core::SettingsSource source,
                        std::vector<core::SettingsDiagnostic>& diagnostics, Staging& out) {
    io::read_staged_u32(document, key, std::numeric_limits<std::uint32_t>::max(), source,
                        diagnostics, out.worker_poll_interval_us);
}

constexpr io::ReadField<Staging> document_fields[] = {
    {"max_tracers", &read_max_tracers},
    {"max_spans_per_window", &read_max_spans_per_window},
    {"window_ns", &read_window_ns},
    {"worker_poll_interval_us", &read_poll_interval},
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

void read_file_rotation(const nlohmann::json& file, core::SettingsSource source,
                        std::vector<core::SettingsDiagnostic>& diagnostics, const char* field,
                        Staging& out) {
    const auto it = file.find("rotation");
    if (it == file.end()) {
        return;
    }
    if (!it->is_string()) {
        add_diagnostic(diagnostics, source, field, "expected a string");
        return;
    }
    RotationPolicy parsed = out.file.rotation;
    if (!from_string(it->get<std::string>(), parsed)) {
        add_diagnostic(diagnostics, source, field, "expected None, Hourly or Daily");
        return;
    }
    out.file.rotation = parsed;
}

void read_file_uint(const nlohmann::json& file, const char* key, core::SettingsSource source,
                    std::vector<core::SettingsDiagnostic>& diagnostics, const char* field,
                    std::uint64_t& target) {
    const auto it = file.find(key);
    if (it == file.end()) {
        return;
    }
    if (!it->is_number_unsigned()) {
        add_diagnostic(diagnostics, source, field, "expected a non-negative integer");
        return;
    }
    target = it->get<std::uint64_t>();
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

void read_com_depth(const nlohmann::json& ice, core::SettingsSource source,
                    std::vector<core::SettingsDiagnostic>& diagnostics, Staging& out) {
    const auto it = ice.find("subscriber_max_buffer_depth");
    if (it == ice.end()) {
        return;
    }
    if (!it->is_number_unsigned()) {
        add_diagnostic(diagnostics, source, "sinks.com.subscriber_max_buffer_depth",
                       "expected a non-negative integer");
        return;
    }
    out.com.subscriber_max_buffer_depth = it->get<std::uint64_t>();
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
            read_com_depth(*ice, source, out.diagnostics, out);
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
            read_file_rotation(*file, source, out.diagnostics, "sinks.file.rotation", out);
            read_file_uint(*file, "max_spans_per_window", source, out.diagnostics,
                           "sinks.file.max_spans_per_window", out.file.max_spans_per_window);
            read_file_uint(*file, "window_ns", source, out.diagnostics, "sinks.file.window_ns",
                           out.file.window_ns);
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
    if (legacy->contains("rotation")) {
        add_diagnostic(out.diagnostics, source, "sink.rotation",
                       "retired alias for sinks.file.rotation");
    }
    if (legacy->contains("max_spans_per_window")) {
        add_diagnostic(out.diagnostics, source, "sink.max_spans_per_window",
                       "retired alias for sinks.file.max_spans_per_window");
    }
    if (legacy->contains("window_ns")) {
        add_diagnostic(out.diagnostics, source, "sink.window_ns",
                       "retired alias for sinks.file.window_ns");
    }
}

void merge_sinks_document(const nlohmann::json& document, core::SettingsSource source,
                          Staging& out) {
    read_nested_sinks(document, source, out);
    reject_retired_sink(document, source, out);
}

void write_loaded(nlohmann::json& object, const char* key, const Settings& settings) {
    object[key] = settings.loaded();
}

void write_max_tracers(nlohmann::json& object, const char* key, const Settings& settings) {
    object[key] = settings.options().max_tracers();
}

void write_max_spans(nlohmann::json& object, const char* key, const Settings& settings) {
    object[key] = settings.options().max_spans_per_window();
}

void write_window_ns(nlohmann::json& object, const char* key, const Settings& settings) {
    object[key] = settings.options().window_ns();
}

void write_poll_interval(nlohmann::json& object, const char* key, const Settings& settings) {
    object[key] = settings.options().worker_poll_interval_us();
}

constexpr io::WriteField<Settings> json_fields[] = {
    {"loaded", &write_loaded},
    {"max_tracers", &write_max_tracers},
    {"max_spans_per_window", &write_max_spans},
    {"window_ns", &write_window_ns},
    {"worker_poll_interval_us", &write_poll_interval},
};

void merge_tracing_document(const nlohmann::json& document, core::SettingsSource source,
                            Staging& out) {
    if (!document.is_object()) {
        add_diagnostic(out.diagnostics, source, "", "document is not a JSON object");
        return;
    }
    generated_json_schema::ValidationFailure failure{};
    const bool schema_ok =
        generated_json_schema::validate_tracing_config_partial(document, failure);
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

void apply_env_max_tracers(const char* env_name, const char* field,
                           std::vector<core::SettingsDiagnostic>& diagnostics, Staging& out) {
    io::read_env_range_u32(env_name, field, 1ULL, max_tracers_limit, diagnostics, out.max_tracers,
                           "expected an integer in 1..64");
}

void apply_env_max_spans(const char* env_name, const char* field,
                         std::vector<core::SettingsDiagnostic>& diagnostics, Staging& out) {
    io::read_env_plain_u64(env_name, field, diagnostics, out.max_spans_per_window);
}

void apply_env_window_ns(const char* env_name, const char* field,
                         std::vector<core::SettingsDiagnostic>& diagnostics, Staging& out) {
    io::read_env_plain_u64(env_name, field, diagnostics, out.window_ns);
}

constexpr io::EnvField<Staging> env_fields[] = {
    {"NEXIGEN_TRACING_MAX_TRACERS", "max_tracers", &apply_env_max_tracers},
    {"NEXIGEN_TRACING_MAX_SPANS_PER_WINDOW", "max_spans_per_window", &apply_env_max_spans},
    {"NEXIGEN_TRACING_WINDOW_NS", "window_ns", &apply_env_window_ns},
};

void apply_tracing_environment(Staging& out) {
    io::apply_env_fields(env_fields, out);
}

} // namespace

Sinks::Builder::Builder(const Sinks& seed) noexcept : com_(seed.com_), file_(seed.file_) {}

Sinks::Builder& Sinks::Builder::set_com(ComTraceSinkSettings value) noexcept {
    com_ = std::move(value);
    return *this;
}
Sinks::Builder& Sinks::Builder::set_file(JsonFileTraceSinkConfig value) noexcept {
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
    : background_cpus_(seed.background_cpus_), max_tracers_(seed.max_tracers_),
      max_spans_per_window_(seed.max_spans_per_window_), window_ns_(seed.window_ns_),
      worker_poll_interval_us_(seed.worker_poll_interval_us_) {}

Settings::Options::Builder&
Settings::Options::Builder::set_background_cpus(nexigen::runtime::CpuSet value) noexcept {
    background_cpus_ = std::move(value);
    return *this;
}
Settings::Options::Builder&
Settings::Options::Builder::set_max_tracers(std::uint32_t value) noexcept {
    max_tracers_ = value;
    return *this;
}
Settings::Options::Builder&
Settings::Options::Builder::set_max_spans_per_window(std::uint64_t value) noexcept {
    max_spans_per_window_ = value;
    return *this;
}
Settings::Options::Builder&
Settings::Options::Builder::set_window_ns(std::uint64_t value) noexcept {
    window_ns_ = value;
    return *this;
}
Settings::Options::Builder&
Settings::Options::Builder::set_worker_poll_interval_us(std::uint32_t value) noexcept {
    worker_poll_interval_us_ = value;
    return *this;
}
core::Result<Settings::Options>
Settings::Options::Builder::build(std::string_view* failure_field) const noexcept {
    static_cast<void>(failure_field);
    Options out;
    out.background_cpus_ = background_cpus_;
    out.max_tracers_ = max_tracers_;
    out.max_spans_per_window_ = max_spans_per_window_;
    out.window_ns_ = window_ns_;
    out.worker_poll_interval_us_ = worker_poll_interval_us_;
    return out;
}

std::string Settings::Options::to_string() const {
    return std::format("TracerProviderConfig(background_cpus={}, "
                       "max_tracers={}, max_spans_per_window={}, "
                       "window_ns={}, worker_poll_interval_us={})",
                       background_cpus_.to_string(), max_tracers_, max_spans_per_window_,
                       window_ns_, worker_poll_interval_us_);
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

core::Status load_tracing_settings(const core::SettingsPath& path, Settings& out,
                                   bool apply_environment_flag) noexcept {
    Staging staging;
    const core::Status status = core::settings_io::load_settings_document(
        path, staging, &merge_tracing_document, &apply_tracing_environment, apply_environment_flag);
    out = staging.commit();
    return status;
}

core::Result<ValidatedTracerProviderConfig>
make_validated_tracer_provider_config(const Settings& settings,
                                      std::string_view* failure_field) noexcept {
    ValidatedTracerProviderConfig::Builder builder;
    builder.set_background_cpus(settings.options().background_cpus());
    builder.set_max_tracers(settings.options().max_tracers());
    builder.set_max_spans_per_window(settings.options().max_spans_per_window());
    builder.set_window_ns(settings.options().window_ns());
    builder.set_worker_poll_interval_us(settings.options().worker_poll_interval_us());
    return builder.build(failure_field);
}

} // namespace nexigen::tracing
