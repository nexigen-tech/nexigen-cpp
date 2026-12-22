// nexigen::tracing — cold-path implementation of the global/local settings
// loader (change refactor-settings-into-subsystem-modules; spec
// tracing/tracing-settings; suite-platform-orchestration adds nested sink
// sections and legacy sink aliases).
//
// Everything in this unit is initialization-time code: file I/O, JSON,
// std::string and diagnostics are explicitly allowed here and never reach a
// span or sink hot path. nlohmann/json headers trigger -Wnull-dereference
// under -O3 (pre-existing upstream issue), so the pragma guards this cold unit
// only.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnull-dereference"
#include <nlohmann/json.hpp>

#include <nexigen/core/settings_io.hpp>
#include <nexigen/tracing/json_file_trace_sink.hpp>
#include <nexigen/tracing/tracer_provider.hpp>
#include <nexigen/tracing/tracing_settings.hpp>
#pragma GCC diagnostic pop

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

} // namespace

std::string Sinks::to_string() const {
    return "Sinks(iceoryx2=" + iceoryx2.to_string() + ", file=" + file.to_string() + ")";
}

std::string Settings::to_string() const {
    std::string out = "Settings(loaded=" + std::string(loaded ? "true" : "false") +
                      ", options=" + nexigen::tracing::to_string(options) +
                      ", sinks=" + sinks.to_string() + ", diagnostics=[";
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
// One line per field (max_tracers keeps its bespoke 1..64 rule); the key
// arrives from the table, shared meanings live in core::settings_io. Table
// order = the exact sequence merge_tracing_document used to read fields.
// Background placement is app-level and is not a tracing settings field.

void read_max_tracers(const char* key, const nlohmann::json& document, core::SettingsSource source,
                      std::vector<core::SettingsDiagnostic>& diagnostics, Settings& out) {
    const auto it = document.find(key);
    if (it == document.end()) {
        return;
    }
    std::uint64_t value = 0;
    if (!io::unsigned_value(*it, value) || value < 1ULL || value > max_tracers_limit) {
        add_diagnostic(diagnostics, source, key, "expected an integer in 1..64");
        return;
    }
    out.options.max_tracers = static_cast<std::uint32_t>(value);
}

void read_max_spans_per_window(const char* key, const nlohmann::json& document,
                               core::SettingsSource source,
                               std::vector<core::SettingsDiagnostic>& diagnostics, Settings& out) {
    io::read_staged_u64(document, key, std::numeric_limits<std::uint64_t>::max(), source,
                        diagnostics, out.options.max_spans_per_window);
}

void read_window_ns(const char* key, const nlohmann::json& document, core::SettingsSource source,
                    std::vector<core::SettingsDiagnostic>& diagnostics, Settings& out) {
    io::read_staged_u64(document, key, std::numeric_limits<std::uint64_t>::max(), source,
                        diagnostics, out.options.window_ns);
}

void read_poll_interval(const char* key, const nlohmann::json& document,
                        core::SettingsSource source,
                        std::vector<core::SettingsDiagnostic>& diagnostics, Settings& out) {
    io::read_staged_u32(document, key, std::numeric_limits<std::uint32_t>::max(), source,
                        diagnostics, out.options.worker_poll_interval_us);
}

constexpr io::ReadField<Settings> document_fields[] = {
    {"max_tracers", &read_max_tracers},
    {"max_spans_per_window", &read_max_spans_per_window},
    {"window_ns", &read_window_ns},
    {"worker_poll_interval_us", &read_poll_interval},
};

// --- nested sink sections and legacy `sink` alias ---------------------------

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

void read_file_rotation(const nlohmann::json& file, core::SettingsSource source,
                        std::vector<core::SettingsDiagnostic>& diagnostics, const char* field,
                        Settings& out) {
    const auto it = file.find("rotation");
    if (it == file.end()) {
        return;
    }
    if (!it->is_string()) {
        add_diagnostic(diagnostics, source, field, "expected a string");
        return;
    }
    RotationPolicy parsed = out.sinks.file.rotation;
    if (!from_string(it->get<std::string>(), parsed)) {
        add_diagnostic(diagnostics, source, field, "expected None, Hourly or Daily");
        return;
    }
    out.sinks.file.rotation = parsed;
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

void read_iceoryx2_depth(const nlohmann::json& ice, core::SettingsSource source,
                         std::vector<core::SettingsDiagnostic>& diagnostics, Settings& out) {
    const auto it = ice.find("subscriber_max_buffer_depth");
    if (it == ice.end()) {
        return;
    }
    if (!it->is_number_unsigned()) {
        add_diagnostic(diagnostics, source, "sinks.iceoryx2.subscriber_max_buffer_depth",
                       "expected a non-negative integer");
        return;
    }
    out.sinks.iceoryx2.subscriber_max_buffer_depth = it->get<std::uint64_t>();
}

void read_nested_sinks(const nlohmann::json& document, core::SettingsSource source, Settings& out,
                       bool& nested_file_declared) {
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
            read_iceoryx2_depth(*ice, source, out.diagnostics, out);
            // Rate-limit keys are provider-level; unknown iceoryx2 keys are ignored.
        }
    }
    if (const auto file = sinks->find("file"); file != sinks->end()) {
        nested_file_declared = true;
        if (!file->is_object()) {
            add_diagnostic(out.diagnostics, source, "sinks.file", "expected a JSON object");
        } else {
            read_file_path(*file, source, out.diagnostics, "sinks.file.path", out);
            read_file_rotation(*file, source, out.diagnostics, "sinks.file.rotation", out);
            read_file_uint(*file, "max_spans_per_window", source, out.diagnostics,
                           "sinks.file.max_spans_per_window", out.sinks.file.max_spans_per_window);
            read_file_uint(*file, "window_ns", source, out.diagnostics, "sinks.file.window_ns",
                           out.sinks.file.window_ns);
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

void merge_legacy_sink_path(const nlohmann::json& legacy, core::SettingsSource source,
                            Settings& out) {
    const auto path = legacy.find("path");
    if (path == legacy.end()) {
        return;
    }
    if (!path->is_string()) {
        add_diagnostic(out.diagnostics, source, "sink.path", "expected a string");
        return;
    }
    out.sinks.file.path = path->get<std::string>();
    add_diagnostic(out.diagnostics, source, "sink.path", "deprecated alias for sinks.file.path");
}

void merge_legacy_sink_rotation(const nlohmann::json& legacy, core::SettingsSource source,
                                Settings& out) {
    const auto rotation = legacy.find("rotation");
    if (rotation == legacy.end()) {
        return;
    }
    if (!rotation->is_string()) {
        add_diagnostic(out.diagnostics, source, "sink.rotation", "expected a string");
        return;
    }
    RotationPolicy parsed = out.sinks.file.rotation;
    if (from_string(rotation->get<std::string>(), parsed)) {
        out.sinks.file.rotation = parsed;
        add_diagnostic(out.diagnostics, source, "sink.rotation",
                       "deprecated alias for sinks.file.rotation");
    } else {
        add_diagnostic(out.diagnostics, source, "sink.rotation", "expected None, Hourly or Daily");
    }
}

void merge_legacy_sink_uint(const nlohmann::json& legacy, const char* key, const char* diag_field,
                            const char* alias, core::SettingsSource source, Settings& out,
                            std::uint64_t& target) {
    const auto value = legacy.find(key);
    if (value == legacy.end()) {
        return;
    }
    if (!value->is_number_unsigned()) {
        add_diagnostic(out.diagnostics, source, diag_field, "expected a non-negative integer");
        return;
    }
    target = value->get<std::uint64_t>();
    add_diagnostic(out.diagnostics, source, diag_field, alias);
}

void read_legacy_sink(const nlohmann::json& document, bool nested_file_declared,
                      core::SettingsSource source, Settings& out) {
    const auto legacy = document.find("sink");
    if (legacy == document.end()) {
        return;
    }
    if (nested_file_declared) {
        add_diagnostic(out.diagnostics, source, "sink",
                       "deprecated alias ignored; sinks.file is set");
        return;
    }
    if (!legacy->is_object()) {
        add_diagnostic(out.diagnostics, source, "sink", "expected a JSON object");
        return;
    }
    merge_legacy_sink_path(*legacy, source, out);
    merge_legacy_sink_rotation(*legacy, source, out);
    merge_legacy_sink_uint(*legacy, "max_spans_per_window", "sink.max_spans_per_window",
                           "deprecated alias for sinks.file.max_spans_per_window", source, out,
                           out.sinks.file.max_spans_per_window);
    merge_legacy_sink_uint(*legacy, "window_ns", "sink.window_ns",
                           "deprecated alias for sinks.file.window_ns", source, out,
                           out.sinks.file.window_ns);
}

void merge_sinks_document(const nlohmann::json& document, core::SettingsSource source,
                          Settings& out) {
    bool nested_file_declared = false;
    read_nested_sinks(document, source, out, nested_file_declared);
    read_legacy_sink(document, nested_file_declared, source, out);
}

// --- write hooks: the to_json slots, same table pattern (design D4). -------
void write_loaded(nlohmann::json& object, const char* key, const Settings& settings) {
    object[key] = settings.loaded;
}

void write_max_tracers(nlohmann::json& object, const char* key, const Settings& settings) {
    object[key] = settings.options.max_tracers;
}

void write_max_spans(nlohmann::json& object, const char* key, const Settings& settings) {
    object[key] = settings.options.max_spans_per_window;
}

void write_window_ns(nlohmann::json& object, const char* key, const Settings& settings) {
    object[key] = settings.options.window_ns;
}

void write_poll_interval(nlohmann::json& object, const char* key, const Settings& settings) {
    object[key] = settings.options.worker_poll_interval_us;
}

constexpr io::WriteField<Settings> json_fields[] = {
    {"loaded", &write_loaded},
    {"max_tracers", &write_max_tracers},
    {"max_spans_per_window", &write_max_spans},
    {"window_ns", &write_window_ns},
    {"worker_poll_interval_us", &write_poll_interval},
};

void merge_tracing_document(const nlohmann::json& document, core::SettingsSource source,
                            Settings& out) {
    if (!document.is_object()) {
        add_diagnostic(out.diagnostics, source, "", "document is not a JSON object");
        return;
    }
    io::read_fields(document, source, document_fields, out);
    merge_sinks_document(document, source, out);
}

void apply_env_max_tracers(const char* env_name, const char* field,
                           std::vector<core::SettingsDiagnostic>& diagnostics, Settings& out) {
    io::read_env_range_u32(env_name, field, 1ULL, max_tracers_limit, diagnostics,
                           out.options.max_tracers, "expected an integer in 1..64");
}

void apply_env_max_spans(const char* env_name, const char* field,
                         std::vector<core::SettingsDiagnostic>& diagnostics, Settings& out) {
    io::read_env_plain_u64(env_name, field, diagnostics, out.options.max_spans_per_window);
}

void apply_env_window_ns(const char* env_name, const char* field,
                         std::vector<core::SettingsDiagnostic>& diagnostics, Settings& out) {
    io::read_env_plain_u64(env_name, field, diagnostics, out.options.window_ns);
}

constexpr io::EnvField<Settings> env_fields[] = {
    {"NEXIGEN_TRACING_MAX_TRACERS", "max_tracers", &apply_env_max_tracers},
    {"NEXIGEN_TRACING_MAX_SPANS_PER_WINDOW", "max_spans_per_window", &apply_env_max_spans},
    {"NEXIGEN_TRACING_WINDOW_NS", "window_ns", &apply_env_window_ns},
};

void apply_tracing_environment(Settings& out) {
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

core::Status load_tracing_settings(const core::SettingsPath& path, Settings& out,
                                   bool apply_environment_flag) noexcept {
    return core::settings_io::load_settings_document(
        path, out, &merge_tracing_document, &apply_tracing_environment, apply_environment_flag);
}

} // namespace nexigen::tracing
