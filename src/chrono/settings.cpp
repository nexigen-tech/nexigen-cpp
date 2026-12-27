// nexigen::chrono — cold-path implementation of the global/local settings
// loader (change add-chrono-clock-service; spec chrono/chrono-settings;
// refactor-settings-table-parsing turns the per-field read/write scaffolding
// into a declarative table over the shared core::settings_io drivers;
// add-clock-authority-core adds the file-only `kind` field and the
// manual+worker-attributes diagnostic).
//
// Everything in this unit is initialization-time code: file I/O, JSON,
// std::string and diagnostics are explicitly allowed here and never reach a
// snapshot or producer path. nlohmann/json headers trigger -Wnull-dereference
// under -O3 (pre-existing upstream issue), so the pragma guards this cold unit
// only.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnull-dereference"
#include <nlohmann/json.hpp>

#include <nexigen/chrono/settings.hpp>
#include <nexigen/core/settings_io.hpp>
#include <nexigen/runtime/thread_management_json.hpp>
#include <nexigen/runtime/thread_spec_settings_json.hpp>
#pragma GCC diagnostic pop

#include "generated/json_schema_validation.hpp"

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace nexigen::chrono {
namespace {

// Shared settings-io helpers (dedup-sink-plumbing; the fix-p2 precedent):
// one implementation instead of per-module copies; imports stay inside the
// TU's anonymous namespace.
namespace io = nexigen::core::settings_io;
using nexigen::core::settings_io::add_diagnostic;
using nexigen::core::settings_io::parse_u64;
using nexigen::core::settings_io::read_text_file;

} // namespace

std::string Settings::Options::to_string() const {
    return "ProviderConfig(collect_interval_ns=" + std::to_string(collect_interval.count()) +
           ", worker_thread=" + worker_thread.to_string() +
           ", kind=" + std::string(nexigen::chrono::to_string(kind)) + ")";
}

std::string Settings::to_string() const {
    return nexigen::core::settings_io::format_settings_summary(loaded, options.to_string(), "none",
                                                               diagnostics);
}

namespace {

// --- field hooks (refactor-settings-table-parsing) --------------------------
// One line per field: key arrives from the table, the MEANING lives once in
// core::settings_io helpers. Table order = the exact sequence merge_document
// used to read fields, so diagnostic wording and order are preserved.

void read_collect_interval(const char* key, const nlohmann::json& document,
                           core::SettingsSource source,
                           std::vector<core::SettingsDiagnostic>& diagnostics, Settings& out) {
    io::read_duration_ns(document, key, source, diagnostics, out.options.collect_interval);
}

void read_core_mask(const char* key, const nlohmann::json& document, core::SettingsSource source,
                    std::vector<core::SettingsDiagnostic>& diagnostics, Settings& out) {
    nexigen::runtime::settings_io::read_core_mask_into(document, key, source, diagnostics,
                                                       out.options.worker_thread);
}

void read_worker_thread(const char* key, const nlohmann::json& document,
                        core::SettingsSource source,
                        std::vector<core::SettingsDiagnostic>& diagnostics, Settings& out) {
    nexigen::runtime::settings_io::read_worker_spec(document, key, source, diagnostics,
                                                    out.options.worker_thread);
}

void read_kind(const char* key, const nlohmann::json& document, core::SettingsSource source,
               std::vector<core::SettingsDiagnostic>& diagnostics, Settings& out) {
    const auto it = document.find(key);
    if (it == document.end()) {
        return;
    }
    const auto* const name = it->get_ptr<const nlohmann::json::string_t*>();
    if (name == nullptr) {
        add_diagnostic(diagnostics, source, key, "expected a string");
        return;
    }
    ProviderKind parsed = out.options.kind;
    if (!from_string(std::string_view(*name), parsed)) {
        add_diagnostic(diagnostics, source, key, "unknown kind");
        return;
    }
    out.options.kind = parsed;
}

void read_segment_name(const char* key, const nlohmann::json& document, core::SettingsSource source,
                       std::vector<core::SettingsDiagnostic>& diagnostics, Settings& out) {
    io::read_sink_string(document, key, out.segment_name, diagnostics, source);
}

void read_required_domains(const char* key, const nlohmann::json& document,
                           core::SettingsSource source,
                           std::vector<core::SettingsDiagnostic>& diagnostics, Settings& out) {
    const auto it = document.find(key);
    if (it == document.end()) {
        return;
    }
    if (!it->is_array()) {
        add_diagnostic(diagnostics, source, key, "expected an array of domain ids");
        return;
    }
    std::vector<std::uint16_t> parsed;
    for (const auto& item : *it) {
        if (!item.is_number_unsigned() || item.get<std::uint64_t>() > 0xFFFFULL) {
            add_diagnostic(diagnostics, source, key, "expected domain ids in 0..65535");
            return;
        }
        parsed.push_back(static_cast<std::uint16_t>(item.get<std::uint64_t>()));
    }
    out.required_domains = std::move(parsed);
}

void read_stale_after(const char* key, const nlohmann::json& document, core::SettingsSource source,
                      std::vector<core::SettingsDiagnostic>& diagnostics, Settings& out) {
    io::read_duration_ns(document, key, source, diagnostics, out.stale_after);
}

void read_holdover(const char* key, const nlohmann::json& document, core::SettingsSource source,
                   std::vector<core::SettingsDiagnostic>& diagnostics, Settings& out) {
    io::read_duration_ns(document, key, source, diagnostics, out.holdover);
}

constexpr io::ReadField<Settings> document_fields[] = {
    {"collect_interval_ns", &read_collect_interval},
    {"core_mask", &read_core_mask},
    {"worker_thread", &read_worker_thread},
    {"kind", &read_kind},
    {"segment_name", &read_segment_name},
    {"required_domains", &read_required_domains},
    {"stale_after_ns", &read_stale_after},
    {"holdover_ns", &read_holdover},
};

// --- write hooks: the to_json slots, same table pattern (design D4). -------
void write_loaded(nlohmann::json& object, const char* key, const Settings& settings) {
    object[key] = settings.loaded;
}

void write_collect_interval(nlohmann::json& object, const char* key, const Settings& settings) {
    object[key] = settings.options.collect_interval.count();
}

void write_worker_thread(nlohmann::json& object, const char* key, const Settings& settings) {
    object[key] = settings.options.worker_thread;
}

void write_kind(nlohmann::json& object, const char* key, const Settings& settings) {
    object[key] = settings.options.kind;
}

void write_segment_name(nlohmann::json& object, const char* key, const Settings& settings) {
    object[key] = settings.segment_name;
}

void write_required_domains(nlohmann::json& object, const char* key, const Settings& settings) {
    object[key] = settings.required_domains;
}

void write_stale_after(nlohmann::json& object, const char* key, const Settings& settings) {
    object[key] = settings.stale_after.count();
}

void write_holdover(nlohmann::json& object, const char* key, const Settings& settings) {
    object[key] = settings.holdover.count();
}

constexpr io::WriteField<Settings> json_fields[] = {
    {"loaded", &write_loaded},
    {"collect_interval_ns", &write_collect_interval},
    {"worker_thread", &write_worker_thread},
    {"kind", &write_kind},
    {"segment_name", &write_segment_name},
    {"required_domains", &write_required_domains},
    {"stale_after_ns", &write_stale_after},
    {"holdover_ns", &write_holdover},
};

} // namespace

void to_json(nlohmann::json& j, const Settings& settings) {
    nlohmann::json object = nlohmann::json::object();
    io::write_fields(object, json_fields, settings);
    io::write_diagnostics(object, settings.diagnostics);
    j = std::move(object);
}

namespace {

void merge_document(const nlohmann::json& document, core::SettingsSource source, Settings& out) {
    if (!document.is_object()) {
        add_diagnostic(out.diagnostics, source, "", "document is not a JSON object");
        return;
    }
    // Validate the raw document against the partial profile before projection;
    // the legacy best-effort merge preserves per-field diagnostics.
    generated_json_schema::ValidationFailure failure{};
    const bool schema_ok = generated_json_schema::validate_chrono_config_partial(document, failure);
    io::read_fields(document, source, document_fields, out);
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

void apply_env_mask(const char* env_name, const char* field,
                    std::vector<core::SettingsDiagnostic>& diagnostics, Settings& out) {
    nexigen::runtime::settings_io::read_env_core_mask(env_name, field, diagnostics,
                                                      out.options.worker_thread);
}

constexpr io::EnvField<Settings> env_fields[] = {
    {"NEXIGEN_CHRONO_COLLECT_INTERVAL_NS", "collect_interval_ns", &apply_env_interval},
    {"NEXIGEN_CHRONO_CORE_MASK", "core_mask", &apply_env_mask},
};

void apply_environment(Settings& out) {
    io::apply_env_fields(env_fields, out);
    // Provider kind is file-only: no environment override targets it. A manual
    // kind with configured worker attributes records the ignored fields while
    // the values remain stored for diagnostics.
    if (out.options.kind == ProviderKind::manual &&
        (!out.options.worker_thread.cpus().empty() || !out.options.worker_thread.name().empty() ||
         out.options.worker_thread.scheduler_configured())) {
        add_diagnostic(out.diagnostics, core::SettingsSource::Computed, "kind",
                       "manual kind ignores configured worker attributes");
    }
}

} // namespace

core::Status load_chrono_settings(const core::SettingsPath& path, Settings& out,
                                  bool apply_environment_flag) noexcept {
    return core::settings_io::load_settings_document(path, out, &merge_document, &apply_environment,
                                                     apply_environment_flag);
}

core::Result<ValidatedProviderConfig>
make_validated_provider_config(const Settings& settings, std::string_view* failure_field) noexcept {
    ValidatedProviderConfig::Builder builder;
    builder.set_collect_interval(settings.options.collect_interval);
    builder.set_worker_thread(settings.options.worker_thread);
    builder.set_kind(settings.options.kind);
    return builder.build(failure_field);
}

} // namespace nexigen::chrono
